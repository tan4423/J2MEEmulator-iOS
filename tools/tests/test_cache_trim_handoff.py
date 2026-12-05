"""Deterministically exercise late memory-pressure trim handoff in both shared caches.
The production source/header are compiled with test-only gates inserted at the
exact unlock boundary. This is a host interleaving oracle, not an iOS test."""
from pathlib import Path
import shutil
import os
import subprocess
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
UTILS = ROOT / "J2MEEmulator/minijvm/utils"
JVM = ROOT / "J2MEEmulator/minijvm/jvm"

GATE = r"""
#include <pthread.h>
#include <stdatomic.h>
typedef struct { pthread_mutex_t lock; pthread_cond_t cond; int entered, released; } TestGate;
static TestGate gate = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0, 0};
static _Atomic int hook_gap;
static void test_gate_reset(void) {
    pthread_mutex_lock(&gate.lock); gate.entered=0; gate.released=0; pthread_mutex_unlock(&gate.lock);
}
static void test_gate_wait(void) {
    pthread_mutex_lock(&gate.lock);
    while (!gate.entered) pthread_cond_wait(&gate.cond, &gate.lock);
    pthread_mutex_unlock(&gate.lock);
}
static void test_gate_release(void) {
    pthread_mutex_lock(&gate.lock); gate.released=1; pthread_cond_broadcast(&gate.cond); pthread_mutex_unlock(&gate.lock);
}
static void test_gap(int point) {
    int expected=point;
    if (atomic_compare_exchange_strong(&hook_gap,&expected,0)) {
        pthread_mutex_lock(&gate.lock);
        gate.entered=1; pthread_cond_broadcast(&gate.cond);
        while (!gate.released) pthread_cond_wait(&gate.cond,&gate.lock);
        pthread_mutex_unlock(&gate.lock);
    }
}
"""

ZIP_PREAMBLE = r"""
#include "miniz.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <sys/stat.h>
#include <stdatomic.h>
#include <stdio.h>
typedef int32_t s32;
typedef int64_t s64;
typedef uint32_t u32;
typedef char c8;
typedef struct { u32 _alloc_size, rp, wp; c8 *buf; } ByteBuf;
static int fail_expand;
static void bytebuf_expand(ByteBuf *buf, u32 size) {
    if (fail_expand) return;
    void *p=realloc(buf->buf,size);
    if (p) { buf->buf=p; buf->_alloc_size=size; }
}
"""

ZIP_PROGRAM = r"""
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"ZIP handoff check failed line %d\n",__LINE__); abort(); } } while (0)
static const char *jar;
static int scenario;
static void *zip_holder(void *unused) {
    if (scenario==1) {
        ByteBuf b={1,0,0,malloc(1)}; CHECK(b.buf);
        CHECK(zip_classpath_loadfile(jar,"x0",&b)==0 && b.wp==1 && b.buf[0]=='x');
        free(b.buf);
    } else if (scenario==2) {
        zip_classpath_cache_trim();
    } else {
        zip_classpath_cache_trim(); /* force the checked cfile admission path */
        struct stat identity;
        CHECK(stat(jar,&identity)==0);
        ByteBuf b={1,0,0,malloc(1)}; CHECK(b.buf);
        int kind=99;
        CHECK(zip_classpath_loadfile_stat_checked(jar,"x0",&b,&kind,&identity)==0);
        CHECK(kind==0 && b.wp==1 && b.buf[0]=='x');
        free(b.buf);
    }
    return NULL;
}
int main(int argc,char **argv) {
    CHECK(argc==2); jar=argv[1];
    for (scenario=1;scenario<=3;scenario++) {
        for (int rep=0;rep<32;rep++) {
            zip_classpath_cache_trim();
            ByteBuf seed={1,0,0,malloc(1)}; CHECK(seed.buf);
            CHECK(zip_classpath_loadfile(jar,"a.class",&seed)==0 && seed.wp==3);
            CHECK(jarbox_classpath_data_bytes>0); free(seed.buf);
            test_gate_reset(); atomic_store(&hook_gap,scenario);
            pthread_t thread; CHECK(!pthread_create(&thread,NULL,zip_holder,NULL));
            test_gate_wait();
            zip_classpath_cache_trim();
            CHECK(atomic_load(&jarbox_classpath_trim_pending)==1);
            test_gate_release(); CHECK(!pthread_join(thread,NULL));
            CHECK(!atomic_load(&jarbox_classpath_trim_pending));
            CHECK(!jarbox_classpath_data_bytes && !jarbox_classpath_data_count);
        }
    }
    zip_classpath_cache_trim();
    puts("ZIP late trim handoff: 96/96 PASS");
    return 0;
}
"""

