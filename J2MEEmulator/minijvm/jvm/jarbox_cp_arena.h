/* Private per-class fixed-size CP records. No shared mutable data.
 * Scan known tags with a read-only cursor, then allocate one zeroed block.
 * The old parser remains authoritative for values and linking. */
#ifndef JARBOX_CP_ARENA_H
#define JARBOX_CP_ARENA_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define JARBOX_CP_ARENA_LIMIT (8u*1024u*1024u)
#if defined(JARBOX_IMMUTABLE_SYMBOL_POOL) && JARBOX_IMMUTABLE_SYMBOL_POOL
#if !defined(JARBOX_CP_LITERAL_SIDECAR) || !JARBOX_CP_LITERAL_SIDECAR
#error "C39 requires C38 literal sidecar"
#endif
#include "jarbox_symbol_pool.h"
#endif
typedef struct {size_t size,align; unsigned payload,wide;} JarBoxCPShape;
#if defined(JARBOX_CP_LITERAL_SIDECAR) && JARBOX_CP_LITERAL_SIDECAR
typedef JB38CompactText JarBoxCPText;
#define JB38_LEGACY_UTF8 JB38LegacyText
#define JB38_LEGACY_EMBEDDED JB38LegacyEmbedded
#else
typedef struct {ConstantUTF8 record; Utf8String text;} JarBoxCPText;
#define JB38_LEGACY_UTF8 ConstantUTF8
#define JB38_LEGACY_EMBEDDED JarBoxCPText
#endif
#define JB_CP_SHAPE(T,P,W) ((JarBoxCPShape){sizeof(T),_Alignof(T),P,W})
static JarBoxCPShape jarbox_cp_shape(unsigned tag){
 switch(tag){
  case CONSTANT_UTF8:return JB_CP_SHAPE(JB38_LEGACY_UTF8,0,0);
  case CONSTANT_INTEGER:return JB_CP_SHAPE(ConstantInteger,4,0);
  case CONSTANT_FLOAT:return JB_CP_SHAPE(ConstantFloat,4,0);
  case CONSTANT_LONG:return JB_CP_SHAPE(ConstantLong,8,1);
  case CONSTANT_DOUBLE:return JB_CP_SHAPE(ConstantDouble,8,1);
  case CONSTANT_CLASS:return JB_CP_SHAPE(ConstantClassRef,2,0);
  case CONSTANT_STRING_REF:return JB_CP_SHAPE(ConstantStringRef,2,0);
  case CONSTANT_FIELD_REF:return JB_CP_SHAPE(ConstantFieldRef,4,0);
  case CONSTANT_METHOD_REF:
  case CONSTANT_INTERFACE_METHOD_REF:return JB_CP_SHAPE(ConstantMethodRef,4,0);
  case CONSTANT_NAME_AND_TYPE:return JB_CP_SHAPE(ConstantNameAndType,4,0);
  /* Match actual legacy allocation sizes, rejecting incompatible layouts. */
  case CONSTANT_METHOD_TYPE:
   if(sizeof(ConstantMethodType)>sizeof(ConstantNameAndType)||_Alignof(ConstantMethodType)>_Alignof(ConstantNameAndType))break;
   return JB_CP_SHAPE(ConstantNameAndType,2,0);
  case CONSTANT_METHOD_HANDLE:
   if(sizeof(ConstantMethodHandle)>sizeof(ConstantNameAndType)||_Alignof(ConstantMethodHandle)>_Alignof(ConstantNameAndType))break;
   return JB_CP_SHAPE(ConstantNameAndType,3,0);
  case CONSTANT_INVOKE_DYNAMIC:
   if(sizeof(ConstantInvokeDynamic)>sizeof(ConstantNameAndType)||_Alignof(ConstantInvokeDynamic)>_Alignof(ConstantNameAndType))break;
   return JB_CP_SHAPE(ConstantNameAndType,4,0);
 }
 return (JarBoxCPShape){0};
}
#undef JB_CP_SHAPE
static size_t jarbox_cp_layout_mode(const ByteBuf *buf,s32 count,unsigned char *block,size_t limit,int embedded){
 if(!buf||!buf->buf||buf->rp>buf->wp||buf->wp>buf->_alloc_size||count<1||count>65535)return 0;
 /* Dense mode: aligned records grow from the front, byte payloads
  * from the back. Sizing and publication still use only two scans. */
#if defined(JARBOX_CP_LITERAL_SIDECAR) && JARBOX_CP_LITERAL_SIDECAR
 if(embedded<0||embedded>4)return 0;
#else
 if(embedded<0||embedded>3)return 0;
#endif
 size_t off=(size_t)count*sizeof(void*),p=buf->rp,end=buf->wp;
 size_t tail=limit;
 if(off>limit)return 0;
 const unsigned char *b=(const unsigned char*)buf->buf;
 void **index=(void**)block;
 for(s32 i=1;i<count;i++){
  if(p>=end)return 0;
  unsigned tag=b[p++];
  JarBoxCPShape sh=jarbox_cp_shape(tag);
  if(embedded&&tag==CONSTANT_UTF8){
   sh.size=embedded==4?sizeof(JarBoxCPText):sizeof(JB38_LEGACY_EMBEDDED);
   sh.align=embedded==4?_Alignof(JarBoxCPText):_Alignof(JB38_LEGACY_EMBEDDED);
  }
  if(!sh.size||!sh.align||sh.align>_Alignof(max_align_t))return 0;
  size_t payload=sh.payload;
  if(tag==CONSTANT_UTF8){
   if(end-p<2)return 0;
   payload=((size_t)b[p]<<8)|b[p+1];p+=2;
  }
  if(payload>end-p)return 0;
  p+=payload;
  size_t pad=(sh.align-off%sh.align)%sh.align;
  if(off>tail||pad>tail-off||sh.size>tail-off-pad)return 0;
  off+=pad;
  if(index)index[i]=block+off;
  off+=sh.size;
  if(embedded==2 && tag==CONSTANT_UTF8){
   if(payload+1>limit-off)return 0;
   if(index){
    JarBoxCPText *rec=index[i];
    rec->text.data=block+off;
    rec->text._alloced=-(int)(payload+1);
   }
   off+=payload+1;
  }
  if(embedded>=3 && tag==CONSTANT_UTF8){
#if defined(JARBOX_IMMUTABLE_SYMBOL_POOL) && JARBOX_IMMUTABLE_SYMBOL_POOL
   const unsigned char *symbol=embedded==4?jb39_find_symbol(b+p-payload,payload):NULL;
   if(symbol){
    if(index){
     JarBoxCPText *rec=index[i];
     /* Legacy header stays private; bytes are read-only and COW. */
     rec->text.data=(utf8_char*)symbol;
     rec->text._alloced=-65536-(int)(payload+1);
    }
    continue; /* UTF8 never occupies a wide slot */
   }
#endif
   if(payload+1>tail-off)return 0;
   tail-=payload+1;
   if(index){
    JarBoxCPText *rec=index[i];
    rec->text.data=block+tail;
    rec->text._alloced=-(int)(payload+1);
   }
  }
  if(sh.wide){if(i+1>=count)return 0;++i;}
 }
 if(embedded>=3){
  /* The second scan must meet the exact boundary from sizing. */
  if(index&&off!=tail)return 0;
  return off+(limit-tail);
 }
 return off;
}
static size_t jarbox_cp_layout(const ByteBuf *buf,s32 count,unsigned char *block,size_t limit){
 return jarbox_cp_layout_mode(buf,count,block,limit,0);
}
static void **jarbox_cp_arena_create_mode(const ByteBuf *buf,s32 count,int embedded){
 size_t bytes=jarbox_cp_layout_mode(buf,count,NULL,JARBOX_CP_ARENA_LIMIT,embedded);
 if(!bytes)return NULL;
 unsigned char *block=jvm_calloc((u32)bytes);
 if(!block)return NULL;
 if(jarbox_cp_layout_mode(buf,count,block,bytes,embedded)!=bytes){jvm_free(block);return NULL;}
 return (void**)block;
}
#if defined(JARBOX_CP_LITERAL_SIDECAR) && JARBOX_CP_LITERAL_SIDECAR
/* Exact unique literal targets. Refuse invalid/unsupported layouts before
 * publishing anything. Existing dense layout validation is authoritative. */
