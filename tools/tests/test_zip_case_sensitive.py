"""Exercise the production read-only ZIP wrappers against the bundled miniz.

Synthetic colliding class and resource names reproduce the NST archive layout.
No proprietary MIDlets, network requests or iOS execution are needed.
"""
from pathlib import Path
import shutil
import os
import subprocess
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
UTILS = ROOT / "J2MEEmulator/minijvm/utils"

# The read-only functions use only ByteBuf and integer typedefs from the VM.
# Isolate them from unrelated gzip/writer and JVM allocation dependencies.
PREAMBLE = r"""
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
static unsigned stat_calls;
static const char *mutate_stat_path;
static int mutate_stat_at, mutate_stat_count;
static int measured_stat(const char *path, struct stat *st) {
    if (mutate_stat_path && !strcmp(path,mutate_stat_path) &&
        ++mutate_stat_count==mutate_stat_at) {
        FILE *f=fopen(path,"ab");
        if(f){fputc('X',f);fclose(f);}
    }
    ++stat_calls;
    return stat(path, st);
}
#define stat(path, st) measured_stat(path, st)
static int fail_expand = 0;
static void bytebuf_expand(ByteBuf *buf, u32 size) {
    if (fail_expand) return;
    void *p = realloc(buf->buf, size);
    if (p) { buf->buf = p; buf->_alloc_size = size; }
}
"""
PROGRAM = r"""
#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)
typedef struct {
    char bytes[1024];
    int calls, size, fail;
} AllocProbe;
static void *allocate_probe(s32 size, void *context) {
    AllocProbe *p=context;
    ++p->calls;
    p->size=size;
    return p->fail || size>(s32)sizeof(p->bytes) ? NULL : p->bytes;
}
int main(int argc, char **argv) {
    CHECK(argc == 8);
    const char *jar = argv[1];
    ByteBuf b = {1, 0, 0, malloc(1)};
    CHECK(b.buf != NULL);
    AllocProbe p={0};
    CHECK(zip_loadfile_alloc(jar, "a.class", allocate_probe, &p)==0);
    CHECK(p.calls==1 && p.size==3 && memcmp(p.bytes,"low",3)==0);
    CHECK(zip_loadfile_alloc(jar, "/A.class", allocate_probe, &p)==0);
    CHECK(p.calls==2 && p.size==5 && memcmp(p.bytes,"UPPER",5)==0);
    CHECK(zip_loadfile_alloc(jar, "A.CLASS", allocate_probe, &p)==-1 && p.calls==2);
    CHECK(zip_loadfile_alloc(jar, "empty", allocate_probe, &p)==0 && p.size==0 && p.calls==3);
    p.fail=1;
    CHECK(zip_loadfile_alloc(jar, "a.class", allocate_probe, &p)==-1 && p.calls==4);
    p.fail=0;
    CHECK(zip_loadfile_alloc(jar, "large", allocate_probe, &p)==0 && p.size==1024);
    CHECK(p.bytes[0]=='x' && p.bytes[1023]=='x');
    CHECK(zip_loadfile_alloc(jar, "large", NULL, &p)==-1);
    CHECK(zip_loadfile(jar, "a.class", &b) == 0);
    CHECK(b.wp == 3 && memcmp(b.buf, "low", 3) == 0);
    CHECK(zip_loadfile(jar, "/A.class", &b) == 0);
    CHECK(b.wp == 5 && memcmp(b.buf, "UPPER", 5) == 0);
    CHECK(zip_get_file_index(jar, "a.class") >= 0);
    CHECK(zip_get_file_index(jar, "a.class") != zip_get_file_index(jar, "A.class"));
    CHECK(zip_get_file_unzip_size(jar, "a.class") == 3);
    CHECK(zip_get_file_unzip_size(jar, "A.class") == 5);
    CHECK(zip_get_file_index(jar, "A.CLASS") == -1);
    CHECK(zip_get_file_unzip_size(jar, "A.CLASS") == -1);
    CHECK(zip_loadfile(jar, "A.CLASS", &b) == -1);
    char out[8] = {0};
    CHECK(zip_loadfile_to_mem(jar, "a.class", out, sizeof(out)) == 0);
    CHECK(memcmp(out, "low", 3) == 0);
    CHECK(zip_loadfile_to_mem(jar, "A.class", out, sizeof(out)) == 0);
    CHECK(memcmp(out, "UPPER", 5) == 0);
    CHECK(zip_loadfile_to_mem(jar, "A.class", out, 4) == -1);
    CHECK(zip_loadfile_to_mem(jar, "A.class", out, -1) == -1);
    CHECK(zip_loadfile_to_mem(jar, "A.CLASS", out, sizeof(out)) == -1);
    CHECK(zip_loadfile(jar, "img/Title.png", &b) == 0);
    CHECK(b.wp == 3 && memcmp(b.buf, "img", 3) == 0);
    CHECK(zip_get_file_unzip_size(jar, "img/title.png") == -1);
    CHECK(zip_loadfile(jar, "empty", &b) == 0 && b.wp == 0);
    CHECK(zip_loadfile(jar, "missing", &b) == -1);
    CHECK(zip_loadfile("missing.jar", "a.class", &b) == -1);
    CHECK(zip_loadfile(jar, NULL, &b) == -1);
    fail_expand = 1;
    CHECK(zip_loadfile(jar, "large", &b) == -1);
    fail_expand = 0;
    CHECK(zip_loadfile(jar, "large", &b) == 0 && b.wp == 1024);
    CHECK(b.buf[0] == 'x' && b.buf[1023] == 'x');
    int hit_kind = 99;
    /* Exercise the new cfile-backed reader before any legacy path admits it. */
    struct stat checked_identity;
    CHECK(stat(argv[2],&checked_identity)==0);
    ByteBuf checked_cfile={1,0,0,malloc(1)};
    CHECK(checked_cfile.buf!=NULL);
    int checked_cfile_kind=99;
    CHECK(zip_classpath_loadfile_stat_checked(argv[2],"a.class",&checked_cfile,
                                               &checked_cfile_kind,&checked_identity)==0);
    CHECK(checked_cfile_kind==0 && checked_cfile.wp==7 &&
          memcmp(checked_cfile.buf,"new-low",7)==0);
    CHECK(zip_classpath_loadfile_stat_checked(argv[2],"a.class",&checked_cfile,
                                               &checked_cfile_kind,&checked_identity)==0);
    CHECK(checked_cfile_kind==1 && checked_cfile.wp==7);
    CHECK(zip_classpath_loadfile_stat_checked(argv[2],"first-miss.class",&checked_cfile,
                                               &checked_cfile_kind,&checked_identity)==1);
    CHECK(checked_cfile_kind==0);
    CHECK(zip_classpath_loadfile_stat_checked(argv[2],"first-miss.class",&checked_cfile,
                                               &checked_cfile_kind,&checked_identity)==1);
    CHECK(checked_cfile_kind==2);
    free(checked_cfile.buf);
    zip_classpath_cache_trim();

    /* Mutate the archive exactly before the post-read identity check.
     * The cached reader must reject the bytes and checked fallback must fail. */
    struct stat race_identity;
    CHECK(stat(argv[7],&race_identity)==0);
    ByteBuf race_bytes={1,0,0,malloc(1)};
    CHECK(race_bytes.buf!=NULL);
    int race_kind=99;
    mutate_stat_path=argv[7]; mutate_stat_at=3; mutate_stat_count=0;
    int race_ret=zip_classpath_loadfile_stat_checked(argv[7],"a.class",&race_bytes,
                                                      &race_kind,&race_identity);
    mutate_stat_path=NULL;
    CHECK(race_ret==-1 && race_kind==0);
    free(race_bytes.buf);
    zip_classpath_cache_trim();

    /* Fill every reader slot with distinct paths, then prove a fifth path
     * takes checked direct I/O without evicting any resident reader. */
    for (int i=0;i<4;i++) {
        struct stat identity;
        CHECK(stat(argv[3+i],&identity)==0);
        ByteBuf slot={1,0,0,malloc(1)}; CHECK(slot.buf!=NULL);
        int kind=99;
        CHECK(zip_classpath_loadfile_stat_checked(argv[3+i],"a.class",&slot,&kind,&identity)==0);
        CHECK(kind==0 && slot.wp==7 && !memcmp(slot.buf,"new-low",7));
        free(slot.buf);
    }
    unsigned resident=0;
    for (unsigned i=0;i<JARBOX_CLASSPATH_CACHE_SLOTS;i++)
        if (jarbox_classpath_cache[i].path) resident++;
    CHECK(resident==JARBOX_CLASSPATH_CACHE_SLOTS);
    struct stat fifth_identity;
    CHECK(stat(argv[2],&fifth_identity)==0);
    ByteBuf fifth={1,0,0,malloc(1)}; CHECK(fifth.buf!=NULL);
    int fifth_kind=99;
    CHECK(zip_classpath_loadfile_stat_checked(argv[2],"a.class",&fifth,&fifth_kind,&fifth_identity)==0);
    CHECK(fifth_kind==0 && fifth.wp==7 && !memcmp(fifth.buf,"new-low",7));
    free(fifth.buf);
    resident=0;
    for (unsigned i=0;i<JARBOX_CLASSPATH_CACHE_SLOTS;i++) {
        if (jarbox_classpath_cache[i].path) {
            resident++;
            int found=0;
            for (int j=0;j<4;j++)
                if (!strcmp(jarbox_classpath_cache[i].path,argv[3+j])) found=1;
            CHECK(found);
        }
    }
    CHECK(resident==JARBOX_CLASSPATH_CACHE_SLOTS);
    zip_classpath_cache_trim();

    // Cold byte read and cold absence are not reported as cache hits.
    CHECK(zip_classpath_loadfile_profiled(jar, "a.class", &b, &hit_kind) == 0 && hit_kind == 0);
    CHECK(zip_classpath_loadfile_profiled(jar, "A.CLASS", &b, &hit_kind) == -1 && hit_kind == 0);
    // Cache hit/miss and exact-case collision, then replacement at same path.
    for (int n = 0; n < 1000; ++n) {
        CHECK(zip_classpath_loadfile(jar, "a.class", &b) == 0);
        CHECK(b.wp == 3 && memcmp(b.buf, "low", 3) == 0);
        CHECK(zip_classpath_loadfile(jar, "/A.class", &b) == 0);
        CHECK(b.wp == 5 && memcmp(b.buf, "UPPER", 5) == 0);
        CHECK(zip_classpath_loadfile(jar, "A.CLASS", &b) == -1);
    }
#if defined(__APPLE__) || defined(__linux__)
    CHECK(jarbox_classpath_cache[0].path != NULL);
    JarBoxClasspathReader *reader=&jarbox_classpath_cache[0];
    CHECK(reader->names.count==mz_zip_reader_get_num_files(&reader->archive));
    // Exact differential comparison: every original ordinal, duplicate
    // name, long name, case collision and absent name against miniz.
    for (unsigned i=0;i<reader->names.count;++i) {
        unsigned n=mz_zip_reader_get_filename(&reader->archive,i,NULL,0);
        char *name=malloc(n);
        CHECK(name && mz_zip_reader_get_filename(&reader->archive,i,name,n)==n);
        CHECK(jarbox_name_index_find(&reader->names,name)==mz_zip_reader_locate_file(&reader->archive,name,NULL,MZ_ZIP_FLAG_CASE_SENSITIVE));
        free(name);
    }
    CHECK(jarbox_name_index_find(&reader->names,"not-present")==-1);
    CHECK(jarbox_name_index_find(&reader->names,"A.CLASS")==-1);
    CHECK(jarbox_name_index_find(&reader->names,"a.class")==0);
    CHECK(jarbox_name_index_find(&reader->names,"dup.class")==mz_zip_reader_locate_file(&reader->archive,"dup.class",NULL,MZ_ZIP_FLAG_CASE_SENSITIVE));
    CHECK(jarbox_classpath_cache[1].path == NULL);
    CHECK(jarbox_classpath_data_count == 2);
    CHECK(jarbox_classpath_miss_count == 1);
    CHECK(jarbox_classpath_miss_find(&jarbox_classpath_cache[0], "A.CLASS"));
    CHECK(!jarbox_classpath_miss_find(&jarbox_classpath_cache[0], "A.class"));
    CHECK(zip_classpath_loadfile(jar, "/A.CLASS", &b) == -1);
    CHECK(jarbox_classpath_miss_count == 1);
    CHECK(zip_classpath_loadfile_profiled(jar, "/a.class", &b, &hit_kind) == 0 && hit_kind == 1);
    CHECK(zip_classpath_loadfile_profiled(jar, "/A.CLASS", &b, &hit_kind) == -1 && hit_kind == 2);
    // Count real calls through the same production code, not estimates.
    struct stat initial;
    unsigned before_calls=stat_calls;
    CHECK(stat(jar,&initial)==0);
    CHECK(zip_classpath_loadfile_profiled(jar,"a.class",&b,&hit_kind)==0 && hit_kind==1);
    CHECK(stat_calls-before_calls==3);
    before_calls=stat_calls;
    CHECK(stat(jar,&initial)==0);
    CHECK(zip_classpath_loadfile_stat(jar,"a.class",&b,&hit_kind,&initial)==0 && hit_kind==1);
    CHECK(stat_calls-before_calls==2);
    CHECK(b.wp==3 && memcmp(b.buf,"low",3)==0);
    CHECK(zip_classpath_loadfile_stat(jar,"A.CLASS",&b,&hit_kind,&initial)==-1 && hit_kind==2);

    /* The new class-data API preserves FOUND / ABSENT / ERROR distinctly. */
    ByteBuf checked = {1,0,0,malloc(1)};
    ByteBuf checked_other = {1,0,0,malloc(1)};
    CHECK(checked.buf && checked_other.buf);
    int checked_kind = 99;
    CHECK(zip_classpath_loadfile_stat_checked(jar,"a.class",&checked,&checked_kind,&initial)==0);
    CHECK(checked_kind==1 && checked.wp==3 && !memcmp(checked.buf,"low",3));
    checked.buf[0]='!';
    CHECK(zip_classpath_loadfile_stat_checked(jar,"a.class",&checked_other,&checked_kind,&initial)==0);
    CHECK(checked_kind==1 && checked_other.wp==3 && !memcmp(checked_other.buf,"low",3));
    CHECK(checked.buf[0]=='!'); /* each VM/caller receives private bytes */

    CHECK(zip_classpath_loadfile_stat_checked(jar,"first-miss.class",&checked,&checked_kind,&initial)==1);
    CHECK(checked_kind==0); /* first definitive miss is ABSENT, not ERROR */
    CHECK(zip_classpath_loadfile_stat_checked(jar,"first-miss.class",&checked,&checked_kind,&initial)==1);
    CHECK(checked_kind==2); /* cached negative hit remains distinguishable */

    CHECK(pthread_mutex_lock(&jarbox_classpath_lock)==0);
    CHECK(zip_classpath_loadfile_stat_checked(jar,"a.class",&checked,&checked_kind,&initial)==0);
    CHECK(checked_kind==0 && checked.wp==3 && !memcmp(checked.buf,"low",3));
    pthread_mutex_unlock(&jarbox_classpath_lock); /* lock-busy uses checked direct I/O */

    struct stat wrong_identity=initial;
    wrong_identity.st_size++;
    CHECK(zip_classpath_loadfile_stat_checked(jar,"a.class",&checked,&checked_kind,&wrong_identity)==-1);
    CHECK(checked_kind==0); /* identity mismatch is ERROR, never a cache hit */

    ByteBuf oom = {1,0,0,malloc(1)};
    CHECK(oom.buf!=NULL);
    fail_expand=1;
    CHECK(zip_classpath_loadfile_stat_checked(jar,"a.class",&oom,&checked_kind,&initial)==-1);
    CHECK(checked_kind==0); /* allocation failure is not cached as ABSENT */
    fail_expand=0;
    free(oom.buf);

    CHECK(zip_classpath_loadfile_stat_checked(jar,"too-large",&checked,&checked_kind,&initial)==0);
    CHECK(checked_kind==0 && checked.wp==JARBOX_CLASSPATH_DATA_MAX_ENTRY+1);
    free(checked.buf);
    free(checked_other.buf);

    // A failed allocation/extraction is not proof of absence.
    ByteBuf small = {1, 0, 0, malloc(1)};
    CHECK(small.buf != NULL);
    fail_expand = 1;
    CHECK(zip_classpath_loadfile(jar, "large", &small) == -1);
    CHECK(!jarbox_classpath_miss_find(&jarbox_classpath_cache[0], "large"));
    fail_expand = 0;
    CHECK(zip_classpath_loadfile(jar, "large", &small) == 0 && small.wp == 1024);
    free(small.buf);
    // Bound a stream of unique misses independently of the positive bytes.
    for (unsigned i = 0; i < JARBOX_CLASSPATH_MISS_MAX_COUNT + 16; ++i) {
        char name[64];
        snprintf(name, sizeof(name), "absent/%u.class", i);
        CHECK(zip_classpath_loadfile(jar, name, &b) == -1);
        CHECK(jarbox_classpath_miss_bytes <= JARBOX_CLASSPATH_MISS_BUDGET);
        CHECK(jarbox_classpath_miss_count <= JARBOX_CLASSPATH_MISS_MAX_COUNT);
    }
    CHECK(jarbox_classpath_miss_count > 1);
    CHECK(jarbox_classpath_data_count == 3);
    CHECK(jarbox_classpath_data_bytes <= JARBOX_CLASSPATH_DATA_BUDGET);
    // Changing a VM's returned buffer must not change another VM's bytes.
    CHECK(zip_classpath_loadfile(jar, "a.class", &b) == 0);
    b.buf[0] = '!';
    ByteBuf other = {1, 0, 0, malloc(1)};
    CHECK(other.buf != NULL);
    fail_expand = 1;
    CHECK(zip_classpath_loadfile_profiled(jar, "a.class", &other, &hit_kind) == -1 && hit_kind == 0);
    fail_expand = 0;
    CHECK(zip_classpath_loadfile(jar, "a.class", &other) == 0);
    CHECK(other.wp == 3 && memcmp(other.buf, "low", 3) == 0);
    CHECK(b.buf[0] == '!');
    free(other.buf);
    CHECK(zip_classpath_loadfile(jar, "empty", &b) == 0 && b.wp == 0);
    CHECK(jarbox_classpath_data_count == 3);
    CHECK(zip_classpath_loadfile(jar, "too-large", &b) == 0);
    CHECK(b.wp == JARBOX_CLASSPATH_DATA_MAX_ENTRY + 1);
    CHECK(jarbox_classpath_data_count == 3);
    // Fill beyond the total budget; reads must still work.
    for (int n = 0; n < 30; ++n) {
        char name[32];
        snprintf(name, sizeof(name), "resource/%d.bin", n);
        CHECK(zip_classpath_loadfile(jar, name, &b) == 0);
        CHECK(b.wp == JARBOX_CLASSPATH_DATA_MAX_ENTRY);
        CHECK(b.buf[0] == (char)n);
        CHECK(jarbox_classpath_data_bytes <= JARBOX_CLASSPATH_DATA_BUDGET);
    }
    CHECK(jarbox_classpath_data_count < 32);
    // Contention must use the uncached reader, never wait for another owner.
    CHECK(pthread_mutex_lock(&jarbox_classpath_lock) == 0);
    CHECK(zip_classpath_loadfile_profiled(jar, "a.class", &b, &hit_kind) == 0 && hit_kind == 0);
    CHECK(pthread_mutex_unlock(&jarbox_classpath_lock) == 0);
#endif
#if defined(__APPLE__) || defined(__linux__)
    // The directory check happened before replacement. Never publish
    // cached bytes using that obsolete same-call identity.
    struct stat stale;
    CHECK(stat(jar,&stale)==0);
#endif
    CHECK(rename(argv[2], jar) == 0);
#if defined(__APPLE__) || defined(__linux__)
    CHECK(zip_classpath_loadfile_stat(jar,"a.class",&b,&hit_kind,&stale)==0 && hit_kind==0);
    CHECK(b.wp==7 && memcmp(b.buf,"new-low",7)==0);
#endif
    CHECK(zip_classpath_loadfile_profiled(jar, "a.class", &b, &hit_kind) == 0 && hit_kind == 0);
    CHECK(b.wp == 7 && memcmp(b.buf, "new-low", 7) == 0);
    CHECK(zip_classpath_loadfile(jar, "A.class", &b) == -1);
#if defined(__APPLE__) || defined(__linux__)
    CHECK(jarbox_classpath_data_count == 1);
    CHECK(jarbox_classpath_miss_count == 1);
    CHECK(!jarbox_classpath_miss_find(&jarbox_classpath_cache[0], "A.CLASS"));
#endif
    CHECK(zip_classpath_loadfile(jar, "A.CLASS", &b) == 0);
    CHECK(b.wp == 5 && memcmp(b.buf, "fresh", 5) == 0);
    zip_classpath_cache_trim();
#if defined(__APPLE__) || defined(__linux__)
    for (unsigned n = 0; n < JARBOX_CLASSPATH_CACHE_SLOTS; ++n)
        CHECK(jarbox_classpath_cache[n].path == NULL &&
              !jarbox_classpath_cache[n].names.entries &&
              !jarbox_classpath_cache[n].names.names &&
              !jarbox_classpath_cache[n].file);
    CHECK(jarbox_classpath_data_bytes == 0 && jarbox_classpath_data_count == 0);
    CHECK(jarbox_classpath_miss_bytes == 0 && jarbox_classpath_miss_count == 0);
#endif
    CHECK(zip_classpath_loadfile(jar, "a.class", &b) == 0);
    CHECK(b.wp == 7 && memcmp(b.buf, "new-low", 7) == 0);
#if defined(__APPLE__) || defined(__linux__)
    // Four readers are occupied. Retouch the oldest, then admit a fifth.
    for (int i = 3; i < 6; ++i)
        CHECK(zip_classpath_loadfile(argv[i], "a.class", &b) == 0);
    CHECK(zip_classpath_loadfile(jar, "a.class", &b) == 0);
    CHECK(jarbox_classpath_cache[0].path && strcmp(jarbox_classpath_cache[0].path, jar) == 0);
    CHECK(jarbox_classpath_victim() == &jarbox_classpath_cache[1]);
    CHECK(zip_classpath_loadfile(argv[6], "a.class", &b) == 0);
    CHECK(jarbox_classpath_cache[0].path && strcmp(jarbox_classpath_cache[0].path, jar) == 0);
    CHECK(jarbox_classpath_cache[1].path && strcmp(jarbox_classpath_cache[1].path, argv[6]) == 0);
    CHECK(jarbox_classpath_data_count == 4);
#endif
    zip_classpath_cache_trim();
    free(b.buf);
    return 0;
}
"""

