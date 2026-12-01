"""Compare exact field-offset assignment with the previous stable permutation."""
from pathlib import Path
import shutil, subprocess, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/"J2MEEmulator/minijvm/jvm/class.c"
PRE=r"""
#include <stdint.h>
#include <stdlib.h>
#include <assert.h>
typedef int32_t s32;
#define ACC_STATIC 8
typedef struct JClass JClass;
typedef struct {s32 datatype_idx,access_flags,offset;JClass *_this_class;} FieldInfo;
struct JClass {struct {FieldInfo *field;s32 field_used;} fieldPool;};
static s32 DATA_TYPE_BYTES[]={1,2,4,8};
static void actual(JClass *clazz,s32 *sl,s32 *il) {
    s32 i;
"""
POST=r"""
    *sl=static_len;*il=instance_len;
}
static void original(JClass *clazz,s32 *sl,s32 *il){
    FieldInfo *f=clazz->fieldPool.field;
    int n=clazz->fieldPool.field_used,st=0,in=0,count=0;
    int *order=calloc(n?n:1,sizeof(int));assert(order);
    for(int width=8;width;width/=2)
        for(int i=0;i<n;++i)if(DATA_TYPE_BYTES[f[i].datatype_idx]==width)order[count++]=i;
    assert(count==n);
    for(int i=0;i<n;++i){
        FieldInfo *fi=&f[order[i]];
        int w=DATA_TYPE_BYTES[fi->datatype_idx];
        if(fi->access_flags&ACC_STATIC){fi->offset=st;st+=w;}
        else{fi->offset=in;in+=w;}
        fi->_this_class=clazz;
    }
    free(order);*sl=(st+7)/8*8;*il=(in+7)/8*8;
}
int main(void){
    uint32_t x=20261201;
    FieldInfo a[512],b[512];
    for(int t=0;t<10000;++t){
        int n=t%513;
        JClass p={{a,n}},q={{b,n}};
        for(int j=0;j<n;++j){
            x=x*1664525u+1013904223u;
            a[j]=(FieldInfo){(int)((x>>16)&3),(x&256)?ACC_STATIC:0,-1,NULL};b[j]=a[j];
        }
        s32 as,ai,bs,bi;
        actual(&p,&as,&ai);original(&q,&bs,&bi);
        assert(as==bs&&ai==bi);
        for(int j=0;j<n;++j){assert(a[j].offset==b[j].offset);assert(a[j]._this_class==&p&&b[j]._this_class==&q);}
    }
}
"""
class FieldLayoutTest(unittest.TestCase):
    def test_exact_layout(self):
        cc=shutil.which("cc")
        if not cc:self.skipTest("C compiler unavailable")
        s=SRC.read_text()
        a=s.index("    FieldInfo *f = clazz->fieldPool.field;",s.index("s32 class_prepar("))
        b=s.index("    //Static variable allocation",a)
        snippet=s[a:b]
        self.assertNotIn("jvm_calloc",snippet)
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"layout.c";p.write_text(PRE+snippet+POST)
            e=Path(d)/"layout"
            subprocess.run([cc,"-std=c11","-O2","-Wall","-Wextra","-Werror",str(p),"-o",str(e)],check=True,timeout=30)
            subprocess.run([str(e)],check=True,timeout=10)
if __name__=="__main__":unittest.main()
