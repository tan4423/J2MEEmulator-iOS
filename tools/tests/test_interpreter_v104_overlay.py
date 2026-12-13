"""Guard the exact shipped payload, refuse wrong archives and altered baselines."""
from pathlib import Path
import io
import tempfile
import unittest
import zipfile
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from patch_interpreter_v104 import load_payload,apply,verify,verify_ipa

class InterpreterV104(unittest.TestCase):
    def test_payload_and_archive(self):
        m,data=load_payload()
        self.assertEqual(len(data),5)
        with tempfile.TemporaryDirectory() as td:
            root=Path(td)
            b=root/"boot.jar"
            a=root/"archive.zip"
            with zipfile.ZipFile(b,"w") as z:
                for n,v in data.items():z.writestr(n,v)
                z.writestr("unrelated.txt",b"unchanged")
            original=b.read_bytes()
            verify(original)
            with self.assertRaises(ValueError):apply(b)
            self.assertEqual(b.read_bytes(),original)
            with zipfile.ZipFile(a,"w") as z:z.writestr("Payload/Test.app/minijvm_rt.jar",original)
            verify_ipa(a,b)
            with zipfile.ZipFile(a,"w") as z:z.writestr("Payload/Test.app/minijvm_rt.jar",b"wrong")
            with self.assertRaises(ValueError):verify_ipa(a,b)
            with zipfile.ZipFile(b,"w") as z:z.writestr("unrelated.txt",b"unchanged")
            original=b.read_bytes()
            with self.assertRaises(ValueError):apply(b)
            self.assertEqual(b.read_bytes(),original)
if __name__=="__main__":unittest.main()
