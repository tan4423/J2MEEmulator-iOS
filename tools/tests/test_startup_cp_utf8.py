"""Differential constant-pool UTF8 batch parse using actual VM utilities."""
from pathlib import Path
import shutil, subprocess, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]
UTIL=ROOT/"J2MEEmulator/minijvm/utils"
SRC=ROOT/"J2MEEmulator/minijvm/jvm/class_load.c"
PRE=r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "d_type.h"
static int deny, allocations;
static void *mock_malloc(u32 n){++allocations;return deny?NULL:malloc(n);}
#define jvm_malloc mock_malloc
#include "utf8_string.c"
#include "bytebuf.c"
"""
POST=r"""
static void legacy(ByteBuf *buf, Utf8String *dst, s32 size){
    for(s32 i=0;i<size;i++){
        u8 ch=(u8)bytebuf_read(buf);
        utf8_append_part_c(dst,&ch,0,1);
    }
}
static void trial(unsigned char *raw,int available,int wanted,int fault){
    ByteBuf a={.buf=(c8*)raw,._alloc_size=65540,.rp=2,.wp=(u32)available+2},b=a;
    Utf8String *x=utf8_create(),*y=utf8_create();
    assert(x&&y);
    deny=fault;
    legacy(&a,x,wanted);
    jarbox_parse_cp_utf8(&b,y,wanted);
    deny=0;
    assert(a.rp==b.rp&&x->length==y->length);
    assert(!memcmp(x->data,y->data,x->length));
    assert(_utf8_hashCode(x)==_utf8_hashCode(y));
    utf8_destroy(x);utf8_destroy(y);
}
int main(void){
    unsigned char raw[65540];
    uint32_t seed=20261201;
    for(int n=0;n<10000;n++){
        int len=n%513;
        for(int i=0;i<len;i++){
            seed=seed*1664525u+1013904223u;
            raw[i+2]=(unsigned char)(seed>>24);
            if(n%3==0 && !raw[i+2])raw[i+2]=1;
        }
        trial(raw,len,len,0);
        trial(raw,len,len+5,0);
        trial(raw,len,len,n%2);
    }
    memset(raw,0xC0,sizeof(raw));
    raw[3]=0x80;
    trial(raw,32767,32767,0);
    trial(raw,65535,65535,0);
    trial(raw,64,-1,0);
    puts("30003 differential cases PASS");
}
"""
class StartupCPUTF8Test(unittest.TestCase):
    def test_legacy_equivalence(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("no C compiler")
        source=SRC.read_text()
        a=source.index("static void jarbox_parse_cp_utf8(")
        b=source.index("/* parse UTF-8 String */",a)
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"test.c";p.write_text(PRE+source[a:b]+POST)
            exe=Path(d)/"test"
            subprocess.run([cc,"-std=gnu11","-O2","-I",str(UTIL),str(p),"-o",str(exe)],check=True,timeout=60)
            subprocess.run([str(exe)],check=True,timeout=20)
if __name__=="__main__":unittest.main()
