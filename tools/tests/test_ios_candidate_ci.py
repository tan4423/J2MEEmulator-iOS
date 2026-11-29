import tempfile
import unittest
import plistlib
from pathlib import Path
from zipfile import ZipFile
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from run_ios_candidate_ci import ENERGY, prepare, verify_ipa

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

    def test_archive(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'test.ipa'
            for configuration, value in [('control','0'),('energy','1')]:
                profile='ultrasleep-1_energy-qos-'+value+'_crop-v2-1'
                for actual,sha,extra in [(profile,'a',False),(profile,'b',False),(profile, 'a', True),(profile+'_old-1','a',False)]:
                    with ZipFile(p,'w') as z:
                        z.writestr('Payload/JarBox.app/Info.plist',plistlib.dumps({'JarBoxPerfProfile':actual,'JarBoxBuildCommit':sha}))
                        if extra: z.writestr('Payload/Other.app/Info.plist',b'')
                    if actual==profile and sha=='a' and not extra:
                        self.assertEqual(verify_ipa(p,'a',configuration),profile)
                        with self.assertRaises(ValueError): verify_ipa(p,'a','energy' if configuration=='control' else 'control')
                    else:
                        with self.assertRaises(ValueError): verify_ipa(p,'a',configuration)

if __name__=='__main__': unittest.main()
