#ifndef JARBOX_COMPACT_CP_UTF8_H
#define JARBOX_COMPACT_CP_UTF8_H
/* C22 experiment: exact private buffer, not interning, no shared object. */
static Utf8String *jarbox_compact_cp_utf8_read(ByteBuf *buf, u16 len) {
    if (!bytebuf_hasmore(buf,len)) return NULL;
    const char *p=buf->buf+buf->rp;
    /* Old parser skips raw zero bytes; retain old path for malformed data. */
    if (len && memchr(p,0,len)) return NULL;
    Utf8String *s=jvm_calloc(sizeof(Utf8String));
    if(!s)return NULL;
    s->data=jvm_calloc((u32)len+1);
    if(!s->data){jvm_free(s);return NULL;}
    s->length=len;s->_alloced=(int)len+1;s->hash=0;
    if(len)memcpy(s->data,p,len);
    buf->rp+=len;
    return s;
}
#endif
