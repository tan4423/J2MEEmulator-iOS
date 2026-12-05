import tempfile
import unittest
import plistlib
from pathlib import Path
from zipfile import ZipFile
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from run_ios_candidate_ci import ENERGY, FULL_SUITE, prepare, verify_ipa, select_validation

def config():
    return {'workflows': {'jit-probe-unsigned': {
        'environment': {'vars': {ENERGY: '1'}},
        'scripts': [{'name': 'Build and package unsigned iPhone IPA', 'script': 'set -euo pipefail\ntrue'}]
    }}}

class IOSCandidateTest(unittest.TestCase):
    def test_isolation(self):
        c=config()
        _, a=prepare(c,'control',{'PATH':'/bin','JARBOX_OLD_EXPERIMENT':'1',ENERGY:'1'})
        _, b=prepare(c,'energy',{'PATH':'/bin','JARBOX_OLD_EXPERIMENT':'1',ENERGY:'0'})
        self.assertEqual(a,{'PATH':'/bin',ENERGY:'0'})
        self.assertEqual(b,{'PATH':'/bin',ENERGY:'1'})
        self.assertEqual(c['workflows']['jit-probe-unsigned']['environment']['vars'],{ENERGY:'1'})
        with self.assertRaises(ValueError): prepare(c,'headless',{})
        c['workflows']['jit-probe-unsigned']['environment']['vars']['JARBOX_OLD_EXPERIMENT']='0'
        with self.assertRaises(ValueError): prepare(c,'energy',{})

    def test_validation_lanes(self):
        recipe = 'set -euo pipefail\n' + FULL_SUITE + '\n' + 'javac patch.java\nxcodebuild build\nverify_ipa\nverify_dsym\n'
        self.assertEqual(select_validation(recipe, 'full'), recipe)
        fast = select_validation(recipe, 'fast')
        expected = recipe.replace(FULL_SUITE, "echo '[JarBoxCI] validation=fast; full host suite not run in this job'")
        self.assertEqual(fast, expected)
        for bad in (recipe.replace(FULL_SUITE, 'true'), recipe + FULL_SUITE + '\n'):
            with self.assertRaises(ValueError):
                select_validation(bad, 'fast')
        with self.assertRaises(ValueError):
            select_validation(recipe, 'unknown')

    def test_actual_recipe_fast_removes_only_suite(self):
        try:
            import yaml
        except ImportError:
            self.skipTest('PyYAML unavailable; candidate workflow installs it')
        root = Path(__file__).resolve().parents[2]
        recipe, _ = prepare(yaml.safe_load((root / 'codemagic.yaml').read_text()), 'energy', {})
        self.assertEqual(recipe.count(FULL_SUITE), 1)
        self.assertEqual(select_validation(recipe, 'fast'), recipe.replace(
            FULL_SUITE, "echo '[JarBoxCI] validation=fast; full host suite not run in this job'"))

    def test_archive(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'test.ipa'
            for configuration, value in [('control','0'),('energy','1')]:
                profile='ultrasleep-1_energy-qos-'+value+'_crop-v2-1_close-event-sleep-1_close-early-gc-1'
                for actual,sha,extra in [(profile,'a',False),(profile,'b',False),(profile, 'a', True),(profile+'_old-1','a',False)]:
                    with ZipFile(p,'w') as z:
                        z.writestr('Payload/JarBox.app/Info.plist',plistlib.dumps({'JarBoxPerfProfile':actual,'JarBoxBuildCommit':sha}))
                        if extra: z.writestr('Payload/Other.app/Info.plist',b'')
                    if actual==profile and sha=='a' and not extra:
                        self.assertEqual(verify_ipa(p,'a',configuration),profile)
                        with self.assertRaises(ValueError): verify_ipa(p,'a','energy' if configuration=='control' else 'control')
                    else:
                        with self.assertRaises(ValueError): verify_ipa(p,'a',configuration)

    def test_standard_lane_is_single_profile_and_excludes_retired_debug(self):
        root = Path(__file__).resolve().parents[2]
        recipe = (root / 'codemagic.yaml').read_text()
        workflow = (root / '.github/workflows/jarbox-ios-v16-single-backing-ab.yml').read_text()
        render = (root / 'J2MEEmulator/NativeBridge/j2me_render.m').read_text()
        self.assertIn('name: JarBox Standard iOS IPA', workflow)
        self.assertIn('CONFIGURATION: energy', workflow)
        self.assertNotIn('matrix:', workflow)
        self.assertIn('--validation full', workflow)
        self.assertIn('JarBox-V16-Standard-unsigned.ipa', workflow)
        self.assertNotIn('-DJARBOX_IMAGE_DIAG_V19=1', recipe)
        self.assertNotIn('TreoJITProbe.o', recipe)
        self.assertNotIn('treo_nso_work_probe', render)
        self.assertNotIn('treo_main_qos_begin', render)
        self.assertIn('#define JARBOX_DECODED_SINGLE_BACKING 1', render)
        for flag in ('TREO_IOS_GAME_JIT', 'TREO_CROP_CACHE_V2', 'JARBOX_RESOURCE_FAST',
                     'JARBOX_CLASS_DATA_IOS', 'TREO_VM_EVENT_SLEEP_EXPERIMENT',
                     'JARBOX_CLOSE_EARLY_GC_WAKE', 'TREO_ENERGY_QOS'):
            self.assertIn('-D' + flag + '=1', recipe)
        for marker in ('class_data:eligible=', 'cache_miss_or_bypass=', 'startup_images:phase='):
            self.assertIn(marker, workflow)

if __name__=='__main__': unittest.main()
