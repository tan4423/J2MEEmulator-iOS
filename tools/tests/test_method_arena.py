"""Private method arena layout and refusal oracle."""
from pathlib import Path
import shutil,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
V=ROOT/"J2MEEmulator/minijvm"
class CPArena(unittest.TestCase):
    def test_layout(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("compiler unavailable")
        with tempfile.TemporaryDirectory() as d:
            exe=Path(d)/"oracle"
            subprocess.run([cc,"-std=gnu11","-O2","-pthread","-I",str(V/"jvm"),"-I",str(V/"utils"),str(Path(__file__).with_name("method_arena_oracle.c")),str(V/"utils/utf8_string.c"),"-o",str(exe)],check=True,timeout=45)
            q=subprocess.run([str(exe)],capture_output=True,text=True,check=True,timeout=30)
            self.assertIn("8001 refusals PASS",q.stdout)
if __name__=="__main__":unittest.main()
