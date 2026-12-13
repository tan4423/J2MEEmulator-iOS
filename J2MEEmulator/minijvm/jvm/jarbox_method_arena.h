#ifndef JARBOX_METHOD_ARENA_H
#define JARBOX_METHOD_ARENA_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/* The existing converter remains authoritative. This read-only pass only
 * selects storage. Every subregion is independently aligned and mutable. */
#define JB27_LIMIT (8u*1024u*1024u)
typedef struct {size_t total,code,original,ex,line,local;unsigned eliminated;} JB27Layout;
static unsigned jb27_u2(const u8 *p){return ((unsigned)p[0]<<8)|p[1];}
static uint32_t jb27_u4(const u8 *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static int jb27_reserve(size_t *end,size_t *offset,size_t bytes){
 const size_t a=_Alignof(max_align_t);
 size_t pad=(a-*end%a)%a;
 if(!bytes)bytes=1; /* Preserve a usable non-NULL empty allocation. */
 if(*end>JB27_LIMIT||pad>JB27_LIMIT-*end||bytes>JB27_LIMIT-*end-pad)return 0;
 *offset=*end+pad;*end=*offset+bytes;return 1;
}
static int jb27_name(const JClass *c,unsigned i){
 if(!c||!c->constant_item_ptr||c->constant_item_count<1||!i||i>=(unsigned)c->constant_item_count)return -1;
 ConstantItem *v=c->constant_item_ptr[i];
 if(!v||v->tag!=CONSTANT_UTF8)return -1;
 Utf8String *s=((ConstantUTF8*)v)->utfstr;
 if(!s||!s->data||s->length<0)return -1;
 if(utf8_equals_c(s,"LineNumberTable"))return 1;
 if(utf8_equals_c(s,"LocalVariableTable"))return 2;
 return 0;
}
static int jb27_layout(const AttributeInfo *attr,const JClass *clazz,JB27Layout *result){
 if(!attr||!attr->info||attr->attribute_length<12)return 0;
 const u8 *p=attr->info;size_t len=(size_t)attr->attribute_length;
 if(len>JB27_LIMIT)return 0;
 size_t n=jb27_u4(p+4),at=8;
 if(!n||n>65535||n>len-at)return 0;
 JB27Layout l={.total=sizeof(CodeAttribute)};
 if(!jb27_reserve(&l.total,&l.code,n)||!jb27_reserve(&l.total,&l.original,n))return 0;
 l.eliminated=2;at+=n;
 if(len-at<2)return 0;
 size_t ex=jb27_u2(p+at);at+=2;
 if(ex>(len-at)/8)return 0;
 if(!jb27_reserve(&l.total,&l.ex,ex*sizeof(ExceptionTable)))return 0;
 l.eliminated++;at+=ex*8;
 if(len-at<2)return 0;
 unsigned count=jb27_u2(p+at);at+=2;
 for(unsigned i=0;i<count;i++){
  if(len-at<6)return 0;
  int kind=jb27_name(clazz,jb27_u2(p+at));
  size_t size=jb27_u4(p+at+2);at+=6;
  if(kind<0||size>len-at)return 0;
  if(kind){
   if(size<2)return 0;
   size_t rows=jb27_u2(p+at),stride=kind==1?4:10;
   if(rows>(size-2)/stride||size!=2+rows*stride)return 0;
   size_t *offset=kind==1?&l.line:&l.local;
   if(*offset)return 0; /* Legacy converter permits duplicates; do not pack. */
   if(!jb27_reserve(&l.total,offset,rows*(kind==1?sizeof(LineNumberTable):sizeof(LocalVarTable))))return 0;
   l.eliminated++;
  }
  at+=size;
 }
 if(at!=len)return 0;
 *result=l;return 1;
}
static CodeAttribute *jb27_create(const AttributeInfo *attr,const JClass *clazz,unsigned *eliminated){
 JB27Layout l;
 if(!jb27_layout(attr,clazz,&l))return NULL;
 CodeAttribute *c=jvm_calloc((u32)l.total);
 if(!c)return NULL;
 u8 *base=(u8*)c;
 c->arena_packed=1;c->code=base+l.code;c->bytecode_for_jit=base+l.original;
 c->exception_table=(ExceptionTable*)(base+l.ex);
 if(l.line)c->line_number_table=(LineNumberTable*)(base+l.line);
 if(l.local)c->local_var_table=(LocalVarTable*)(base+l.local);
 if(eliminated)*eliminated=l.eliminated;
 return c;
}
#endif