static int jb38_literal_census(const ByteBuf *buf,s32 count,u32 *roots,uint64_t *refs){
 uint64_t texts[1024];
 if(!buf||!buf->buf||buf->rp>buf->wp||buf->wp>buf->_alloc_size||count<1||count>65535)return 0;
 unsigned words=((unsigned)count+63)/64;
 memset(texts,0,words*sizeof(*texts));memset(refs,0,words*sizeof(*refs));
 size_t p=buf->rp,end=buf->wp;
 const u8*b=(const u8*)buf->buf;
 for(s32 i=1;i<count;i++){
  if(p>=end)return 0;
  unsigned tag=b[p++];JarBoxCPShape sh=jarbox_cp_shape(tag);if(!sh.size)return 0;
  size_t n=sh.payload;
  if(tag==CONSTANT_UTF8){
   if(end-p<2)return 0;
   n=((size_t)b[p]<<8)|b[p+1];p+=2;
   texts[(unsigned)i>>6]|=UINT64_C(1)<<(i&63);
  }
  if(n>end-p)return 0;
  if(tag==CONSTANT_STRING_REF){
   unsigned k=((unsigned)b[p]<<8)|b[p+1];if(!k||k>=(unsigned)count)return 0;
   refs[k>>6]|=UINT64_C(1)<<(k&63);
  }
  p+=n;if(sh.wide){if(i+1>=count)return 0;i++;}
 }
 u32 n=0;
 for(unsigned k=0;k<words;k++){
  if(refs[k]&~texts[k])return 0;
  n+=(u32)__builtin_popcountll(refs[k]);
 }
 *roots=n;return 1;
}
static void **jb38_arena_create(const ByteBuf *buf,s32 count,Instance ***roots,u32 *root_count){
 size_t bytes=jarbox_cp_layout_mode(buf,count,NULL,JARBOX_CP_ARENA_LIMIT,4);
 uint64_t refs[1024];u32 n=0;if(!bytes||!jb38_literal_census(buf,count,&n,refs))return NULL;
 size_t align=_Alignof(Instance*),pad=(align-bytes%align)%align;
 if(pad>JARBOX_CP_ARENA_LIMIT-bytes||(size_t)n*sizeof(Instance*)>JARBOX_CP_ARENA_LIMIT-bytes-pad)return NULL;
 size_t total=bytes+pad+(size_t)n*sizeof(Instance*);
 u8*block=jvm_calloc((u32)total);if(!block)return NULL;
 if(jarbox_cp_layout_mode(buf,count,block,bytes,4)!=bytes){jvm_free(block);return NULL;}
 /* Assign ordinals from validated bitmap before parsing. */
 void**index=(void**)block;u32 slot=0;
 for(unsigned k=0;k<((unsigned)count+63)/64;k++){
  uint64_t mask=refs[k];
  while(mask){
   unsigned i=k*64+(unsigned)__builtin_ctzll(mask);
   ((ConstantUTF8*)index[i])->literal_slot=(u16)++slot;
   mask&=mask-1;
  }
 }
 if(slot!=n){jvm_free(block);return NULL;}
 *roots=n?(Instance**)(block+bytes+pad):NULL;*root_count=n;return index;
}
#endif
static void **jarbox_cp_arena_create(const ByteBuf *buf,s32 count){
 return jarbox_cp_arena_create_mode(buf,count,0);
}
#endif