PREPARED_TYPES = r"""
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
#include <stdatomic.h>
typedef int32_t s32;
typedef uint8_t u8;
typedef struct { intptr_t leftl, rightl; } Pair;
typedef struct { Pair *ptr; s32 count, _alloced; } Pairlist;
static Pairlist *pairlist_create(s32 n) {
    Pairlist *p=calloc(1,sizeof(*p)); if(!p)return NULL;
    p->ptr=calloc((size_t)n,sizeof(Pair)); if(!p->ptr){free(p);return NULL;}
    p->_alloced=n; return p;
}
static void pairlist_destroy(Pairlist *p) { if(p){free(p->ptr);free(p);} }
typedef struct {u8 *code,*bytecode_for_jit; s32 code_length;} CodeAttribute;
typedef struct {Pairlist *pos_2_label; CodeAttribute *converted_code;} MethodInfo;
"""

PREPARED_PROGRAM = r"""
#include "jarbox_prepared_code_cache.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"Prepared handoff check failed line %d\n",__LINE__); abort(); } } while (0)
static int scenario;
static unsigned epoch;
static uint64_t hash;
static u8 raw[256], converted[256], dest[256], other[256];
static CodeAttribute source_code={converted,raw,256}, target_code={dest,other,256};
static Pairlist *source_labels, *target_labels;
static MethodInfo source_method, target_method;
static void *prepared_holder(void *unused) {
    if (scenario==1) {
        CHECK(jarbox_prepared_lookup(&target_method,hash,epoch));
        CHECK(!memcmp(dest,converted,sizeof(dest)));
    } else if (scenario==2) {
        jarbox_prepared_publish(&source_method,hash,epoch);
    } else {
        jarbox_prepared_trim();
    }
    return NULL;
}
int main(void) {
    source_labels=pairlist_create(10); target_labels=pairlist_create(10);
    CHECK(source_labels && target_labels);
    source_labels->count=10;
    for(int i=0;i<10;i++){source_labels->ptr[i].leftl=i*2;source_labels->ptr[i].rightl=-1;}
    source_method=(MethodInfo){source_labels,&source_code};
    target_method=(MethodInfo){target_labels,&target_code};
    for(scenario=1;scenario<=3;scenario++) {
        for(int rep=0;rep<32;rep++) {
            jarbox_prepared_trim();
            memset(raw,3,sizeof(raw)); memset(converted,5,sizeof(converted)); memcpy(dest,raw,sizeof(dest));
            epoch=atomic_load(&jarbox_prepared_epoch); hash=jarbox_prepared_hash(raw,sizeof(raw));
            CHECK(hash); jarbox_prepared_publish(&source_method,hash,epoch);
            CHECK(jarbox_prepared_count==1 && jarbox_prepared_bytes>0);
            test_gate_reset(); atomic_store(&hook_gap,scenario);
            pthread_t thread; CHECK(!pthread_create(&thread,NULL,prepared_holder,NULL));
            test_gate_wait();
            jarbox_prepared_trim();
            CHECK(atomic_load(&jarbox_prepared_trim_pending)==1);
            test_gate_release(); CHECK(!pthread_join(thread,NULL));
            CHECK(!atomic_load(&jarbox_prepared_trim_pending));
            CHECK(!jarbox_prepared_count && !jarbox_prepared_bytes);
        }
    }
    jarbox_prepared_trim();
    pairlist_destroy(source_labels); pairlist_destroy(target_labels);
    puts("Prepared Code late trim handoff: 96/96 PASS");
    return 0;
}
"""

