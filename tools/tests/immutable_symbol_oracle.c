#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jvm.h"
#include "bytebuf.h"
#include "jarbox_cp_arena.h"
#include "jarbox_compact_cp_utf8.h"
#include "jarbox_cp_text.h"
#define jvm_printf printf
int force_legacy,deny_detach,deny_grow;
PARSER_IMPL
static unsigned long long records,texts,shared,bytes,mutations;
static void lists(JClass*c){
 ArrayList **v[]={&c->constantPool.utf8CP,&c->constantPool.classRef,&c->constantPool.stringRef,&c->constantPool.fieldRef,&c->constantPool.methodRef,&c->constantPool.interfaceMethodRef};
 for(unsigned i=0;i<6;i++){*v[i]=arraylist_create(0);assert(*v[i]);}
}
static void release(JClass*c){
 _class_constant_pool_destroy(c);jvm_free(c->constant_item_ptr);
 ArrayList *v[]={c->constantPool.utf8CP,c->constantPool.classRef,c->constantPool.stringRef,c->constantPool.fieldRef,c->constantPool.methodRef,c->constantPool.interfaceMethodRef};
 for(unsigned i=0;i<6;i++)arraylist_destroy(v[i]);
}
static void parse(JClass*c,const u8*b,unsigned n,unsigned count,int legacy){
 lists(c);ByteBuf buf={.buf=(char*)b,.rp=0,.wp=n,._alloc_size=n};force_legacy=legacy;
 assert(!_parse_constant_pool(c,&buf,count));force_legacy=0;
 assert(c->constant_items_packed==(legacy?3:4));
}
static void compare(const u8*b,unsigned n,unsigned count){
 JClass a={0},x={0},y={0};
 parse(&a,b,n,count,1);parse(&x,b,n,count,0);parse(&y,b,n,count,0);
 for(unsigned i=1;i<count;i++){
  ConstantItem*u=a.constant_item_ptr[i],*v=x.constant_item_ptr[i],*w=y.constant_item_ptr[i];
  assert(!!u==!!v&&!!u==!!w);if(!u)continue;records++;assert(u->tag==v->tag&&v->tag==w->tag&&u->index==v->index);
  if(u->tag!=CONSTANT_UTF8){JarBoxCPShape sh=jarbox_cp_shape(u->tag);assert(!memcmp(u,v,sh.size)&&!memcmp(v,w,sh.size));continue;}
  ConstantUTF8 *p=(void*)u,*q=(void*)v,*r=(void*)w;
  Utf8String *s=p->utfstr,*t=q->utfstr,*z=r->utfstr;texts++;
  assert(s!=t&&t!=z&&utf8_equals(s,t)&&utf8_equals(t,z));
  assert(_utf8_hashCode(s)==_utf8_hashCode(t));
  assert(!strcmp(utf8_cstr(s),utf8_cstr(t))&&utf8_equals(t,z));
  if(!utf8_data_shared(t))continue;
  shared++;bytes+=(unsigned)t->length+1;
  assert(utf8_data_shared(z)&&t->data==z->data&&t->data==jb39_find_symbol(s->data,s->length));
  const u8 *original=z->data;int cap=utf8_capacity(t),len=t->length;
  deny_detach=1;assert(!utf8_make_writable(t));assert(!utf8_pushback(t,'x'));utf8_clear(t);utf8_upcase(t);utf8_replace_c(t,"a","b");
  deny_detach=0;assert(t->data==original&&t->length==len&&utf8_capacity(t)==cap&&utf8_equals(t,z));
  assert(utf8_pushback(t,'x')&&utf8_pushback(s,'x')&&utf8_equals(s,t)&&!utf8_data_shared(t));mutations++;
  assert(z->data==original&&z->length==len&&z->data[len]==0);
  utf8_remove(t,t->length-1);utf8_remove(s,s->length-1);assert(utf8_equals(t,s)&&utf8_equals(s,z));
  utf8_upcase(t);utf8_upcase(s);assert(utf8_equals(t,s));
 }
 release(&x);release(&a);release(&y);
}
static uint32_t state=0x39f31u;
static unsigned rnd(void){state^=state<<13;state^=state>>17;state^=state<<5;return state;}
static void operations(const u8 *p,unsigned len){
 for(unsigned k=0;k<12;k++){
  Utf8String a={.data=(u8*)p,.length=(int)len,._alloced=-65536-(int)(len+1)},b={0};
  Utf8String *ref=utf8_create();assert(ref);utf8_append_data(ref,(const char*)p,len);
  assert(utf8_equals(&a,ref));
  switch(k){
   case 0:utf8_clear(&a);utf8_clear(ref);break;
   case 1:utf8_append(&a,&a);utf8_append(ref,ref);break;
   case 2:utf8_pushfront(&a,'x');utf8_pushfront(ref,'x');break;
   case 3:utf8_upcase(&a);utf8_upcase(ref);break;
   case 4:utf8_lowercase(&a);utf8_lowercase(ref);break;
   case 5:utf8_remove_range(&a,0,len/2);utf8_remove_range(ref,0,len/2);break;
   case 6:utf8_replace_c(&a,"a","b");utf8_replace_c(ref,"a","b");break;
   case 7:utf8_replace_c(&a,"a","xyz");utf8_replace_c(ref,"a","xyz");break;
   case 8:utf8_substring(&a,0,len/2);utf8_substring(ref,0,len/2);break;
   case 9:if(len<=6)assert(utf8_aton(&a,16)==utf8_aton(ref,16));break;
   case 10:assert(utf8_expand(&a,len+1)&&utf8_expand(ref,len+1));a.data[len]=ref->data[len]='x';break;
   case 11:deny_grow=1;assert(!_utf8_space_require(&a,10));deny_grow=0;assert(utf8_data_shared(&a));break;
  }
  assert(utf8_equals(&a,ref));assert(!memcmp(p,jb39_find_symbol(p,len),len));
  if(!utf8_data_arena_owned(&a))jvm_free(a.data);utf8_destroy(ref);(void)b;
 }
}
int main(int argc,char**argv){
 assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f);u8 h[4];unsigned classes=0;
 while(fread(h,1,4,f)==4){
  unsigned n=((unsigned)h[0]<<24)|((unsigned)h[1]<<16)|((unsigned)h[2]<<8)|h[3];assert(n>=10&&n<=16*1024*1024);
  u8*b=malloc(n);assert(b&&fread(b,1,n,f)==n);
  unsigned count=((unsigned)b[8]<<8)|b[9];compare(b+10,n-10,count);free(b);classes++;
 }
 assert(feof(f));fclose(f);
 unsigned unique=0;size_t p=0;
 while(p<sizeof jb39_bytes){
  unsigned len=((unsigned)jb39_bytes[p]<<8)|jb39_bytes[p+1];const u8*s=jb39_bytes+p+2;
  assert(p+len+3<=sizeof jb39_bytes&&s[len]==0&&jb39_find_symbol(s,len)==s);unique++;p+=len+3;
 }
 /* Unknown byte values, empty/missing/NUL/large length: exact miss fallback. */
 u8 unknown[40];for(unsigned i=0;i<10000;i++){
  for(unsigned j=0;j<sizeof unknown;j++)unknown[j]=(u8)rnd();
  const u8*s=jb39_find_symbol(unknown,sizeof unknown);if(s)assert(!memcmp(s,unknown,sizeof unknown)&&s[sizeof unknown]==0);
 }
 assert(!jb39_find_symbol(unknown,65536));
 u8 synthetic[]={CONSTANT_UTF8,0,3,'x',0,'y',CONSTANT_UTF8,0,7,'~','u','n','i','q','~','!',CONSTANT_UTF8,0,4,'C','o','d','e'};
 compare(synthetic,sizeof synthetic,4);
 const char*cases[]={"Code","java/lang/Object","a","0","1",""};
 for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
  unsigned n=strlen(cases[i]);const u8*s=jb39_find_symbol((const u8*)cases[i],n);
  if(s)operations(s,n);
 }
 printf("C39_ORACLE classes=%u records=%llu texts=%llu shared=%llu bytes=%llu COW=%llu unique=%u random_miss_checks=10000 PASS\n",classes,records,texts,shared,bytes,mutations,unique);
}
