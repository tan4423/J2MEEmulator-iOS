"""Pinned boot method wrapper for the Resource Fast Engine candidate.
Rewrites a single static method and adds a helper; base source remains pinned.
"""
from pathlib import Path
import struct, subprocess, sys, tempfile, zipfile, hashlib

PIN="696560c39da8c69c295967e200718cd3ba0ae1f7"
NAME="org/mini/vm/VmUtil.class"
HELPER="org/mini/vm/JarBoxResourceLab.class"
DESC="(Ljava/lang/String;[Ljava/lang/String;)Ljava/net/URL;"
ORIGINAL="jarboxOriginalGetFileUrl"
JAVA=r"""
package org.mini.vm;
import java.net.URL;
public final class JarBoxResourceLab {
    private static native boolean enabled0();
    private static native int index0(String path, String name);
    private static final boolean ENABLED = enabled0();
    private static native boolean classDataEnabled0();
    private static native byte[] classData0(String path,String name,int[] status);
    private static final boolean CLASS_DATA = classDataEnabled0();
    public static byte[] data(String name,String[] paths) throws ClassNotFoundException {
        if(!CLASS_DATA || name==null || paths==null || !name.endsWith(".class"))
            return VmUtil.jarboxOriginalGetFileData(name,paths);
        int[] status=new int[1];
        for(String p:paths) {
            if(p==null||p.length()==0)continue;
            status[0]=-2;
            byte[] bytes=classData0(p,name,status);
            if(status[0]==0&&bytes!=null)return bytes;
            if(status[0]==1&&bytes==null)continue;
            return VmUtil.jarboxOriginalGetFileData(name,paths);
        }
        return VmUtil.jarboxOriginalGetFileData(name,paths);
    }
    public static URL resolve(String source, String[] paths) {
        if (!ENABLED || source == null || paths == null || source.startsWith("//"))
            return VmUtil.jarboxOriginalGetFileUrl(source, paths);
        String name = source;
        if (name.startsWith("/")) name = name.substring(1);
        for (String p : paths) {
            if (p == null || p.length() == 0) continue;
            int index = index0(p, name);
            if (index == -2) return VmUtil.jarboxOriginalGetFileUrl(source, paths);
            if (index >= 0) {
                try { return new URL("jar:file:///" + p + "!/" + name); }
                catch (Exception e) { return VmUtil.jarboxOriginalGetFileUrl(source, paths); }
            }
        }
        return null;
    }
}
"""
STUB=r"""
package org.mini.vm;
import java.net.URL;
public class VmUtil {
    public static URL jarboxOriginalGetFileUrl(String n, String[] p) { return null; }
    public static byte[] jarboxOriginalGetFileData(String n,String[] p) throws ClassNotFoundException {return null;}
}
"""
def u2(b,i):return struct.unpack_from(">H",b,i)[0]
def u4(b,i):return struct.unpack_from(">I",b,i)[0]
def p2(x):return struct.pack(">H",x)
def p4(x):return struct.pack(">I",x)
def patch_class(b):
    assert hashlib.sha256(b).hexdigest()=="aafe6d110b6e94738d107b007d43ad5c1c16ac3a43455ec95b230743a359a1e9", "unexpected VmUtil.class; refuse patch"
    assert b[:4]==b"\xca\xfe\xba\xbe"
    count=u2(b,8);i=10;k=1;utf={}
    while k<count:
        tag=b[i];i+=1
        if tag==1:
            n=u2(b,i);i+=2;utf[k]=b[i:i+n];i+=n
        elif tag in (3,4,9,10,11,12,17,18):i+=4
        elif tag in (5,6):i+=8;k+=1
        elif tag in (7,8,16,19,20):i+=2
        elif tag==15:i+=3
        else:raise ValueError("unknown CP tag "+str(tag))
        k+=1
    cp_end=i;extra=bytearray();ncp=count
    def cp(raw):
        nonlocal ncp
        idx=ncp;ncp+=1;extra.extend(raw);return idx
    def string(s):
        q=s.encode("ascii");return cp(b"\x01"+p2(len(q))+q)
    assert ORIGINAL.encode() not in utf.values()
    oldname=string(ORIGINAL)
    olddata=string("jarboxOriginalGetFileData")
    datadesc="(Ljava/lang/String;[Ljava/lang/String;)[B"
    helper=cp(b"\x07"+p2(string("org/mini/vm/JarBoxResourceLab")))
    nat=cp(b"\x0c"+p2(string("resolve"))+p2(string(DESC)))
    ref=cp(b"\x0a"+p2(helper)+p2(nat))
    datanat=cp(b"\x0c"+p2(string("data"))+p2(string(datadesc)))
    dataref=cp(b"\x0a"+p2(helper)+p2(datanat))
    codeid=next(k for k,v in utf.items() if v==b"Code")
    i+=6;ni=u2(b,i);i+=2+2*ni
    def member_end(pos):
        ac=u2(b,pos+6);q=pos+8
        for _ in range(ac):q+=6+u4(b,q+2)
        return q
    nf=u2(b,i);i+=2
    for _ in range(nf):i=member_end(i)
    mc=i;nm=u2(b,i);i+=2;members=[];found=0
    for _ in range(nm):
        end=member_end(i);m=b[i:end];flags,ni,di=struct.unpack_from(">HHH",m)
        if utf.get(ni)==b"getFileUrl" and utf.get(di)==DESC.encode():
            assert flags&0x0009==0x0009 and not flags&0x0500
            found+=1;members.append(m[:2]+p2(oldname)+m[4:])
            body=b"\x2a\x2b\xb8"+p2(ref)+b"\xb0"
            attr=p2(2)+p2(2)+p4(len(body))+body+p2(0)+p2(0)
            wrapper=p2(flags)+p2(ni)+p2(di)+p2(1)+p2(codeid)+p4(len(attr))+attr
            members.append(wrapper)
        elif utf.get(ni)==b"getFileData" and utf.get(di)==datadesc.encode():
            assert flags&0x0009==0x0009 and not flags&0x0500
            found+=1;members.append(m[:2]+p2(olddata)+m[4:])
            body=b"\x2a\x2b\xb8"+p2(dataref)+b"\xb0"
            attr=p2(2)+p2(2)+p4(len(body))+body+p2(0)+p2(0)
            # Preserve declared exceptions and all non-Code method attributes.
            attrs=[];q=8
            for _ in range(u2(m,6)):
                endattr=q+6+u4(m,q+2)
                if u2(m,q)!=codeid:attrs.append(m[q:endattr])
                q=endattr
            wrapper=p2(flags)+p2(ni)+p2(di)+p2(1+len(attrs))+p2(codeid)+p4(len(attr))+attr+b"".join(attrs)
            members.append(wrapper)
        else:members.append(m)
        i=end
    assert found==2 and ncp<65535
    return b[:8]+p2(ncp)+b[10:cp_end]+bytes(extra)+b[cp_end:mc]+p2(nm+2)+b"".join(members)+b[i:]
