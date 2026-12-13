#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jvm.h"
static int deny,live;
static void *mock_calloc(u32 n){if(deny)return NULL;void *p=calloc(1,n);if(p)live++;return p;}
static void mock_free(void *p){if(p)live--;free(p);}
#define jvm_calloc mock_calloc
#define jvm_free mock_free
#include "jarbox_method_arena.h"
static u8 raw[200000];
static size_t pos;
static void w2(unsigned n){raw[pos++]=n>>8;raw[pos++]=n;}
static void w4(unsigned n){raw[pos++]=n>>24;raw[pos++]=n>>16;raw[pos++]=n>>8;raw[pos++]=n;}
static void attr(unsigned name,unsigned rows,unsigned stride){
 w2(name);w4(2+rows*stride);w2(rows);
 for(unsigned j=0;j<rows*stride;j++)raw[pos++]=(u8)j;
}
static void range(CodeAttribute *c,void*p,size_t n,size_t cap){
 uintptr_t base=(uintptr_t)c,ptr=(uintptr_t)p;
 assert(ptr>=base+sizeof(*c)&&ptr%_Alignof(max_align_t)==0&&ptr-base<cap&&n<=cap-(ptr-base));
}
int main(void){
 Utf8String names[3]={{.data=(u8*)"LineNumberTable",.length=15},{.data=(u8*)"LocalVariableTable",.length=18},{.data=(u8*)"StackMapTable",.length=13}};
 ConstantUTF8 cp[3]={0};void* index[4]={0};JClass c={0};
 for(int i=0;i<3;i++){cp[i].item.tag=CONSTANT_UTF8;cp[i].utfstr=&names[i];index[i+1]=&cp[i];}
 c.constant_item_count=4;c.constant_item_ptr=index;
 unsigned refusals=0;
 for(unsigned k=0;k<2000;k++){
  unsigned n=k==1999?65535:k%1024+1,ex=k%9,ln=k%13,lv=k%11;
  unsigned hasline=k&1,haslocal=(k>>1)&1;
  pos=0;w2(8);w2(4);w4(n);memset(raw+pos,0x37,n);pos+=n;
  w2(ex);memset(raw+pos,0x22,8*ex);pos+=8*ex;
  w2(1+hasline+haslocal);if(hasline)attr(1,ln,4);if(haslocal)attr(2,lv,10);
  w2(3);w4(3);raw[pos++]=1;raw[pos++]=2;raw[pos++]=3;
  AttributeInfo a={.attribute_name_index=1,.attribute_length=pos,.info=raw};JB27Layout l;
  assert(jb27_layout(&a,&c,&l)&&l.eliminated==3+hasline+haslocal);
  unsigned saved=0;CodeAttribute*b=jb27_create(&a,&c,&saved);assert(b&&b->arena_packed&&live==1&&saved==l.eliminated);
  range(b,b->code,n,l.total);range(b,b->bytecode_for_jit,n,l.total);range(b,b->exception_table,ex*sizeof(ExceptionTable),l.total);
  assert((uintptr_t)b->code+n<=(uintptr_t)b->bytecode_for_jit&&(uintptr_t)b->bytecode_for_jit+n<=(uintptr_t)b->exception_table);
  if(hasline)range(b,b->line_number_table,ln*sizeof(LineNumberTable),l.total);else assert(!b->line_number_table);
  if(haslocal)range(b,b->local_var_table,lv*sizeof(LocalVarTable),l.total);else assert(!b->local_var_table);
  for(unsigned i=0;i<n;i++)assert(!b->code[i]&&!b->bytecode_for_jit[i]);
  memset(b->code,0xaa,n);memset(b->bytecode_for_jit,0xbb,n);assert(b->code[n-1]==0xaa);
  mock_free(b);assert(!live);
  deny=1;assert(!jb27_create(&a,&c,NULL)&&!live);deny=0;refusals++;
  a.attribute_length--;assert(!jb27_create(&a,&c,NULL));a.attribute_length++;refusals++;
  u8 old=raw[4];raw[4]=0xff;assert(!jb27_create(&a,&c,NULL));raw[4]=old;refusals++;
  a.attribute_length=11;assert(!jb27_create(&a,&c,NULL));refusals++;
 }
 pos=0;w2(1);w2(1);w4(1);raw[pos++]=0xb1;w2(0);w2(2);attr(1,0,4);attr(1,0,4);
 AttributeInfo a={.attribute_length=pos,.info=raw};
 assert(!jb27_create(&a,&c,NULL));refusals++;
 printf("C27 2000 layout/ownership/alignment cases and %u refusals PASS\n",refusals);
}
