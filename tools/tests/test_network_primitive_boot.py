"""Exercise the actual primitive encoder source against ordinary Java streams.
The packaged boot class ABI is verified independently by the shared build.
"""
from pathlib import Path
import shutil,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/"J2MEEmulator/RuntimePatches/java/io/DataOutputStream.java"
JAVA=r"""
package fixture;
import java.io.*;
public class Test {
    static class Sink extends OutputStream {
        final ByteArrayOutputStream bytes=new ByteArrayOutputStream();
        int bulk,scalar;
        boolean fail;
        public void write(int x){scalar++;bytes.write(x);}
        public void write(byte[] b,int o,int n)throws IOException{
            bulk++;
            if(fail){fail=false;throw new IOException("expected");}
            bytes.write(b,o,n);
        }
    }
    static class Derived extends DataOutputStream {
        int writes;
        Derived(OutputStream s){super(s);}
        public void write(int b)throws IOException{writes++;super.write(b);}
    }
    public static void main(String[] args)throws Exception{
        Sink s=new Sink();DataOutputStream d=new DataOutputStream(s);
        d.writeShort(0xabcd);d.writeChar(0x8001);d.writeInt(0x89abcdef);
        d.writeLong(0x0123456789abcdefL);d.writeFloat(1.25f);d.writeDouble(-2.5);
        if(s.bulk!=6||s.scalar!=0)throw new AssertionError("not immediate single writes");
        ByteArrayOutputStream ref=new ByteArrayOutputStream();
        java.io.DataOutputStream j=new java.io.DataOutputStream(ref);
        j.writeShort(0xabcd);j.writeChar(0x8001);j.writeInt(0x89abcdef);
        j.writeLong(0x0123456789abcdefL);j.writeFloat(1.25f);j.writeDouble(-2.5);
        if(!java.util.Arrays.equals(ref.toByteArray(),s.bytes.toByteArray()))throw new AssertionError("wire");
        s.fail=true;try{d.writeInt(1);throw new AssertionError("error swallowed");}catch(IOException expected){}
        d.writeInt(2);
        Sink fallback=new Sink();Derived sub=new Derived(fallback);sub.writeInt(7);
        if(sub.writes!=4||fallback.scalar!=4||fallback.bulk!=0)throw new AssertionError("virtual write changed");
        System.out.println("PASS");
    }
}
"""
class PrimitiveBoot(unittest.TestCase):
    def test_immediate_primitives(self):
        if not shutil.which("javac") or not shutil.which("java"):self.skipTest("JDK unavailable")
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)
            (p/"DataOutputStream.java").write_text(SRC.read_text().replace("package java.io;","package fixture;\nimport java.io.*;"))
            (p/"Test.java").write_text(JAVA)
            subprocess.run(["javac","--release","8","-d",d,str(p/"DataOutputStream.java"),str(p/"Test.java")],check=True,timeout=30)
            subprocess.run(["java","-cp",d,"fixture.Test"],check=True,timeout=15)
    def test_packaged_boot_path(self):
        y=(ROOT/"codemagic.yaml").read_text()
        self.assertIn("actual_boot_protocol=patched primitive_write=immediate_bulk",y)
        self.assertIn("org/mini/net/socket/PrivateInputStream.class",y)
        p=(ROOT/"J2MEEmulator/RuntimePatches/org/mini/net/socket/Protocol.java").read_text()
        self.assertIn("SocketNative.setOption0(handle, 7, value == 0 ? 1 : 0, 0)",p)
        self.assertIn("if (len >= CACHE_SIZE) return readOnce",p)
if __name__=="__main__":unittest.main()
