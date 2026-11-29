"""Production counter, role, rate-window and exact trace host checks."""
from pathlib import Path
import subprocess
import tempfile
import unittest
import shutil
ROOT=Path(__file__).resolve().parents[2]
CORE=ROOT/"J2MEEmulator/minijvm/jvm"
C=r"""
#include <assert.h>
#include "jarbox_cpu_window.h"
#include "jarbox_background_trace.h"
int main(void) {
    JarBoxGameHealth a={.profile=2},b={.profile=1};
    unsigned tick=jbh_role("Class_hac","a","()V");
    unsigned autoRun=jbh_role("Class_hpa","run","()V");
    unsigned screenRun=jbh_role("Class_hxb","run","()V");
    assert(jbh_owned_role(&a,tick)==JBH_WORLD && !jbh_owned_role(&b,tick));
    assert(jbh_call_role(&a,autoRun,550)==JBH_AUTO_CALLER);
    assert(!jbh_call_role(&a,autoRun,549) && !jbh_call_role(&b,autoRun,550));
    assert(jbh_call_role(&a,screenRun,226)==JBH_SCREEN_CALLER);
    assert(!jbh_role("Class_hac","a","(I)V"));
    assert(jbh_owned_role(&b,jbh_role("bp","J","()V"))==JBH_CHARACTER);
    assert(jbh_owned_role(&a,jbh_role("Class_hhh","a","(LClass_bk;)V"))==JBH_QUEUE);
    JarBoxCpuPoint p={.wall_ns=100,.health=jbh_snapshot(&a)};
    JarBoxCpuHistory hist={0};
    jarbox_cpu_history_transition(&hist,0,p);
    for(int i=0;i<250;i++)jbh_note(&a,JBH_WORLD);
    for(int i=0;i<100;i++)jbh_note(&a,JBH_AUTO_CALLER);
    jbh_io(&a,1,50); jbh_io(&a,1,0);jbh_io(&a,0,20);jbh_io(&a,0,-1);
    jbh_connect(&a,0);jbh_connect(&a,-1);
    JarBoxCpuPoint q={.wall_ns=10000000100ULL,.health=jbh_snapshot(&a)};
    jarbox_cpu_history_transition(&hist,1,q);
    assert(hist.last_visible.health.world_ticks==250 && hist.last_visible.health.auto_calls==100);
    assert(hist.last_visible.health.rx_ops==1 && hist.last_visible.health.rx_bytes==50);
    assert(hist.last_visible.health.tx_ops==1 && hist.last_visible.health.tx_bytes==20);
    assert(hist.last_visible.health.tx_error==1 && hist.last_visible.health.connects_ok==1 && hist.last_visible.health.connects_failed==1);
    assert(!jbh_snapshot(&b).world_ticks);
    jbh_note(&a,JBH_WORLD);
    JarBoxCpuPoint r={.wall_ns=11000000100ULL,.health=jbh_snapshot(&a)};
    assert(jarbox_cpu_history_snapshot(&hist,r).current.health.world_ticks==1);
    JarBoxBackgroundTrace tr={0};JarBoxBackgroundProgress out={0};
    assert(jarbox_background_begin(&tr,100));
    jarbox_background_note_interval(&tr,110,0);
    jarbox_background_note_interval(&tr,120,0);
    jarbox_background_note_interval(&tr,220,0);
    assert(jarbox_background_end(&tr,230,&out));
    assert(out.samples==3 && out.max_gap_ns==100);
    return 0;
}
"""
class GameHealthTest(unittest.TestCase):
    def test_semantic_counts_owner_windows_and_gap(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("C compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            p=Path(td)/"test.c";exe=p.with_suffix("")
            p.write_text(C)
            subprocess.run([cc,"-std=c11","-Wall","-Wextra","-Werror","-I",str(CORE),str(p),"-o",str(exe)],check=True,timeout=30)
            subprocess.run([str(exe)],check=True,timeout=10)
    def test_wiring(self):
        interp=(CORE/"interpreter.c").read_text()
        self.assertIn("ret==RUNTIME_STATUS_NORMAL && method->game_health_role",interp)
        self.assertEqual(interp.count("JBH_AFTER_CALL(runtime,method,ret);"),interp.count("ret = execute_method_impl(m, runtime);"))
        bridge=(ROOT/"J2MEEmulator/NativeBridge/jvm_bridge.c").read_text()
        self.assertIn("if (ninja_match) health_profile=treo_ninja_core_archive_profile(midlet_jar);",bridge)
        self.assertIn("p.health=jbh_snapshot",bridge)
        scene=(ROOT/"J2MEEmulator/SceneDelegate.swift").read_text()
        self.assertIn("world_gap_max_ns",scene)
        self.assertIn("semantic_tick_unavailable",scene)
        self.assertNotIn("DispatchSource.makeTimerSource",scene)
if __name__=="__main__":unittest.main()
