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
#include "jarbox_combat_recorder.h"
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
    a.exact_nick=1;
    JarBoxGameHealth observed={.profile=2,.exact_nick=1};
    jbh_nick_call_observe(&observed,autoRun,13,1,1,100);
    jbh_nick_call_observe(&observed,autoRun,13,1,0,101);
    jbh_nick_call_observe(&observed,autoRun,13,0,-1,102);
    jbh_nick_call_observe(&observed,autoRun,550,0,-1,103);
    unsigned character=jbh_role("Class_hda","n1","()V");
    jbh_nick_call_observe(&observed,character,364,1,-1,104);
    jbh_nick_call_observe(&observed,character,364,0,-1,105);
    jbh_nick_call_observe(&observed,autoRun,12,1,1,106);
    jbh_nick_call_observe(&observed,autoRun,13,1,9,107);
    assert(observed.auto_gate_ready.count==1 && observed.auto_gate_blocked.count==1);
    assert(observed.auto_gate_exception.count==1 && observed.auto_strategy_exception.count==1);
    assert(observed.skill_q_return.count==1 && observed.skill_q_exception.count==1);
    JarBoxGameHealth unknown={.profile=2};
    jbh_nick_call_observe(&unknown,autoRun,13,1,1,108);
    assert(!unknown.auto_gate_ready.count);
    JarBoxGameHealth delta=jbh_delta((JarBoxGameHealth){.profile=2,.exact_nick=1},jbh_snapshot(&observed));
    assert(delta.auto_gate_ready.count==1 && (delta.skill_q_return.last>>16)==104);
    assert(jbh_owned_role(&a,jbh_role("Class_hii","k4","(I)Z"))==JBH_ROUTE);
    assert(jbh_owned_role(&a,jbh_role("Class_hbd","h","(LClass_bk;)Z"))==JBH_STONE_REPLY);
    assert(!jbh_field_role("Class_hii","o4","I"));
    assert(jbh_field_role("Class_hii","o4","S")==JBH_F_MAP);
    jbh_field_note(&b,JBH_F_STONE,3,100,66);
    assert(!b.stone_s3.count);
    JarBoxGameHealth before=jbh_snapshot(&a);
    jbh_field_note(&a,JBH_F_STONE,1,101,252);
    jbh_field_note(&a,JBH_F_STONE,3,120,66);
    jbh_field_note(&a,JBH_F_MAP,37,130,2645);
    jbh_mark(&a.route_fail,140,37);
    jbh_mark(&a.route_fail,139,19);
    jbh_mark(&a.rx_timeout,145,-2);
    JarBoxGameHealth after=jbh_snapshot(&a),d=jbh_delta(before,after);
    assert(d.stone_s1.count==1 && d.stone_s3.count==1 && (d.stone_s3.last>>16)==120);
    assert((int16_t)d.map_id.last==37 && d.route_fail.count==2);
    assert((d.route_fail.last>>16)==140 && (int16_t)d.route_fail.last==37);
    assert((int16_t)d.rx_timeout.last==-2);
    assert(!jbh_delta(after,after).stone_s3.last);
    jbh_delay(&a.rx_resume_ms,1000999999,1000000000);
    assert(a.rx_resume_ms.count==0);
    jbh_delay(&a.rx_resume_ms,1003000000,1000000000);
    assert(a.rx_resume_ms.count==1 && (int16_t)a.rx_resume_ms.last==3);
    jbh_delay(&a.gc_gate_ms,1000000000,1003000000);
    assert(!a.gc_gate_ms.count);
    JarBoxGameHealth hb=jbh_snapshot(&a);
    jbh_latency(&a.rx_resume_latency,1000,1000);
    jbh_latency(&a.rx_resume_latency,2000,1000);
    jbh_latency(&a.rx_resume_latency,2001,1000);
    jbh_latency(&a.tx_native_latency,50001001,1000);
    jbh_latency(&a.gc_gate_latency,999,1000);
    JarBoxGameHealth hd=jbh_delta(hb,jbh_snapshot(&a));
    assert(hd.rx_resume_latency.bins[0]==2 && hd.rx_resume_latency.bins[1]==1);
    assert(hd.tx_native_latency.bins[15]==1 && !hd.gc_gate_latency.bins[0]);
    assert(jbh_snapshot(&a).rx_resume_latency.bins[0]==2);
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
    jbh_combat_call(&observed,JBH_COMBAT_AUTO_A,2266,1,-1,200);
    jbh_combat_call(&observed,JBH_COMBAT_AUTO_N,2793,1,-1,201);
    jbh_combat_call(&observed,JBH_COMBAT_AUTO_A,2209,1,0,202);
    jbh_combat_call(&unknown,JBH_COMBAT_AUTO_A,2266,1,-1,203);
    assert(observed.combat_auto_a.count==1 && observed.combat_auto_n.count==1);
    assert(observed.combat_e4_blocked.count==1 && !unknown.combat_auto_a.count);
    JarBoxCombatRecorder rec={0},copy={0};
    JarBoxCombatRow row={.ms=10000,.world=100,.ready=10,.service=5,.valid=JBC_S6|JBC_FA,.refs=JBC_FA};
    assert(jbc_begin(&rec,row.ms));jbc_record_locked(&rec,row);
    assert(!jbc_begin(&rec,row.ms+100));
    for(int k=1;k<=7;k++) {
        row.ms+=10000;row.world+=100;row.ready+=10;
        assert(jbc_begin(&rec,row.ms));jbc_record_locked(&rec,row);
    }
    assert(jbc_duration(&rec.active)==70000 && rec.longest.valid);
    row.ms+=10000;row.service++;
    assert(jbc_begin(&rec,row.ms));jbc_record_locked(&rec,row);
    assert(!rec.active.valid && rec.incidents_total==1 && rec.longest.closed);
    for(unsigned k=0;k<JBC_ROWS+3;k++) {
        row.ms+=10000;row.service++;
        assert(jbc_begin(&rec,row.ms));jbc_record_locked(&rec,row);
    }
    assert(jbc_copy(&rec,&copy) && copy.incidents_total==1 && copy.longest.closed);
    char report[100000];jbc_report(&copy,report,sizeof(report));
    assert(strstr(report,"JARBOX_COMBAT_RECORDER") && strstr(report,"quiet_ms=70000"));
    assert(!strstr(report,"TRUNCATED"));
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
        self.assertIn("if (ninja_match) health_profile=treo_ninja_core_archive_profile(midlet_jar,&health_exact_nick);",bridge)
        self.assertIn("p.health=jbh_snapshot",bridge)
        scene=(ROOT/"J2MEEmulator/SceneDelegate.swift").read_text()
        self.assertIn("world_gap_max_ns",scene)
        self.assertIn("jbh_nick_call_observe(h,tag,site",interp)
        self.assertIn("gate_ready_pct",scene)
        self.assertIn("strategy_per_ready_check",scene)
        self.assertIn("semantic_tick_unavailable",scene)
        self.assertNotIn("DispatchSource.makeTimerSource",scene)
        self.assertIn('healthEvents(h, scope: "background_delta")',scene)
        self.assertIn("JBH_STATIC_WRITE(runtime,method,fi,sp->ivalue);",interp)
if __name__=="__main__":unittest.main()
