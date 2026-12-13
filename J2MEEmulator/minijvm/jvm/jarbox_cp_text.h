#ifndef JARBOX_CP_TEXT_H
#define JARBOX_CP_TEXT_H
/* Header is class-owned; mutable content remains independently allocated. */
static Utf8String *jarbox_cp_text_read(Utf8String *s,ByteBuf *buf,u16 len){
 if(!bytebuf_hasmore(buf,len))return NULL;
 const char *p=buf->buf+buf->rp;
 if(len&&memchr(p,0,len))return NULL;
#if defined(JARBOX_IMMUTABLE_SYMBOL_POOL) && JARBOX_IMMUTABLE_SYMBOL_POOL
 if(utf8_data_shared(s)){
  if(utf8_capacity(s)!=(int)len+1||memcmp(s->data,p,len))return NULL;
  s->length=len;s->hash=0;buf->rp+=len;return s;
 }
#endif
 int arena=utf8_data_arena_owned(s);
 utf8_char *data=arena?s->data:jvm_calloc((u32)len+1);
 if(!data||(arena&&utf8_capacity(s)!=(int)len+1))return NULL;
 if(len)memcpy(data,p,len);
 s->data=data;s->length=len;s->_alloced=arena?-((int)len+1):(int)len+1;s->hash=0;
 buf->rp+=len;return s;
}
static void jarbox_cp_text_destroy(Utf8String *s){
 if(!utf8_data_arena_owned(s))jvm_free(s->data);s->data=NULL;s->length=0;s->_alloced=0;s->hash=0;
}
#endif
