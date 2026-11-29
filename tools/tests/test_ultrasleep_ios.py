"""UltraSleep iOS wiring: host contracts, not device performance evidence."""
from pathlib import Path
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
    def test_gc_and_display_pressure(self):
        g=(ROOT/"J2MEEmulator/minijvm/jvm/garbage.c").read_text()
        self.assertIn("if (park_intent && !__atomic_load_n(&sleep_state->angel_sleep_pressure",g)
        self.assertIn("&& jvm_bridge_memory_state_cached() != 0",g)
        self.assertIn("jarbox_sleep_gc_period((int)desired, sleep_active",g)
        self.assertIn("desired > jvm->garbage_collect_period_ms && heap < threshold",g)
        n=(ROOT/"J2MEEmulator/NativeBridge/j2me_input.c").read_text()
        p=n.split("static s32 n_displayWaitIfUnchanged(",1)[1].split("\n}",1)[0]
        self.assertLess(p.index("jthread_block_enter(runtime)"),p.index("pthread_mutex_lock(&ctx->display_wait_lock)"))
        self.assertLess(p.index("pthread_mutex_unlock(&ctx->display_wait_lock)"),p.index("jthread_block_exit(runtime)"))
        self.assertIn("pthread_cond_timedwait_relative_np",p)
        self.assertIn("ctx->ring.read_pos",p)
        self.assertIn("ctx->display_wait_sequence == seq",p)
if __name__=="__main__": unittest.main()
