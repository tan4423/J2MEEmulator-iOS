"""Use production native ZIP cache plus the lab-only disk pack in fresh processes."""
from pathlib import Path
import os, shutil, subprocess, tempfile, unittest, zipfile
from test_zip_case_sensitive import UTILS, PREAMBLE

C=r"""
#define CHECK(x) do {if(!(x)){fprintf(stderr,"pack check line %d\n",__LINE__);return 1;}}while(0)
int main(int argc,char **argv){
    CHECK(argc==4);
    const char *jar=argv[1],*pack=argv[2],*mode=argv[3];
    ByteBuf b={1,0,0,malloc(1)};int hit=0;CHECK(b.buf);
    if(!strcmp(mode,"write")){
        CHECK(zip_classpath_loadfile_profiled(jar,"a.class",&b,&hit)==0&&hit==0);
        CHECK(zip_classpath_loadfile_profiled(jar,"A.class",&b,&hit)==0&&hit==0);
        CHECK(zip_classpath_cache_pack_save(jar,pack)==2);
        CHECK(zip_classpath_cache_pack_save(jar,jar)==-1);
    }else if(!strcmp(mode,"read")){
        CHECK(zip_classpath_cache_pack_load(jar,pack)==2);
        CHECK(jarbox_classpath_data_count==2);
        CHECK(zip_classpath_loadfile_profiled(jar,"a.class",&b,&hit)==0&&hit==1&&b.wp==3&&!memcmp(b.buf,"low",3));
        b.buf[0]='!';
        CHECK(zip_classpath_loadfile_profiled(jar,"a.class",&b,&hit)==0&&hit==1&&!memcmp(b.buf,"low",3));
        CHECK(zip_classpath_loadfile_profiled(jar,"A.class",&b,&hit)==0&&hit==1&&b.wp==5&&!memcmp(b.buf,"UPPER",5));
        // This entry is absent from the pack. Exercise miniz's transferred
        // file callback owner and original extraction path after import.
        CHECK(zip_classpath_loadfile_profiled(jar,"not-cached",&b,&hit)==0&&hit==0&&b.wp==4&&!memcmp(b.buf,"next",4));
        CHECK(zip_classpath_loadfile_profiled(jar,"not-cached",&b,&hit)==0&&hit==1);
        CHECK(zip_classpath_loadfile_profiled(jar,"A.CLASS",&b,&hit)==-1);
        zip_classpath_cache_invalidate(jar);
        CHECK(!jarbox_classpath_data_count);
        CHECK(zip_classpath_loadfile_profiled(jar,"a.class",&b,&hit)==0&&hit==0);
    }else{
        CHECK(zip_classpath_cache_pack_load(jar,pack)==-1);
        CHECK(!jarbox_classpath_data_count);
        CHECK(zip_classpath_loadfile_profiled(jar,"a.class",&b,&hit)==0&&hit==0&&b.wp==3&&!memcmp(b.buf,"low",3));
    }
    zip_classpath_cache_trim();CHECK(!jarbox_classpath_data_count&&!jarbox_classpath_data_bytes);free(b.buf);return 0;
}
"""

class StartupPackLabTest(unittest.TestCase):
    def test_fresh_process_and_fault_fallback(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("compiler unavailable")
        src=(UTILS/"miniz_wrapper.c").read_text()
        source=src[src.index("static int jarbox_zip_find_entry("):src.index("s32 zip_savefile_mem(")]
        with tempfile.TemporaryDirectory() as td:
            p=Path(td);jar=p/"original.jar";pack=p/"pack";c=p/"test.c";exe=p/"test"
            with zipfile.ZipFile(jar,"w",zipfile.ZIP_DEFLATED) as z:
                z.writestr("a.class",b"low");z.writestr("A.class",b"UPPER");z.writestr("not-cached",b"next")
            c.write_text("#define JARBOX_DESKTOP_LAB 1\n"+PREAMBLE+source+C)
            subprocess.run([cc,"-std=gnu11","-O2","-pthread","-I",str(UTILS),str(c),str(UTILS/"miniz.c"),"-o",str(exe)],check=True,timeout=60)
            def run(path,mode,archive=jar):
                subprocess.run([str(exe),str(archive),str(path),mode],check=True,timeout=10)
            run(pack,"write");run(pack,"read")
            data=pack.read_bytes()
            for name,blob in (("corrupt",data[:-1]+bytes([data[-1]^1])),
                              ("truncated",data[:-1]),("trailing",data+b"x"),
                              ("schema",b"!" + data[1:]),
                              ("identity",data[:8]+bytes([data[8]^1])+data[9:]),
                              ("count",data[:64]+b"\xff"*4+data[68:])):
                f=p/name;f.write_bytes(blob);run(f,"bad")
            run(p/"missing","bad")
            link=p/"symlink";link.symlink_to(pack);run(link,"bad")
            copy=p/"different.jar";shutil.copyfile(jar,copy);run(pack,"bad",copy)
            # Atomic replacement invalidates identity even with same bytes.
            replacement=p/"replacement.jar";shutil.copyfile(jar,replacement);os.replace(replacement,jar)
            run(pack,"bad")
