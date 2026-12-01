"""Parser and non-exclusive sampled allocation attribution invariants."""
import unittest
from startup_budget_bench import parse_budget,parse_alloc_diagnostics,NAMES

def fixture(alloc_wall=0,period=128):
    lines=[]
    for phase,wall in ((3,100),(4,10)):
        lines.append(f"LAB_STARTUP_BUDGET phase={phase} valid=1 wall_ns={wall} cpu_ns={wall}")
        for name in sorted(NAMES):
            bw=wall if name=="other" else alloc_wall if name=="alloc" else 0
            calls=(128 if phase==3 else 1) if name=="alloc" else 0
            lines.append(f"LAB_STARTUP_BUCKET phase={phase} name={name} wall_ns={bw} cpu_ns={bw} calls={calls}")
        for kind,calls,sample in (("instance",96 if phase==3 else 1,5 if phase==3 else 2),("array",32 if phase==3 else 0,3 if phase==3 else 0)):
            sampled=(calls+127)//128
            lines.append(f"LAB_STARTUP_ALLOC_SAMPLE phase={phase} kind={kind} period={period} calls={calls} bytes={calls*16} sampled_calls={sampled} malloc_sample_wall_ns={sample if sampled else 0} malloc_sample_cpu_ns={sample if sampled else 0} post_sample_wall_ns={sample if sampled else 0} post_sample_cpu_ns={sample if sampled else 0} estimated_malloc_wall_ns={sample*calls//sampled if sampled else 0} estimated_malloc_cpu_ns={sample*calls//sampled if sampled else 0} estimated_post_wall_ns={sample*calls//sampled if sampled else 0} estimated_post_cpu_ns={sample*calls//sampled if sampled else 0}")
        lines.append(f"LAB_STARTUP_GC_WORKER phase={phase} cpu_ns=3 cycles=1")
    return "\n".join(lines)

class StartupBudgetTest(unittest.TestCase):
    def test_exact_nonexclusive_sample(self):
        result=parse_budget(fixture())
        self.assertEqual(result["3"]["allocation_samples"]["instance"]["estimated_malloc_wall_ns"],480)
        self.assertEqual(result["3"]["allocation_samples"]["array"]["calls"],32)
        self.assertEqual(result["3"]["buckets"]["alloc"]["wall_ns"],0)
        self.assertEqual(result["3"]["buckets"]["alloc"]["calls"],128)
        self.assertEqual(result["3"]["gc_worker"],{"cpu_ns":3,"cycles":1})
    def test_reject_allocation_double_count(self):
        with self.assertRaises(ValueError):parse_budget(fixture(alloc_wall=1))
    def test_reject_wrong_sampling_period(self):
        with self.assertRaises(ValueError):parse_budget(fixture(period=64))
    def test_reject_missing_sample(self):
        with self.assertRaises(ValueError):parse_budget("\n".join(x for x in fixture().splitlines() if "ALLOC_SAMPLE" not in x))

    def test_allocation_type_conservation(self):
        log=fixture()+"\nLAB_STARTUP_ALLOC_TYPE phase=3 kind=instance samples=1 bytes=16 name_hex=61\nLAB_STARTUP_ALLOC_TYPES phase=3 total=2 omitted=1 unrecorded=0\nLAB_STARTUP_ALLOC_TYPES phase=4 total=1 omitted=1 unrecorded=1\nLAB_STARTUP_CLOCK_CAL valid=1 n=4096 first_wall_ns=4096 first_cpu_ns=4096 second_wall_ns=4096 second_cpu_ns=4096"
        r=parse_alloc_diagnostics(log,parse_budget(log))
        self.assertEqual(r["types"]["3"]["top"][0]["name"],"a")
        with self.assertRaises(ValueError):parse_alloc_diagnostics(log.replace("total=2 omitted=1","total=2 omitted=0"),parse_budget(log))
if __name__=="__main__":unittest.main()

    def test_clock_calibrated_allocation_estimate(self):
        from startup_budget_bench import parse_alloc_diagnostics
        budget={}
        for phase in ("3","4"):
            kinds={}
            for kind,calls,sampled,mw,pw,mc,pc in (("instance",128 if phase=="3" else 0,1 if phase=="3" else 0,10 if phase=="3" else 0,8 if phase=="3" else 0,10 if phase=="3" else 0,8 if phase=="3" else 0),("array",0,0,0,0,0,0)):
                kinds[kind]={"calls":calls,"sampled_calls":sampled,"malloc_sample_wall_ns":mw,"post_sample_wall_ns":pw,"malloc_sample_cpu_ns":mc,"post_sample_cpu_ns":pc,"estimated_malloc_wall_ns":mw*calls//sampled if sampled else 0,"estimated_post_wall_ns":pw*calls//sampled if sampled else 0}
            budget[phase]={"allocation_samples":kinds}
        log="\n".join([
            "LAB_STARTUP_ALLOC_TYPE phase=3 kind=instance samples=1 bytes=16 name_hex=6a6176612f6c616e672f537472696e67",
            "LAB_STARTUP_ALLOC_TYPES phase=3 total=1 omitted=0 unrecorded=0",
            "LAB_STARTUP_ALLOC_TYPES phase=4 total=0 omitted=0 unrecorded=0",
            "LAB_STARTUP_CLOCK_CAL valid=1 n=4096 first_wall_ns=4096 first_cpu_ns=4096 second_wall_ns=4096 second_cpu_ns=4096",
        ])
        result=parse_alloc_diagnostics(log,budget)
        self.assertEqual(result["corrected_allocation_estimates"]["3"]["corrected_total_wall_ns"],2048)
        self.assertEqual(result["corrected_allocation_estimates"]["3"]["clock_overhead_estimated_wall_ns"],256)
