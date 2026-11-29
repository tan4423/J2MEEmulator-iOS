"""UltraSleep iOS wiring: host contracts, not device performance evidence."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[2]
class UltraSleepIOSTest(unittest.TestCase):
    def test_owner_admission_and_safe_fallback(self):
        r=(ROOT/"J2MEEmulator/NativeBridge/j2me_render.m").read_text()
        p=r.split("static void treo_park_transition_visitor(",1)[1].split("\n}",1)[0]
        self.assertIn("const int requested=entering && change->allow_sleep;",p)
        self.assertIn("treo_apply_mode_locked(vm,entering?1:0",p)
        self.assertIn("jvm_bridge_is_2d_running_for_token(token), 0, 1",r)
        self.assertIn("jarbox_ninja_core_arm(&state->ninja_core,0)",p)
        d=(ROOT/"j2me_api/src/javax/microedition/lcdui/Display.java").read_text()
        reconcile=d.split("private void reconcileSleepIntent()",1)[1].split("// Preserve the native screen",1)[0]
        self.assertIn("synchronized (screenChange) { target = sleepSaved; }",reconcile)
        self.assertIn("!((Canvas)target).sleepEligible()",reconcile)
        self.assertIn("if ((requested != 0) != asleep) toggleSleep();",reconcile)
        self.assertIn("if (lastEventQueueEnergyIntent != requested)",reconcile)
        self.assertIn("eventQueue.schedulingPolicyChanged();",reconcile)
        self.assertLess(reconcile.index("eventQueue.schedulingPolicyChanged();"),reconcile.index("boolean asleep"))
        q=(ROOT/"j2me_api/src/javax/microedition/lcdui/event/EventQueue.java").read_text()
        signal=q.split("public void schedulingPolicyChanged() {",1)[1].split("\n    }",1)[0]
        self.assertIn("queue.notifyAll()",signal)
        self.assertNotIn("postEvent",signal)
        self.assertNotIn("interrupt",signal)
    def test_logical_display_identity_and_physical_visibility(self):
        d=(ROOT/"j2me_api/src/javax/microedition/lcdui/Display.java").read_text()
        v=(ROOT/"j2me_api/src/javax/microedition/lcdui/Displayable.java").read_text()
        current=d.split("public Displayable getCurrent() {",1)[1].split("\n    }",1)[0]
        self.assertIn("synchronized (screenChange)",current)
        self.assertIn("current == sleepScreen ? sleepSaved : current",current)
        self.assertIn("return Display.isPhysicallyCurrent(this);",v)
        self.assertIn("if (NativeBridge.angelSleepRequested() < 0) toggleSleep();",d)
        self.assertIn("public static synchronized Display getDisplay(MIDlet midlet)",d)
    def test_gc_and_display_pressure(self):
        g=(ROOT/"J2MEEmulator/minijvm/jvm/garbage.c").read_text()
        self.assertIn("park_intent ? jvm_bridge_memory_state_cached() : 0",g)
        self.assertIn("jarbox_sleep_pressure_next(park_intent, pressure",g)
        self.assertIn("sleep_healthy_since",g)
        self.assertIn("jarbox_sleep_gc_period((int)desired, sleep_active",g)
        self.assertIn("desired > jvm->garbage_collect_period_ms && heap < threshold",g)
        n=(ROOT/"J2MEEmulator/NativeBridge/j2me_input.c").read_text()
        p=n.split("static s32 n_displayWaitIfUnchanged(",1)[1].split("\n}",1)[0]
        self.assertLess(p.index("jthread_block_enter(runtime)"),p.index("pthread_mutex_lock(&ctx->display_wait_lock)"))
        self.assertLess(p.index("pthread_mutex_unlock(&ctx->display_wait_lock)"),p.index("jthread_block_exit(runtime)"))
        self.assertIn("pthread_cond_timedwait_relative_np",p)
        self.assertIn("ctx->ring.read_pos",p)
        self.assertIn("ctx->display_wait_sequence == seq",p)
        self.assertIn("if (milliseconds > 1000) milliseconds = 1000",p)
        d=(ROOT/"j2me_api/src/javax/microedition/lcdui/Display.java").read_text()
        timeout=d.split("private int displayWaitTimeout() {",1)[1].split("private void tickSleepAlert()",1)[0]
        self.assertIn("NativeBridge.angelSleepRequested() > 0 ? 1000 : 250",timeout)
        self.assertIn("Math.min((long)watchdog, (left + 999999L) / 1000000L)",timeout)
        self.assertIn("if (left <= 0) return 1",timeout)
    def test_pressure_recovery(self):
        cc=shutil.which("cc")
        if not cc: self.skipTest("host compiler unavailable")
        fixture=r'''
#include <assert.h>
#include "jarbox_sleep_gc.h"
int main(void) {
    int64_t since=-1;
    assert(jarbox_sleep_pressure_next(1,0,1,100,1000,0,&since)==1);
    assert(jarbox_sleep_pressure_next(1,1,0,100,1000,100,&since)==1);
    assert(jarbox_sleep_pressure_next(1,1,0,100,1000,5099,&since)==1);
    assert(jarbox_sleep_pressure_next(1,1,0,100,1000,5100,&since)==0);
    assert(jarbox_sleep_pressure_next(1,1,0,100,1000,6000,&since)==1);
    assert(jarbox_sleep_pressure_next(1,1,1,100,1000,9000,&since)==1);
    assert(since==-1);
    assert(jarbox_sleep_pressure_next(1,1,0,800,1000,10000,&since)==1);
    assert(since==-1);
    assert(jarbox_sleep_pressure_next(1,1,0,100,1000,11000,&since)==1);
    assert(jarbox_sleep_pressure_next(0,1,0,100,1000,16000,&since)==1);
    assert(since==-1);
    assert(jarbox_sleep_pressure_next(1,1,0,100,1000,17000,&since)==1);
    assert(jarbox_sleep_pressure_next(1,1,0,100,1000,16000,&since)==1);
    assert(jarbox_sleep_pressure_next(1,1,0,100,1000,21000,&since)==0);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as td:
            src=Path(td)/"pressure.c"; exe=Path(td)/"pressure"
            src.write_text(fixture)
            subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-I",
                str(ROOT/"J2MEEmulator/minijvm/jvm"),str(src),"-o",str(exe)],check=True,timeout=20)
            subprocess.run([str(exe)],check=True,timeout=10)
if __name__=="__main__": unittest.main()
