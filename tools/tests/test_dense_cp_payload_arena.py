"""Dense two-ended CP arena, exact boundary and refusal oracle."""
from pathlib import Path
import shutil,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
V=ROOT/"J2MEEmulator/minijvm"
class PayloadArena(unittest.TestCase):
    def test_ownership(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("compiler unavailable")
        with tempfile.TemporaryDirectory() as d:
            exe=Path(d)/"oracle"
            subprocess.run([cc,"-std=gnu11","-O2","-pthread","-I",str(V/"utils"),"-I",str(V/"jvm"),str(Path(__file__).with_name("dense_cp_payload_oracle.c")),"-o",str(exe)],check=True,timeout=45)
            q=subprocess.run([str(exe)],capture_output=True,text=True,check=True,timeout=30)
            self.assertIn("12000 refusals",q.stdout)
if __name__=="__main__":unittest.main()