def _compile(cc, source, output, include, extra=()):
    flags = ["-std=gnu11", "-O2", "-pthread", *extra]
    if os.environ.get("JARBOX_ZIP_SANITIZE") == "1":
        flags += ["-g", "-O1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
    result = subprocess.run([cc, *flags, "-I", str(include), str(source), "-o", str(output)],
                            capture_output=True, text=True, timeout=60)
    if result.returncode:
        raise AssertionError(result.stdout + result.stderr)

class CacheTrimHandoffTest(unittest.TestCase):
    def test_zip_reader_and_trim_owner_release_handoff(self):
        cc=shutil.which("cc")
        if not cc: self.skipTest("C compiler unavailable")
        production=(UTILS/"miniz_wrapper.c").read_text(encoding="utf-8")
        start=production.index("static int jarbox_zip_find_entry(")
        end=production.index("s32 zip_savefile_mem(")
        body=production[start:end]
        writer="""done:
    jarbox_classpath_trim_locked();
    pthread_mutex_unlock(&jarbox_classpath_lock);"""
        owner="""        jarbox_classpath_trim_locked();
        pthread_mutex_unlock(&jarbox_classpath_lock);"""
        old_start=body.index("s32 zip_classpath_loadfile_stat(")
        old_end=body.index("static void *jarbox_classpath_bytebuf_allocate(",old_start)
        old_function=body[old_start:old_end]
        self.assertEqual(old_function.count(writer),1)
        old_function=old_function.replace(writer,"""done:
    jarbox_classpath_trim_locked();
    test_gap(1);
    pthread_mutex_unlock(&jarbox_classpath_lock);""")
        body=body[:old_start]+old_function+body[old_end:]
        self.assertEqual(body.count(owner),1)
        body=body.replace(owner,"""        jarbox_classpath_trim_locked();
        test_gap(2);
        pthread_mutex_unlock(&jarbox_classpath_lock);""")
        checked_start=body.index("s32 zip_classpath_loadfile_stat_checked(")
        checked_end=body.index("s32 zip_classpath_loadfile_profiled(",checked_start)
        checked=body[checked_start:checked_end]
        checked_unlock="""jarbox_classpath_trim_locked();
    pthread_mutex_unlock(&jarbox_classpath_lock);
    jarbox_classpath_drain_pending();"""
        self.assertEqual(checked.count(checked_unlock),1,repr(checked[-500:]))
        checked=checked.replace(checked_unlock,"""jarbox_classpath_trim_locked();
    test_gap(3);
    pthread_mutex_unlock(&jarbox_classpath_lock);
    jarbox_classpath_drain_pending();""")
        body=body[:checked_start]+checked+body[checked_end:]
        with tempfile.TemporaryDirectory(prefix="jarbox-zip-trim-handoff-") as td:
            p=Path(td); jar=p/"fixture.jar"
            with zipfile.ZipFile(jar,"w",zipfile.ZIP_DEFLATED) as z:
                z.writestr("a.class",b"abc"); z.writestr("x0",b"x")
            c=p/"zip.c"; exe=p/"zip"
            c.write_text(ZIP_PREAMBLE+GATE+body+ZIP_PROGRAM,encoding="utf-8")
            _compile(cc,c,exe,UTILS,[str(UTILS/"miniz.c")])
            run=subprocess.run([str(exe),str(jar)],capture_output=True,text=True,timeout=20)
            self.assertEqual(run.returncode,0,run.stdout+run.stderr)
            self.assertIn("96/96 PASS",run.stdout)

    def test_prepared_lookup_publish_and_trim_owner_release_handoff(self):
        cc=shutil.which("cc")
        if not cc: self.skipTest("C compiler unavailable")
        header=(JVM/"jarbox_prepared_code_cache.h").read_text(encoding="utf-8")
        patterns=[
            ("""    jarbox_prepared_trim_locked();
    pthread_mutex_unlock(&jarbox_prepared_lock);
    jarbox_prepared_drain_pending();
    return hit;""",
             """    jarbox_prepared_trim_locked();
    test_gap(1);
    pthread_mutex_unlock(&jarbox_prepared_lock);
    jarbox_prepared_drain_pending();
    return hit;"""),
            ("""    jarbox_prepared_trim_locked();
    pthread_mutex_unlock(&jarbox_prepared_lock);
    jarbox_prepared_drain_pending();
}
#endif""",
             """    jarbox_prepared_trim_locked();
    test_gap(2);
    pthread_mutex_unlock(&jarbox_prepared_lock);
    jarbox_prepared_drain_pending();
}
#endif"""),
            ("""        jarbox_prepared_trim_locked();
        pthread_mutex_unlock(&jarbox_prepared_lock);""",
             """        jarbox_prepared_trim_locked();
        test_gap(3);
        pthread_mutex_unlock(&jarbox_prepared_lock);"""),
        ]
        # Instrument the exact production release boundaries in the test copy.
        for old,new in patterns:
            self.assertEqual(header.count(old),1)
            header=header.replace(old,new)
        with tempfile.TemporaryDirectory(prefix="jarbox-prepared-trim-handoff-") as td:
            p=Path(td); (p/"jarbox_prepared_code_cache.h").write_text(header,encoding="utf-8")
            c=p/"prepared.c"; exe=p/"prepared"
            c.write_text(PREPARED_TYPES+GATE+PREPARED_PROGRAM,encoding="utf-8")
            _compile(cc,c,exe,p)
            run=subprocess.run([str(exe)],capture_output=True,text=True,timeout=20)
            self.assertEqual(run.returncode,0,run.stdout+run.stderr)
            self.assertIn("96/96 PASS",run.stdout)

if __name__=="__main__":
    unittest.main()
