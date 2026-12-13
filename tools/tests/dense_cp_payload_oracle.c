#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "utf8_string.h"
#include "jvm.h"
#include "bytebuf.h"
static int deny,live;
static void *mock_calloc(u32 n){if(deny)return NULL;void*p=calloc(1,n);if(p)live++;return p;}
static void mock_free(void*p){if(p)live--;free(p);}
#define jvm_calloc mock_calloc
#define jvm_free mock_free
#include "jarbox_cp_arena.h"
static uint32_t state=0x351ab77u;
static unsigned rnd(void){state^=state<<13;state^=state>>17;state^=state<<5;return state;}
int main(void){
 static u8 raw[131072];
 unsigned long long records=0,payloads=0,removed=0,refusals=0;
 for(unsigned k=0;k<4000;k++){
  unsigned pos=0,count=1,n=1+rnd()%64;
  unsigned tags[130]={0},lens[130]={0};
  for(unsigned i=0;i<n;i++){
   unsigned choice=(k==3999&&i==0)?0:rnd()%5,tag,sz;
   if(choice<=1){tag=CONSTANT_UTF8;sz=(k==3999&&i==0)?65535:rnd()%128;}
   else if(choice==2){tag=CONSTANT_INTEGER;sz=4;}
   else if(choice==3){tag=CONSTANT_CLASS;sz=2;}
   else{tag=CONSTANT_LONG;sz=8;}
   tags[count]=tag;lens[count]=sz;count+=tag==CONSTANT_LONG?2:1;
   raw[pos++]=tag;
   if(tag==CONSTANT_UTF8){raw[pos++]=sz>>8;raw[pos++]=sz;}
   assert(pos+sz<=sizeof raw);
   for(unsigned j=0;j<sz;j++)raw[pos++]=(u8)rnd();
  }
  ByteBuf b={.buf=(char*)raw,.rp=0,.wp=pos,._alloc_size=sizeof raw};
  size_t a=jarbox_cp_layout_mode(&b,count,NULL,JARBOX_CP_ARENA_LIMIT,1);
  size_t old=jarbox_cp_layout_mode(&b,count,NULL,JARBOX_CP_ARENA_LIMIT,2);
  size_t bytes=jarbox_cp_layout_mode(&b,count,NULL,JARBOX_CP_ARENA_LIMIT,3);
  assert(a&&bytes>=a&&old>=bytes);removed+=old-bytes;
  assert(jarbox_cp_layout_mode(&b,count,NULL,bytes,3)==bytes);
  assert(!jarbox_cp_layout_mode(&b,count,NULL,bytes-1,3));refusals++;
  b.wp--;assert(!jarbox_cp_layout_mode(&b,count,NULL,JARBOX_CP_ARENA_LIMIT,3));b.wp++;refusals++;
  deny=1;assert(!jarbox_cp_arena_create_mode(&b,count,3)&&!live);deny=0;refusals++;
  void **idx=jarbox_cp_arena_create_mode(&b,count,3);
  assert(idx&&idx[0]==NULL&&live==1&&b.rp==0);
  uintptr_t front=(uintptr_t)idx+count*sizeof(void*),tail=(uintptr_t)idx+bytes;
  for(unsigned i=1;i<count;i++){
   if(!tags[i]){assert(!idx[i]);continue;}
   JarBoxCPShape s=jarbox_cp_shape(tags[i]);
   if(tags[i]==CONSTANT_UTF8){s.size=sizeof(JarBoxCPText);s.align=_Alignof(JarBoxCPText);}
   uintptr_t r=(uintptr_t)idx[i];
   assert(r>=front&&r%s.align==0&&r+s.size<=(uintptr_t)idx+a);front=r+s.size;records++;
   if(tags[i]==CONSTANT_UTF8){
    JarBoxCPText*t=idx[i];tail-=lens[i]+1;
    assert((uintptr_t)t->text.data==tail&&utf8_capacity(&t->text)==(int)lens[i]+1);
    assert(utf8_data_arena_owned(&t->text)&&tail>=(uintptr_t)idx+a);
    memset(t->text.data,0xa5,lens[i]+1);payloads++;
   }
  }
  assert(front==(uintptr_t)idx+a&&tail==front);
  /* Payload stores must not corrupt header ownership or pointer table. */
  for(unsigned i=1;i<count;i++)if(tags[i]==CONSTANT_UTF8){
   JarBoxCPText*t=idx[i];assert(utf8_capacity(&t->text)==(int)lens[i]+1);
   for(unsigned j=0;j<=lens[i];j++)assert(t->text.data[j]==0xa5);
  }
  mock_free(idx);assert(!live);
 }
 printf("C35 4000 dense layouts, %llu records, %llu payloads, %llu refusals, %llu padding bytes removed PASS\n",records,payloads,refusals,removed);
}
