"""Test the product CP UTF8 allocation using existing allocator and mutation paths."""
from pathlib import Path
import os, shutil, subprocess, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]
VM=ROOT/"J2MEEmulator/minijvm"
class CompactCPUTF8(unittest.TestCase):
    def test_native(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("C compiler unavailable")
        with tempfile.TemporaryDirectory() as td:
            exe=Path(td)/"oracle"
            subprocess.run([cc,"-std=gnu11","-O2","-I",str(VM/"jvm"),"-I",str(VM/"utils"),str(Path(__file__).with_name("compact_cp_utf8_oracle.c")),"-o",str(exe)],check=True,timeout=60)
            subprocess.run([str(exe)],check=True,timeout=30)
if __name__=="__main__":unittest.main()
