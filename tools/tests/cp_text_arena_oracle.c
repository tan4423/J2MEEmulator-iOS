#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "jvm.h"
#include "bytebuf.h"
static int deny,live;
static void *mock_calloc(u32 n){if(deny)return NULL;void *p=calloc(1,n);if(p)live++;return p;}
static void *mock_malloc(u32 n){if(deny)return NULL;void *p=malloc(n);if(p)live++;return p;}
static void mock_free(void *p){if(p)live--;free(p);}
#define jvm_calloc mock_calloc
#define jvm_malloc mock_malloc
#define jvm_free mock_free
#include "utf8_string.c"
#include "bytebuf.c"
#include "jarbox_compact_cp_utf8.h"
#include "jarbox_cp_arena.h"
#include "jarbox_cp_text.h"
int main(void){
 unsigned char raw[65540];
 unsigned count=0;
 for(unsigned k=0;k<2000;k++){
  unsigned n=k==1999?65535:k%1024;
  raw[0]=CONSTANT_UTF8;raw[1]=n>>8;raw[2]=n;
  for(unsigned i=0;i<n;i++)raw[3+i]=(i%255)+1;
  ByteBuf b={.buf=(char*)raw,.rp=0,.wp=n+3,._alloc_size=sizeof raw};
  void **idx=jarbox_cp_arena_create_mode(&b,2,1);
  assert(idx&&idx[1]&&live==1);
  JarBoxCPText *rec=idx[1];
  assert((uintptr_t)&rec->text%_Alignof(Utf8String)==0);
  b.rp=3;ByteBuf legacy=b;
  deny=1;assert(!jarbox_cp_text_read(&rec->text,&b,n)&&b.rp==3&&!rec->text.data);deny=0;
  b.wp=n+2;assert(!jarbox_cp_text_read(&rec->text,&b,n)&&b.rp==3);b.wp=n+3;
  if(n){unsigned char old=raw[3];raw[3]=0;assert(!jarbox_cp_text_read(&rec->text,&b,n)&&b.rp==3);raw[3]=old;}
  Utf8String *s=jarbox_cp_text_read(&rec->text,&b,n),*t=jarbox_compact_cp_utf8_read(&legacy,n);
  assert(s==&rec->text&&t&&s!=t&&utf8_equals(s,t)&&b.rp==legacy.rp);
  assert(utf8_pushback(s,'x')&&utf8_pushback(t,'x')&&utf8_equals(s,t));
  utf8_append_c(s,".class");utf8_append_c(t,".class");assert(utf8_equals(s,t));
  utf8_replace_c(s,".","/");utf8_replace_c(t,".","/");assert(utf8_equals(s,t));
  jarbox_cp_text_destroy(s);assert(!s->data);utf8_destroy(t);mock_free(idx);assert(live==0);count++;
 }
 puts("C26 2000 header ownership, growth, empty/wide lengths, refusal and teardown cases PASS");
}