def boot(path):
    with tempfile.TemporaryDirectory(prefix="jarbox-resource-java-") as td:
        root=Path(td);(root/"VmUtil.java").write_text(STUB);(root/"JarBoxResourceLab.java").write_text(JAVA)
        out=root/"classes";out.mkdir()
        subprocess.run(["javac","--release","8","-d",str(out),str(root/"VmUtil.java"),str(root/"JarBoxResourceLab.java")],check=True,timeout=30)
        new=path.with_suffix(".resource.tmp")
        with zipfile.ZipFile(path) as z,zipfile.ZipFile(new,"w") as q:
            assert z.namelist().count(NAME)==1 and HELPER not in z.namelist()
            raw=z.read(NAME)
            print("RESOURCE_BASE_VMUTIL_SHA256",hashlib.sha256(raw).hexdigest(),flush=True)
            for info in z.infolist():q.writestr(info,patch_class(raw) if info.filename==NAME else z.read(info))
            q.writestr(HELPER,(out/HELPER).read_bytes(),compress_type=zipfile.ZIP_DEFLATED)
        new.replace(path)
        with zipfile.ZipFile(path) as z:assert z.testzip() is None and z.namelist().count(HELPER)==1

if __name__=="__main__":
    if len(sys.argv)!=2:raise SystemExit("usage: patch_resource_boot.py boot.jar")
    boot(Path(sys.argv[1]))
