"""Parser and non-exclusive sampled allocation attribution invariants."""
import unittest
from startup_budget_bench import parse_budget,NAMES

def fixture(alloc_wall=0,period=128):
    lines=[]
    for phase,wall,calls,sampled,sample_wall in ((3,100,128,1,5),(4,10,1,1,2)):
        lines.append(f"LAB_STARTUP_BUDGET phase={phase} valid=1 wall_ns={wall} cpu_ns={wall}")
        for name in sorted(NAMES):
            bw=wall if name=="other" else alloc_wall if name=="alloc" else 0
            bc=bw
            count=calls if name=="alloc" else 0
            lines.append(f"LAB_STARTUP_BUCKET phase={phase} name={name} wall_ns={bw} cpu_ns={bc} calls={count}")
        sw=sample_wall if phase==3 else 2
        lines.append(f"LAB_STARTUP_ALLOC_SAMPLE phase={phase} period={period} calls={calls} sampled_calls={sampled} sample_wall_ns={sw} sample_cpu_ns={sw} estimated_wall_ns={sw*calls//sampled} estimated_cpu_ns={sw*calls//sampled}")
        lines.append(f"LAB_STARTUP_GC_WORKER phase={phase} cpu_ns=3 cycles=1")
    return "\n".join(lines)

class StartupBudgetTest(unittest.TestCase):
    def test_exact_nonexclusive_sample(self):
        result=parse_budget(fixture())
        self.assertEqual(result["3"]["allocation_sample"]["estimated_wall_ns"],640)
        self.assertEqual(result["3"]["buckets"]["alloc"]["wall_ns"],0)
        self.assertEqual(result["3"]["buckets"]["alloc"]["calls"],128)
        self.assertEqual(result["3"]["gc_worker"],{"cpu_ns":3,"cycles":1})
    def test_reject_allocation_double_count(self):
        with self.assertRaises(ValueError):parse_budget(fixture(alloc_wall=1))
    def test_reject_wrong_sampling_period(self):
        with self.assertRaises(ValueError):parse_budget(fixture(period=64))
    def test_reject_missing_sample(self):
        with self.assertRaises(ValueError):parse_budget("\n".join(x for x in fixture().splitlines() if "ALLOC_SAMPLE" not in x))

if __name__=="__main__":unittest.main()
