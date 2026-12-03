"""Owner-local GC terminal wake, normal deadline and bootstrap disposal.
The same header uses relative waits on macOS/iOS and monotonic condattr on Linux.
Host test only, not actual iOS runtime or concurrent Java correctness."""
import pathlib,subprocess,tempfile,unittest
ROOT=pathlib.Path(__file__).resolve().parents[2]
C=r'''
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdatomic.h>
#include "jarbox_close_gc_wait.h"
typedef struct {JBGCIdleWait w;uint8_t status;atomic_int started,done;int64_t elapsed;} Owner;
static void nap(int ms){struct timespec t={ms/1000,(ms%1000)*1000000L};while(nanosleep(&t,&t)&&errno==EINTR){}}
static void init(Owner *o){o->status=0;o->elapsed=0;atomic_init(&o->started,0);atomic_init(&o->done,0);jb_gc_idle_init(&o->w);assert(o->w.ready);}
static void stop(Owner *o){__atomic_store_n(&o->status,2,__ATOMIC_RELEASE);jb_gc_idle_signal(&o->w);}
static void *work(void *p){Owner *o=p;int64_t t=jb_gc_idle_now();atomic_store(&o->started,1);assert(jb_gc_idle_wait(&o->w,&o->status,2,1500));o->elapsed=jb_gc_idle_now()-t;atomic_store(&o->done,1);return NULL;}
int main(void){
 for(int i=0;i<100;i++){
  Owner a,b;init(&a);init(&b);pthread_t x,y;
  if(i%3==0)stop(&a);
  assert(!pthread_create(&x,NULL,work,&a)&&!pthread_create(&y,NULL,work,&b));
  while(!atomic_load(&a.started)||!atomic_load(&b.started))nap(1);
  if(i%3==2)nap(5);
  stop(&a);assert(!pthread_join(x,NULL));assert(a.elapsed<1500000000LL&&!atomic_load(&b.done));
  stop(&b);assert(!pthread_join(y,NULL));assert(b.elapsed<1500000000LL);
  jb_gc_idle_dispose(&a.w);jb_gc_idle_dispose(&b.w);
 }
 for(int i=0;i<20;i++){
  Owner a;init(&a);int64_t t=jb_gc_idle_now();jb_gc_idle_signal(&a.w);
  assert(jb_gc_idle_wait(&a.w,&a.status,2,30));assert(jb_gc_idle_now()-t>=30000000LL);
  jb_gc_idle_dispose(&a.w);
 }
 for(int i=0;i<100;i++){Owner a;init(&a);stop(&a);jb_gc_idle_dispose(&a.w);}
 JBGCIdleWait none={0};uint8_t s=0;assert(!jb_gc_idle_wait(&none,&s,2,30));s=2;assert(jb_gc_idle_wait(&none,&s,2,30));
 puts("close GC wait: 100 owner pairs, 20 deadlines, 100 bootstrap cancellations PASS");
}
'''
class CloseGCWaitTest(unittest.TestCase):
 def test_owner_terminal_wake(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=pathlib.Path(tmp);src=p/"wait.c";src.write_text(C);exe=p/"wait"
   subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-pthread","-I",str(ROOT/"J2MEEmulator/minijvm/jvm"),str(src),"-o",str(exe)],check=True,timeout=30)
   subprocess.run([str(exe)],check=True,timeout=20)
if __name__=="__main__":unittest.main()
