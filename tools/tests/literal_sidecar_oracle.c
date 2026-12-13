#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jvm.h"
#include "bytebuf.h"
#include "jarbox_compact_cp_utf8.h"
#include "jarbox_cp_arena.h"
#include "jarbox_cp_text.h"
#define jvm_printf printf
int force_legacy;
PARSER_IMPL
static Instance marker[2];
static unsigned long long texts,roots,records;
static void lists(JClass*c){
 ArrayList**v[]={&c->constantPool.utf8CP,&c->constantPool.classRef,&c->constantPool.stringRef,&c->constantPool.fieldRef,&c->constantPool.methodRef,&c->constantPool.interfaceMethodRef};
 for(unsigned i=0;i<6;i++){*v[i]=arraylist_create(0);assert(*v[i]);}
}
static void release(JClass*c){
 _class_constant_pool_destroy(c);jvm_free(c->constant_item_ptr);
 ArrayList*v[]={c->constantPool.utf8CP,c->constantPool.classRef,c->constantPool.stringRef,c->constantPool.fieldRef,c->constantPool.methodRef,c->constantPool.interfaceMethodRef};
 for(unsigned i=0;i<6;i++)arraylist_destroy(v[i]);
}
static void parse(JClass*c, const u8*b,unsigned n,unsigned count,int mode){
 lists(c);ByteBuf buf={.buf=(char*)b,.rp=0,.wp=n,._alloc_size=n};
 force_legacy=mode;assert(!_parse_constant_pool(c,&buf,count));force_legacy=0;
 assert(c->constant_items_packed==(4-mode));
}
static void compare(const u8*b,unsigned n,unsigned count){
 JClass a={0},c={0},d={0};
 parse(&a,b,n,count,1);parse(&c,b,n,count,0);parse(&d,b,n,count,0);
 assert(c.constant_item_count==a.constant_item_count&&c.cp_literal_count==d.cp_literal_count);
 assert(c.constantPool.utf8CP->length==0&&d.constantPool.utf8CP->length==0);
 assert(!c.cp_literal_count||c.cp_literal_roots!=d.cp_literal_roots);
 u32 r=0,nt=0;
 for(unsigned i=1;i<count;i++){
  ConstantItem*x=a.constant_item_ptr[i],*y=c.constant_item_ptr[i],*z=d.constant_item_ptr[i];
  assert(!!x==!!y&&!!x==!!z);if(!x)continue;
  assert(x->tag==y->tag&&x->tag==z->tag&&x->index==y->index);records++;
  if(x->tag==CONSTANT_UTF8){
   ConstantUTF8*u=(void*)x,*v=(void*)y,*w=(void*)z;nt++;
   assert(u->string_size==v->string_size&&utf8_equals(u->utfstr,v->utfstr)&&utf8_equals(v->utfstr,w->utfstr));
   assert(!class_literal_root(&a,u)&&!class_literal_root(&c,v)&&!class_literal_root(&d,w));
   int isroot=0;
   for(int k=0;k<a.constantPool.stringRef->length;k++){
    ConstantStringRef*q=arraylist_get_value_unsafe(a.constantPool.stringRef,k);
    if(q->stringIndex==i)isroot=1;
   }
   Instance**slot=class_literal_root_slot(&c,v),**other=class_literal_root_slot(&d,w);
   assert(!!slot==isroot&&!!other==isroot);
   if(isroot){
    assert(v->literal_slot==++r&&w->literal_slot==r&&slot==c.cp_literal_roots+r-1);
    *slot=&marker[0];*class_literal_root_slot(&a,u)=&marker[0];
    assert(class_literal_root(&c,v)==class_literal_root(&a,u)&&!*other);
    *other=&marker[1];assert(class_literal_root(&d,w)==&marker[1]&&*slot==&marker[0]);
   }else assert(!v->literal_slot);
  }else{
   JarBoxCPShape sh=jarbox_cp_shape(x->tag);assert(!memcmp(x,y,sh.size)&&!memcmp(y,z,sh.size));
  }
 }
 assert(r==c.cp_literal_count&&nt==(u32)a.constantPool.utf8CP->length);
 texts+=nt;roots+=r;
 release(&a);release(&c);
 for(unsigned i=0;i<d.cp_literal_count;i++)assert(d.cp_literal_roots[i]==&marker[1]);
 release(&d);
}
static unsigned read4(u8*p){return ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|((unsigned)p[2]<<8)|p[3];}
int main(int argc,char**argv){
 assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f);u8 h[4];unsigned classes=0;
 while(fread(h,1,4,f)==4){
  unsigned n=read4(h);assert(n>=10&&n<=16*1024*1024);
  u8*b=malloc(n);assert(b&&fread(b,1,n,f)==n&&read4(b)==0xcafebabe);
  unsigned count=((unsigned)b[8]<<8)|b[9];compare(b+10,n-10,count);free(b);classes++;
 }
 assert(feof(f));fclose(f);
 /* Duplicate forward/backward refs and unreferenced text, including raw NUL fallback. */
 u8 x[]={CONSTANT_STRING_REF,0,3, CONSTANT_UTF8,0,1,'a', CONSTANT_UTF8,0,3,'x',0,'y', CONSTANT_STRING_REF,0,3,CONSTANT_STRING_REF,0,2};
 compare(x,sizeof x,6);
 for(int mode=1;mode<=4;mode++){
  JClass legacy={0};parse(&legacy,x,sizeof x,6,mode);
  ConstantUTF8*u=legacy.constant_item_ptr[2],*v=legacy.constant_item_ptr[3];
  assert(u&&v&&class_literal_root_slot(&legacy,u)&&class_literal_root_slot(&legacy,v));
  assert(!legacy.cp_literal_roots&&!legacy.cp_literal_count);
  *class_literal_root_slot(&legacy,u)=&marker[0];*class_literal_root_slot(&legacy,v)=&marker[1];
  assert(class_literal_root(&legacy,u)==&marker[0]&&class_literal_root(&legacy,v)==&marker[1]);release(&legacy);
 }
 ByteBuf buf={.buf=(char*)x,.rp=0,.wp=sizeof x,._alloc_size=sizeof x};u32 count=0;uint64_t bitmap[1024];
 assert(jb38_literal_census(&buf,6,&count,bitmap)&&count==2);
 x[2]=1;assert(!jb38_literal_census(&buf,6,&count,bitmap));x[2]=3;
 x[2]=6;assert(!jb38_literal_census(&buf,6,&count,bitmap));x[2]=3;
 buf.wp--;assert(!jb38_literal_census(&buf,6,&count,bitmap));buf.wp++;
 printf("C38_ORACLE classes=%u records=%llu texts=%llu unique_roots=%llu duplicates/fallback/refusals PASS\n",classes,records,texts,roots);
}
