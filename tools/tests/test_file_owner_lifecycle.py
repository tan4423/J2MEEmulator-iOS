"""Exercise production file handle lifetime registry with real host stdio."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[2]
CORE=ROOT/"J2MEEmulator/minijvm/jvm"
PRE=r"""
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdatomic.h>
typedef struct {int unused;} JarBoxSession;
"""
TEST=r"""
typedef struct { JarBoxSession *owner; uint64_t id; atomic_int stop; } Worker;
static void *reader(void *arg) {
    Worker *w=arg;
    while(!atomic_load(&w->stop)) {
        JarBoxFile *f=jarbox_file_acquire(w->owner,w->id);
        if(f) { rewind(f->stream); (void)fgetc(f->stream); jarbox_file_put(f); }
    }
    return NULL;
}
int main(void) {
    JarBoxSession a={0},b={0};
    uint64_t peer=jarbox_file_register(&b,tmpfile());
    assert(peer);
    for(int i=0;i<1000;i++){
        uint64_t h=jarbox_file_register(&a,tmpfile());
        assert(h && h!=peer);
        assert(!jarbox_file_acquire(&b,h));
        assert(jarbox_file_close(&b,h)==-1);
        JarBoxFile *f=jarbox_file_acquire(&a,h);
        assert(f && fputc('x',f->stream)=='x');
        jarbox_file_put(f);
        Worker w={.owner=&a,.id=h};
        pthread_t thread;
        assert(!pthread_create(&thread,NULL,reader,&w));
        if(i%2) assert(jarbox_file_close(&a,h)==0);
        else assert(jarbox_file_release_owner(&a)==1);
        atomic_store(&w.stop,1);
        assert(!pthread_join(thread,NULL));
        assert(!jarbox_file_acquire(&a,h));
        assert(jarbox_file_close(&a,h)==-1);
        f=jarbox_file_acquire(&b,peer);
        assert(f);
        jarbox_file_put(f);
    }
    assert(jarbox_file_release_owner(&a)==0);
    assert(jarbox_file_release_owner(&b)==1);
    assert(jarbox_files==NULL);
    return 0;
}
"""
class FileOwnerLifecycleTest(unittest.TestCase):
    def test_native_handle_race_and_peer_isolation(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("host compiler unavailable")
        s=(CORE/"jni_io.c").read_text()
        a=s.index("/* JARBOX_FILE_OWNER_BEGIN */")
        b=s.index("/* JARBOX_FILE_OWNER_END */")
        with tempfile.TemporaryDirectory() as td:
            p=Path(td)/"test.c";exe=p.with_suffix("")
            p.write_text(PRE+s[a:b]+TEST)
            subprocess.run([cc,"-std=c11","-O2","-Wall","-Wextra","-Werror","-pthread",str(p),"-o",str(exe)],check=True,timeout=30)
            subprocess.run([str(exe)],check=True,timeout=30)
    def test_release_after_gc_and_before_owner_free(self):
        s=(CORE/"jvm.c").read_text().split("void jvm_destroy(",1)[1]
        self.assertLess(s.index("gc_destroy(jvm)"),s.index("jarbox_file_release_owner(jvm->session)"))
        self.assertLess(s.index("jarbox_file_release_owner(jvm->session)"),s.index("jarbox_session_release"))
        c=(CORE/"jni_io.c").read_text()
        self.assertIn("jarbox_file_close(runtime->jvm->session",c)
        self.assertEqual(c.count("jarbox_file_acquire(runtime->jvm->session"),9)
        self.assertEqual(c.count("jarbox_file_put(lease)"),9)
if __name__=="__main__":unittest.main()
