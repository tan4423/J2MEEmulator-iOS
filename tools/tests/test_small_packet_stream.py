"""Exercise actual GCF low-latency stream on host Java with local TCP only."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest
ROOT=pathlib.Path(__file__).resolve().parents[2]
IO=ROOT/"j2me_api/src/javax/microedition/io"
MAIN=r"""
package javax.microedition.io;
import java.io.*;
import java.net.*;
import java.util.concurrent.*;
public class SmallPacketTest {
    static void check(boolean ok) {if(!ok)throw new AssertionError();}
    static class Script extends InputStream {
        int pos,calls,chunk=64;
        boolean timeout;
        byte[] bytes=new byte[2048];
        Script(){for(int i=0;i<bytes.length;i++)bytes[i]=(byte)i;}
        public int read(){throw new AssertionError("unexpected scalar source call");}
        public int read(byte[] b,int off,int len)throws IOException {
            calls++;
            if(timeout){timeout=false;throw new SocketTimeoutException();}
            if(pos==bytes.length)return -1;
            int n=Math.min(Math.min(chunk,len),bytes.length-pos);
            System.arraycopy(bytes,pos,b,off,n);pos+=n;return n;
        }
        public int available(){return bytes.length-pos;}
    }
    public static void main(String[] args)throws Exception {
        ServerSocket listener=new ServerSocket(0,8,InetAddress.getByName("127.0.0.1"));
        MicroCompatibleSocketConnection c=new MicroCompatibleSocketConnection("127.0.0.1",listener.getLocalPort());
        Socket peer=listener.accept();
        try {
            Script source=new Script();
            InputStream in=new MicroCompatibleSocketConnection.SmallPacketInput(c,source);
            check(in.available()==2048);
            DataInputStream data=new DataInputStream(in);
            for(int i=0;i<8;i++){
                int start=4*i;
                int expected=start<<24|(start+1)<<16|(start+2)<<8|(start+3);
                check(data.readInt()==expected);
            }
            check(source.calls==1 && in.available()==2016);
            byte[] b=new byte[600];
            check(in.read(b,3,9)==9);
            for(int i=0;i<9;i++)check((b[3+i]&255)==32+i);
            check(in.read(b,0,600)==23 && source.calls==1);
            source.chunk=600;
            check(in.read(b,0,600)==600 && source.calls==2);
            for(int i=0;i<600;i++)check((b[i]&255)==((64+i)&255));
            source.timeout=true;
            try{in.read();throw new AssertionError();}catch(SocketTimeoutException expected){}
            check(in.read()==(664&255));
            while(in.read()!=-1){}
            check(in.available()==0);
            check(in.read(b,0,0)==0);
            try{in.read(b,-1,1);throw new AssertionError();}catch(IndexOutOfBoundsException expected){}
            // Fragmented real TCP: must return one byte without waiting
            // for the remaining 511. Two wrappers share one cursor.
            InputStream live=c.openInputStream();
            check(live==c.openInputStream());
            ExecutorService ex=Executors.newSingleThreadExecutor();
            try {
                Future<Integer> first=ex.submit(()->live.read());
                peer.getOutputStream().write(0);peer.getOutputStream().flush();
                check(first.get(2,TimeUnit.SECONDS)==0);
                peer.getOutputStream().write(new byte[]{1,2,3,4,5,6,7,8});
                peer.getOutputStream().flush();
                DataInputStream x=c.openDataInputStream(),y=c.openDataInputStream();
                check(x.readInt()==0x01020304);
                check(y.readInt()==0x05060708);
                Future<Integer> blocked=ex.submit(()->{try{return live.read();}catch(IOException e){return -2;}});
                live.close();
                int result=blocked.get(2,TimeUnit.SECONDS);
                check(result<0);
                try{in.read();throw new AssertionError();}catch(IOException expected){}
            } finally {ex.shutdownNow();}
        } finally {c.close();peer.close();listener.close();}
    }
}
"""
class SmallPacketStreamTest(unittest.TestCase):
    def test_actual_stream_fragmentation_cursor_and_calls(self):
        javac=shutil.which("javac");java=shutil.which("java")
        if not javac or not java:self.skipTest("host JDK unavailable")
        with tempfile.TemporaryDirectory() as td:
            p=pathlib.Path(td)
            stub=p/"NativeBridge.java"
            stub.write_text("package javax.microedition.lcdui; public final class NativeBridge { public static void netTraceStage(int n){} }")
            main=p/"SmallPacketTest.java";main.write_text(MAIN)
            sources=[IO/(n+".java") for n in ("Connection","InputConnection","OutputConnection","StreamConnection","SocketConnection","MicroCompatibleSocketConnection")]
            subprocess.run([javac,"--release","8","-d",td,str(stub),str(main),*map(str,sources)],check=True,timeout=30)
            subprocess.run([java,"-cp",td,"javax.microedition.io.SmallPacketTest"],check=True,timeout=15)
    def test_packaged_path(self):
        ci=(ROOT/"codemagic.yaml").read_text()
        self.assertIn("j2me_api/src/javax/microedition/io/MicroCompatibleSocketConnection.java",ci)
        self.assertIn('jar uf "$jars/j2me_api.jar" -C "$classes" .',ci)
if __name__=="__main__":unittest.main()
