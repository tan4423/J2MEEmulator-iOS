#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "utf8_string.h"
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
 static unsigned char raw[65540];
 unsigned cases=0,refusals=0;
 for(unsigned k=0;k<2000;k++){
  unsigned n=k==1999?65535:k%1024;
  raw[0]=CONSTANT_UTF8;raw[1]=n>>8;raw[2]=n;
  for(unsigned i=0;i<n;i++)raw[3+i]=(i%255)+1;
  ByteBuf b={.buf=(char*)raw,.rp=0,.wp=n+3,._alloc_size=sizeof raw};
  deny=1;assert(!jarbox_cp_arena_create_mode(&b,2,2)&&!live&&b.rp==0);deny=0;refusals++;
  void **idx=jarbox_cp_arena_create_mode(&b,2,2);assert(idx&&idx[1]&&live==1);
  JarBoxCPText *r=idx[1];Utf8String *s=&r->text;
  assert(s->data==(u8*)(r+1)&&utf8_data_arena_owned(s)&&utf8_capacity(s)==(int)n+1);
  b.rp=3;ByteBuf legacy=b;
  b.wp=n+2;assert(!jarbox_cp_text_read(s,&b,n)&&b.rp==3);b.wp=n+3;refusals++;
  if(n){unsigned char old=raw[3];raw[3]=0;assert(!jarbox_cp_text_read(s,&b,n)&&!jarbox_compact_cp_utf8_read(&b,n)&&b.rp==3);raw[3]=old;refusals++;}
  deny=1;assert(jarbox_cp_text_read(s,&b,n)==s&&live==1);deny=0;
  Utf8String*t=jarbox_compact_cp_utf8_read(&legacy,n);
  assert(t&&utf8_equals(s,t)&&b.rp==legacy.rp&&live==3);
  u8 *original=s->data;
  assert(utf8_pushback(s,'x')&&utf8_pushback(t,'x')&&utf8_equals(s,t)&&s->data==original);
  deny=1;assert(!utf8_pushback(s,'y')&&s->data==original&&utf8_data_arena_owned(s)&&utf8_equals(s,t));deny=0;refusals++;
  assert(utf8_pushback(s,'y')&&utf8_pushback(t,'y')&&utf8_equals(s,t)&&!utf8_data_arena_owned(s)&&s->data!=original);
  assert(utf8_cstr(s)&&!strcmp(utf8_cstr(s),utf8_cstr(t)));
  utf8_append(s,s);utf8_append(t,t);assert(utf8_equals(s,t));
  utf8_replace_c(s,"x","q");utf8_replace_c(t,"x","q");assert(utf8_equals(s,t));
  jarbox_cp_text_destroy(s);utf8_destroy(t);mock_free(idx);assert(!live);cases++;
  /* Destroy without detaching as well. */
  b.rp=0;idx=jarbox_cp_arena_create_mode(&b,2,2);assert(idx&&live==1);
  r=idx[1];b.rp=3;assert(jarbox_cp_text_read(&r->text,&b,n));
  jarbox_cp_text_destroy(&r->text);assert(live==1);mock_free(idx);assert(!live);
 }
 printf("C34 %u ownership/detach cases, %u refusals, arena and detached teardown PASS\n",cases,refusals);
}