class ZipCaseSensitiveTest(unittest.TestCase):
    def test_read_only_wrappers(self):
        cc = shutil.which("cc")
        if cc is None:
            self.skipTest("C compiler unavailable")
        source = (UTILS / "miniz_wrapper.c").read_text(encoding="utf-8")
        start = source.index("static int jarbox_zip_find_entry(")
        end = source.index("s32 zip_savefile_mem(")
        with tempfile.TemporaryDirectory(prefix="jarbox-zip-case-") as temp:
            path = Path(temp)
            jar = path / "collision.jar"
            with zipfile.ZipFile(jar, "w", zipfile.ZIP_DEFLATED) as archive:
                for name, data in (("a.class", b"low"), ("A.class", b"UPPER"),
                                   ("img/Title.png", b"img"), ("empty", b""),
                                   ("large", b"x" * 1024)):
                    archive.writestr(name, data)
                archive.writestr("too-large", b"x" * (256 * 1024 + 1))
                import warnings
                with warnings.catch_warnings():
                    warnings.simplefilter("ignore", UserWarning)
                    archive.writestr("dup.class", b"first")
                    archive.writestr("dup.class", b"second")
                archive.writestr("long/" + "x" * 2048, b"long")
                archive.writestr("6853YV2EtYik", b"collision-one")
                archive.writestr("2EKA24sqhDVj", b"collision-two")
                for i in range(1024):
                    archive.writestr(f"classes/p{i:04d}.class", b"synthetic")
                for i in range(30):
                    archive.writestr(f"resource/{i}.bin", bytes([i]) * (256 * 1024))
            replacement = path / "replacement.jar"
            with zipfile.ZipFile(replacement, "w", zipfile.ZIP_DEFLATED) as archive:
                archive.writestr("a.class", b"new-low")
                archive.writestr("A.CLASS", b"fresh")
            race = path / "race.jar"
            shutil.copy2(replacement, race)
            extras = []
            for i in range(4):
                extra = path / f"extra-{i}.jar"
                shutil.copyfile(replacement, extra)
                extras.append(str(extra))
            c = path / "test.c"
            c.write_text(PREAMBLE + source[start:end] + PROGRAM, encoding="utf-8")
            exe = path / "test"
            flags = ["-std=gnu11", "-O2", "-pthread"]
            if os.environ.get("JARBOX_ZIP_SANITIZE") == "1":
                flags += ["-g", "-O1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
            build = subprocess.run([cc, *flags, "-I", str(UTILS),
                                    str(c), str(UTILS / "miniz.c"), "-o", str(exe)],
                                   capture_output=True, text=True, timeout=60)
            self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
            run = subprocess.run([str(exe), str(jar), str(replacement), *extras, str(race)],
                                 capture_output=True, text=True, timeout=10)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr +
                             f" C check line (mod 256): {run.returncode}")

if __name__ == "__main__":
    unittest.main()
