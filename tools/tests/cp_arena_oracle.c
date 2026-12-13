#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jvm.h"
#include "bytebuf.h"
static int deny,live;
static void *mock_calloc(u32 n){if(deny)return NULL;void *p=calloc(1,n);if(p)live++;return p;}
static void mock_free(void *p){if(p)live--;free(p);}
#define jvm_calloc mock_calloc
#define jvm_free mock_free
#include "jarbox_cp_arena.h"
static uint32_t rng=0x724a2511;
static unsigned next(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static unsigned tags[]={CONSTANT_UTF8,CONSTANT_INTEGER,CONSTANT_FLOAT,CONSTANT_LONG,CONSTANT_DOUBLE,CONSTANT_CLASS,CONSTANT_STRING_REF,CONSTANT_FIELD_REF,CONSTANT_METHOD_REF,CONSTANT_INTERFACE_METHOD_REF,CONSTANT_NAME_AND_TYPE,CONSTANT_METHOD_TYPE,CONSTANT_METHOD_HANDLE,CONSTANT_INVOKE_DYNAMIC};
static unsigned char raw[300000];
static size_t sizes[1024],aligns[1024];
static unsigned widths[1024];
int main(void){
 unsigned refusals=0;
 for(int k=0;k<2000;k++){
  unsigned n=1,len=3,entries=1+next()%200;
  memset(sizes,0,sizeof sizes);memset(aligns,0,sizeof aligns);memset(widths,0,sizeof widths);
  for(unsigned t=0;t<entries;t++){
   unsigned tag=tags[(k+t)%14];JarBoxCPShape sh=jarbox_cp_shape(tag);
   assert(sh.size&&sh.align);
   raw[len++]=(unsigned char)tag;unsigned pay=sh.payload;
   if(tag==CONSTANT_UTF8){pay=next()%256;raw[len++]=pay>>8;raw[len++]=pay;}
   for(unsigned j=0;j<pay;j++)raw[len++]=(unsigned char)next();
   sizes[n]=sh.size;aligns[n]=sh.align;widths[n]=sh.wide;n+=1+sh.wide;
  }
  ByteBuf b={.buf=(char*)raw,.rp=3,.wp=len,._alloc_size=sizeof raw};
  size_t expected=jarbox_cp_layout(&b,n,NULL,JARBOX_CP_ARENA_LIMIT);
  assert(expected&&b.rp==3);
  void **index=jarbox_cp_arena_create(&b,n);assert(index&&live==1&&!index[0]);
  uintptr_t cursor=(uintptr_t)(index+n);
  for(unsigned i=1;i<n;i++){
   if(!sizes[i]){assert(!index[i]);continue;}
   uintptr_t p=(uintptr_t)index[i];assert(p>=cursor&&p%aligns[i]==0&&p+sizes[i]<=(uintptr_t)index+expected);
   for(size_t j=0;j<sizes[i];j++)assert(!((unsigned char*)p)[j]);
   memset((void*)p,(int)(i%251+1),sizes[i]);cursor=p+sizes[i];
  }
  for(unsigned i=1;i<n;i++)if(sizes[i])for(size_t j=0;j<sizes[i];j++)assert(((unsigned char*)index[i])[j]==i%251+1);
  mock_free(index);assert(live==0);
  deny=1;assert(!jarbox_cp_arena_create(&b,n)&&b.rp==3&&live==0);deny=0;refusals++;
  b.wp=len-1;assert(!jarbox_cp_arena_create(&b,n)&&b.rp==3);refusals++;
  b.wp=len;assert(!jarbox_cp_layout(&b,n,NULL,expected-1));refusals++;
  unsigned char old=raw[3];raw[3]=0;assert(!jarbox_cp_arena_create(&b,n)&&b.rp==3);raw[3]=old;refusals++;
 }
 ByteBuf b={.buf=(char*)raw,.rp=0,.wp=0,._alloc_size=sizeof raw};
 void **empty=jarbox_cp_arena_create(&b,1);assert(empty&&!empty[0]);mock_free(empty);
 assert(!jarbox_cp_arena_create(&b,0)&&!jarbox_cp_arena_create(&b,65536));
 raw[0]=CONSTANT_LONG;memset(raw+1,0,8);b.wp=9;
 assert(!jarbox_cp_arena_create(&b,2));void **wide=jarbox_cp_arena_create(&b,3);assert(wide&&wide[1]&&!wide[2]);mock_free(wide);
 assert(live==0);
 printf("C25 2000 mixed-tag layouts and %u refusal cases, wide/empty/alignment/zero/ownership PASS\n",refusals);
}
