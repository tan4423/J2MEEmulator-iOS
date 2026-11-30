"""Energy V1 policy differential, including actual Darwin pthread QoS when available."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest
ROOT=pathlib.Path(__file__).resolve().parents[2]
VM=ROOT/"J2MEEmulator/minijvm/jvm"
FAKE=r'''
#include <assert.h>
#include "jarbox_energy_policy.h"
enum { BACKGROUND=1, UTILITY=5, DEFAULT=10, USER=20 };
static int cls, rel, sets, gets, fail, wrong;
static int get(int *c,int *r){++gets;*c=cls;*r=rel;return 0;}
static int set(int c,int r){++sets;if(fail)return 1;cls=wrong&&c==UTILITY?DEFAULT:c;rel=r;return 0;}
int main(void){
    for(int park=0;park<=1;park++)
        for(int stopping=0;stopping<=1;stopping++)
            assert(jbe_should_request(park,stopping)==(park&&!stopping));
    // Neither Canvas acceptance nor RAM pressure is an input to QoS.
    assert(jbe_should_request(1,0));
    JarBoxEnergyWorker a={.baseline=USER,.relative=-2,.eligible=1};
    JarBoxEnergyWorker b={.baseline=DEFAULT,.relative=0,.eligible=1};
    cls=USER;rel=-2;
    for(int i=0;i<10000;i++)assert(!jbe_checkpoint(&a,0,UTILITY,get,set));
    assert(sets==0&&gets==0);
    assert(jbe_checkpoint(&a,1,UTILITY,get,set)==JBE_APPLIED);
    assert(a.changed&&a.verified&&cls==UTILITY&&rel==0);
    for(int i=0;i<10000;i++)assert(!jbe_checkpoint(&a,1,UTILITY,get,set));
    assert(sets==1&&gets==1&&!b.changed&&!b.verified);
    assert(jbe_checkpoint(&a,0,UTILITY,get,set)==JBE_RESTORED);
    assert(!a.changed&&!a.verified&&cls==USER&&rel==-2);
    assert(sets==2&&gets==2);
    // The visible game's logic worker can be promoted from Background to
    // Utility while locked, then restored to its exact baseline on resume.
    assert(jbe_checkpoint(&a,1,BACKGROUND,get,set)==JBE_APPLIED);
    assert(a.changed&&a.applied==BACKGROUND&&cls==BACKGROUND);
    assert(jbe_checkpoint(&a,1,UTILITY,get,set)==JBE_APPLIED);
    assert(a.changed&&a.applied==UTILITY&&cls==UTILITY);
    int old_promotion=sets;assert(!jbe_checkpoint(&a,1,UTILITY,get,set)&&sets==old_promotion);
    assert(jbe_checkpoint(&a,0,UTILITY,get,set)==JBE_RESTORED);
    assert(!a.changed&&!a.verified&&!a.applied&&cls==USER&&rel==-2);
    for(int i=0;i<1000;i++){
        assert(jbe_checkpoint(&a,1,UTILITY,get,set)==JBE_APPLIED);
        assert(jbe_checkpoint(&a,0,UTILITY,get,set)==JBE_RESTORED);
    }
    // Ineligible workers never call the OS; no shared state.
    JarBoxEnergyWorker no={0};int old=sets;
    assert(!jbe_checkpoint(&no,1,UTILITY,get,set)&&sets==old);
    fail=1;
    assert(jbe_checkpoint(&b,1,UTILITY,get,set)==JBE_ERROR);
    assert(b.disabled&&!b.changed);
    old=sets;for(int i=0;i<1000;i++)assert(!jbe_checkpoint(&b,1,UTILITY,get,set));
    assert(sets==old);
    fail=0;wrong=1;cls=USER;rel=-2;
    assert(jbe_checkpoint(&a,1,UTILITY,get,set)==(JBE_ERROR|JBE_RESTORED));
    assert(a.disabled&&!a.changed&&cls==USER&&rel==-2);
    wrong=0;a=(JarBoxEnergyWorker){.baseline=USER,.relative=-2,.eligible=1};
    assert(jbe_checkpoint(&a,1,UTILITY,get,set)==JBE_APPLIED);
    fail=1;assert(jbe_checkpoint(&a,0,UTILITY,get,set)==JBE_RESTORE_ERROR);
    assert(a.changed&&!a.verified&&a.disabled);
    old=sets;fail=0;for(int i=0;i<16;i++)assert(!jbe_checkpoint(&a,0,UTILITY,get,set));
    assert(sets==old);
    assert(jbe_checkpoint(&a,0,UTILITY,get,set)==JBE_RESTORED);
    assert(!a.changed&&!a.verified&&cls==USER&&rel==-2);
    a=(JarBoxEnergyWorker){.baseline=DEFAULT,.eligible=1};cls=DEFAULT;rel=0;
    assert(jbe_checkpoint(&a,jbe_network_request(1,0),UTILITY,get,set)==JBE_APPLIED);
    assert(jbe_checkpoint(&a,jbe_network_request(1,1),UTILITY,get,set)==JBE_RESTORED);
    old=sets;for(int i=0;i<1000;i++)assert(!jbe_checkpoint(&a,jbe_network_request(i%2,1),UTILITY,get,set));
    assert(sets==old&&cls==DEFAULT);
    // A refused QoS request must not permanently disable an overnight tab.
    b=(JarBoxEnergyWorker){.baseline=DEFAULT,.eligible=1};cls=DEFAULT;rel=0;fail=1;
    assert(jbe_checkpoint(&b,1,UTILITY,get,set)==JBE_ERROR);
    jbe_note_retry(&b,100,0);
    old=sets;fail=0;
    assert(!jbe_retry_ready(&b,1,UINT64_C(5000000099)));
    assert(!jbe_retry_ready(&b,0,UINT64_C(5000000100)));
    assert(sets==old);
    assert(jbe_retry_ready(&b,1,UINT64_C(5000000100)));
    assert(jbe_checkpoint(&b,1,UTILITY,get,set)==JBE_APPLIED);
    fail=1;assert(jbe_checkpoint(&b,0,UTILITY,get,set)==JBE_RESTORE_ERROR);
    jbe_note_retry(&b,200,1);fail=0;
    assert(!jbe_retry_ready(&b,0,UINT64_C(1000000199)));
    assert(jbe_retry_ready(&b,0,UINT64_C(1000000200)));
    assert(jbe_checkpoint(&b,0,UTILITY,get,set)==JBE_RESTORED);
    assert(!b.verified&&cls==DEFAULT);
    return 0;
}
'''
DARWIN=r'''
#include <assert.h>
#include <pthread.h>
#include <pthread/qos.h>
#include "jarbox_energy_policy.h"
static int get(int *c,int *r){
    qos_class_t q=QOS_CLASS_UNSPECIFIED;
    int e=pthread_get_qos_class_np(pthread_self(),&q,r);*c=(int)q;return e;
}
static int set(int c,int r){return pthread_set_qos_class_self_np((qos_class_t)c,r);}
static void *worker(void *arg){
    (void)arg;
    assert(!set(QOS_CLASS_DEFAULT,0));
    int c=0,r=0;assert(!get(&c,&r)&&c==QOS_CLASS_DEFAULT&&r==0);
    JarBoxEnergyWorker w={.baseline=c,.relative=r,.eligible=1};
    for(int i=0;i<100;i++){
        assert(jbe_checkpoint(&w,1,QOS_CLASS_BACKGROUND,get,set)==JBE_APPLIED);
        assert(!get(&c,&r)&&c==QOS_CLASS_BACKGROUND&&r==0);
        assert(jbe_checkpoint(&w,0,QOS_CLASS_BACKGROUND,get,set)==JBE_RESTORED);
        assert(!get(&c,&r)&&c==QOS_CLASS_DEFAULT&&r==0);
    }
    return 0;
}
int main(void){
    pthread_t a,b;
    assert(!pthread_create(&a,0,worker,0));
    assert(!pthread_create(&b,0,worker,0));
    assert(!pthread_join(a,0));assert(!pthread_join(b,0));return 0;
}
'''
class EnergyPolicyTest(unittest.TestCase):
    def run_fixture(self,code):
        cc=shutil.which("cc")
        if not cc:self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td)/"policy.c";exe=p.with_suffix("")
            p.write_text(code)
            subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-O2","-pthread","-I",str(VM),str(p),"-o",str(exe)],check=True,timeout=30)
            subprocess.run([str(exe)],check=True,timeout=20)
    def test_transition_and_failure_differential(self):self.run_fixture(FAKE)
    def test_darwin_pthreads(self):
        import platform
        if platform.system()!="Darwin":self.skipTest("Darwin QoS API required")
        self.run_fixture(DARWIN)
    def test_scene_focus_and_late_start_model(self):
        b=(ROOT/"J2MEEmulator/NativeBridge/jvm_bridge.c").read_text()
        a=b.index("static void bridge_reconcile_sleep_locked(")
        z=b.index("\n}",b.index("void jvm_bridge_set_scene_active(",a))+2
        prelude=r'''
#include <stdint.h>
#include <stdatomic.h>
#include <pthread.h>
#include <assert.h>
static pthread_mutex_t g_bridge_focus_transition_lock=PTHREAD_MUTEX_INITIALIZER;
static atomic_int g_bridge_scene_active;
static atomic_uint_fast64_t g_bridge_background_keepalive_token;
static uint64_t g_bridge_focus;
static int ready[4],sleeping[4],calls;
static uint64_t jarbox_focus_visible(uint64_t *f){return *f;}
static int jvm_bridge_is_2d_running_for_token(uint64_t t){return t<4&&ready[t];}
static int jvm_bridge_scene_is_active(void){return atomic_load(&g_bridge_scene_active);}
static int treo_park_begin_for_token(uint64_t t,int ignored){(void)ignored;sleeping[t]=1;++calls;return 1;}
static int treo_park_end_for_token(uint64_t t){sleeping[t]=0;++calls;return 1;}
'''
        main=r'''
int main(void){
    ready[1]=ready[2]=1;
    for(int i=0;i<1000;++i){
        g_bridge_focus=1;jvm_bridge_set_scene_active(1);
        bridge_reconcile_sleep_locked(2);
        assert(!sleeping[1]&&sleeping[2]);
        g_bridge_focus=2;bridge_reconcile_sleep_locked(1);bridge_reconcile_sleep_locked(2);
        assert(sleeping[1]&&!sleeping[2]);
        jvm_bridge_set_scene_active(0);
        assert(sleeping[1]&&sleeping[2]);
        assert(atomic_load(&g_bridge_background_keepalive_token)==2);
        g_bridge_focus=3;ready[3]=0;
        int old=calls;jvm_bridge_set_scene_active(0);assert(calls==old);
        ready[3]=1;bridge_reconcile_sleep_locked(3);assert(sleeping[3]);
        jvm_bridge_set_scene_active(1);assert(!sleeping[3]&&sleeping[1]&&sleeping[2]);
        assert(atomic_load(&g_bridge_background_keepalive_token)==0);
        g_bridge_focus=0;bridge_reconcile_sleep_locked(3);assert(sleeping[3]);
        jvm_bridge_set_scene_active(1);assert(sleeping[1]&&sleeping[2]&&sleeping[3]);
    }
    return 0;
}
'''
        self.run_fixture(prelude+b[a:z]+main)
    def test_scoped_wiring(self):
        b=(ROOT/"J2MEEmulator/NativeBridge/jvm_bridge.c").read_text()
        f=b.split("void jvm_bridge_energy_checkpoint(JarBoxSession *s) {",1)[1].split("\n}",1)[0]
        for x in ("t->owner!=s","jbe_should_request","angel_sleep_requested","JARBOX_SESSION_STOPPING"):
            self.assertIn(x,f)
        self.assertNotIn("angel_sleep_gc",f)
        self.assertNotIn("angel_sleep_pressure",f)
        self.assertIn("t->kind!=JARBOX_CPU_JAVA && t->kind!=JARBOX_CPU_GC",b)
        self.assertIn("pthread_main_np()",b)
        self.assertIn("t->kind==JARBOX_CPU_RUNNER && g_bridge_dedicated_runner",b)
        self.assertIn("cls==QOS_CLASS_UNSPECIFIED || cls==QOS_CLASS_UTILITY || cls==QOS_CLASS_BACKGROUND",b)
        vc=(ROOT/"J2MEEmulator/UI/GameViewController.swift").read_text()
        self.assertIn("let runner = Thread {",vc)
        self.assertIn("jvm_bridge_mark_dedicated_runner()",vc)
        self.assertIn("runner.start()",vc)
        self.assertIn("if (s && t->owner==s) energy_end(t);",b)
        self.assertIn("jbe_checkpoint(&t->energy,requested,target_qos,energy_get,energy_set)",b)
        self.assertIn("jvm_bridge_gameplay_worker",b)
        self.assertIn("gameplay_worker",f)
        self.assertIn("g_bridge_background_keepalive_token",f)
        self.assertIn("QOS_CLASS_UTILITY:QOS_CLASS_BACKGROUND",f)
        self.assertIn("jvm_bridge_scene_is_active()==0",f)
        self.assertIn("atomic_compare_exchange_strong_explicit(&g_bridge_background_keepalive_token",b)
        self.assertIn("energy_gameplay_utility",b)
        u=(VM/"jvm_util.c").read_text()
        self.assertIn("jvm_bridge_energy_checkpoint(runtime->jvm->session);",u)
        block=u.split("void jthread_block_enter(Runtime *runtime) {",1)[1].split("\n}",1)[0]
        self.assertLess(block.index("jvm_bridge_energy_checkpoint"),block.index("is_blocking = 1"))
        sleep=u.split("s32 jthread_sleep(Runtime *runtime, s64 ms) {",1)[1].split("\n}",1)[0]
        self.assertIn("threadSleep(remain < PERIOD ? remain : PERIOD);",sleep)
        self.assertIn("jvm_bridge_energy_checkpoint(runtime->jvm->session);",sleep)
        io=(VM/"jni_io.c").read_text()
        receive=io.split("static s32 sock_recv_raw(",1)[1].split("\n}",1)[0]
        self.assertIn("s32 wait = 100;",receive)
        self.assertIn("jvm_bridge_energy_checkpoint(runtime->jvm->session);",receive)
        self.assertNotIn("threadSleep(",receive)
        self.assertIn("requested=jbe_network_request",f)
        for name in ("jarbox_socket_connect","org_mini_net_SocketNative_readBuf","org_mini_net_SocketNative_writeBuf","jarbox_java_socket_read_stream","org_mini_net_SocketNative_sslc_read","org_mini_net_SocketNative_sslc_write"):
            body=io.split(name+"(Runtime *runtime,",1)[1].split("\n}",1)[0]
            self.assertLess(body.index("JBN_WORKER(runtime)"),body.index("jthread_block_enter(runtime)"))
        g=(VM/"garbage.c").read_text()
        self.assertIn("jvm_bridge_energy_checkpoint(jvm->session);",g)
        collect=g.split("s64 _garbage_collect(GcCollector *collector) {",1)[1].split("\\n}",1)[0]
        self.assertEqual(collect.count("jvm_bridge_gc_critical(jvm->session,1)"),1)
        self.assertEqual(collect.count("jvm_bridge_gc_critical(jvm->session,0)"),3)
        self.assertLess(collect.index("jvm_bridge_gc_critical(jvm->session,1)"),collect.index("vm_share_lock(jvm)"))
        self.assertIn("core_residency=unknown",(ROOT/"J2MEEmulator/UI/GameViewController.swift").read_text())
if __name__=="__main__":unittest.main()
