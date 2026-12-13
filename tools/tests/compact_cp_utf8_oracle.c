#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "d_type.h"
static int fail_after=-1,live;
static int deny(void){if(fail_after<0)return 0;if(!fail_after)return 1;--fail_after;return 0;}
static void *mock_calloc(u32 n){if(deny())return NULL;void *p=calloc(1,n);if(p)live++;return p;}
static void *mock_malloc(u32 n){if(deny())return NULL;void *p=malloc(n);if(p)live++;return p;}
static void mock_free(void *p){if(p)live--;free(p);}
#define jvm_calloc mock_calloc
#define jvm_malloc mock_malloc
#define jvm_free mock_free
#include "utf8_string.c"
#include "bytebuf.c"
#include "jarbox_compact_cp_utf8.h"
static uint32_t state=0x726f1234;
static uint32_t next(void){state^=state<<13;state^=state>>17;state^=state<<5;return state;}
static Utf8String *legacy(ByteBuf *b,u16 len){
 Utf8String *s=utf8_create();assert(s);
 for(int i=0;i<len;i++){u8 ch=(u8)bytebuf_read(b);utf8_append_part_c(s,&ch,0,1);}
 return s;
}
int main(void){
 unsigned char raw[65536];
 for(int k=0;k<10002;k++){
  u16 n=k==10000?65535:k==10001?0:(u16)(next()%1024);
  for(int i=0;i<n;i++)raw[i]=(unsigned char)(1+next()%255);
  ByteBuf a={.buf=(char *)raw,._alloc_size=sizeof raw,.rp=0,.wp=n},b=a;
  Utf8String *x=legacy(&a,n),*y=jarbox_compact_cp_utf8_read(&b,n);
  assert(y&&a.rp==n&&b.rp==n&&x->length==y->length);
  assert(y->_alloced==n+1&&utf8_equals(x,y)&&!memcmp(utf8_cstr(x),utf8_cstr(y),n+1));
  assert(utf8_pushback(y,'x')&&utf8_pushback(x,'x')&&utf8_equals(x,y));
  utf8_append_c(x,".class");utf8_append_c(y,".class");assert(utf8_equals(x,y));
  utf8_replace_c(x,".","/");utf8_replace_c(y,".","/");assert(utf8_equals(x,y));
  utf8_destroy(x);utf8_destroy(y);assert(live==0);
 }
 for(int k=0;k<1000;k++){
  raw[0]='X';raw[1]=0;raw[2]='Y';
  ByteBuf a={.buf=(char*)raw,._alloc_size=sizeof raw,.rp=0,.wp=3};
  assert(!jarbox_compact_cp_utf8_read(&a,3)&&a.rp==0);
  assert(!jarbox_compact_cp_utf8_read(&a,4)&&a.rp==0);
  raw[1]='Z';
  for(int i=0;i<2;i++){
   fail_after=i;assert(!jarbox_compact_cp_utf8_read(&a,3)&&a.rp==0&&live==0);fail_after=-1;
  }
 }
 puts("C22 compact private string: 10002 parity/growth and 4000 malformed/allocation refusal cases PASS");
}
