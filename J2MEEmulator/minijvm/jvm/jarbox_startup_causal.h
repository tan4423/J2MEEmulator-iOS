#ifndef JARBOX_STARTUP_CAUSAL_H
#define JARBOX_STARTUP_CAUSAL_H
/* Causal experiment only. Shallow mode changes exception stack trace
 * semantics and must NEVER be shipped. Only the MIDlet owner thread
 * between phase 2 and phase 3 may use it. Production compiles out. */
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { JB_CAUSAL_SLOTS=128, JB_CAUSAL_NAME=192 };
typedef struct { uint64_t count; unsigned len; unsigned char key[JB_CAUSAL_NAME]; } JBCausalSite;
typedef struct {
    int active,shallow;
    uint64_t loader_native_hits,loader_fallbacks;
    uint64_t objects,arrays,requests,frames,alloc_samples,alloc_omitted,trace_samples,trace_omitted;
    JBCausalSite allocations[JB_CAUSAL_SLOTS],traces[JB_CAUSAL_SLOTS];
} JBCausal;
extern _Thread_local JBCausal jb_causal;
/* Process-fixed experiment flags; no effect in iOS. */
static inline int jb_loader_lazy(void) {
    static _Thread_local int mode=-1;
    if(mode<0){const char *s=getenv("JARBOX_LAB_LOADER");mode=s&&(!strcmp(s,"lazy")||!strcmp(s,"direct_lazy"));}
    return mode;
}
static inline int jb_loader_direct(void) {
    static _Thread_local int mode=-1;
    if(mode<0){const char *s=getenv("JARBOX_LAB_LOADER");mode=s&&(!strcmp(s,"direct")||!strcmp(s,"direct_lazy"));}
    return mode;
}
static inline void jb_loader_native_hit(Instance *loader) {
    if(jb_causal.active&&loader)++jb_causal.loader_native_hits;
}
static inline void jb_loader_fallback(void) {
    if(jb_causal.active)++jb_causal.loader_fallbacks;
}
static inline int jb_causal_library(const Utf8String *n) {
    if(!n||!n->data)return 1;
    static const char *prefixes[]={"java/","javax/","com/sun/","org/mini/"};
    for(unsigned i=0;i<sizeof prefixes/sizeof prefixes[0];i++){
        size_t k=strlen(prefixes[i]);
        if(n->length>=(int)k&&!memcmp(n->data,prefixes[i],k))return 1;
    }
    return 0;
}
static inline void jb_causal_site(JBCausalSite *sites,uint64_t *omitted,Runtime *r) {
    Runtime *first=NULL,*game=NULL;
    for(int i=0;r&&i<48;i++,r=r->parent){
        if(!r->clazz||!r->clazz->name||!r->method||!r->method->name)continue;
        if(!first)first=r;
        if(!jb_causal_library(r->clazz->name)){game=r;break;}
    }
    if(!first){++*omitted;return;}
    unsigned char key[JB_CAUSAL_NAME];unsigned len=0;
    Runtime *frames[2]={first,game};
    for(int i=0;i<2;i++){
        Runtime *f=frames[i];
        if(!f)break;
        const Utf8String *a=f->clazz->name,*b=f->method->name;
        if(!a->data||!b->data||a->length<=0||b->length<=0||
           (uint64_t)len+a->length+b->length+2>sizeof key){++*omitted;return;}
        if(i)key[len++]='|';
        memcpy(key+len,a->data,a->length);len+=a->length;key[len++]='.';
        memcpy(key+len,b->data,b->length);len+=b->length;
    }
    uint64_t hash=UINT64_C(14695981039346656037);
    for(unsigned i=0;i<len;i++){hash^=key[i];hash*=UINT64_C(1099511628211);}
    for(unsigned i=0;i<JB_CAUSAL_SLOTS;i++){
        JBCausalSite *e=&sites[(hash+i)&(JB_CAUSAL_SLOTS-1)];
        if(!e->count){e->len=len;memcpy(e->key,key,len);e->count=1;return;}
        if(e->len==len&&!memcmp(e->key,key,len)){++e->count;return;}
    }
    ++*omitted;
}
static inline void jb_causal_begin(void) {
    memset(&jb_causal,0,sizeof jb_causal);
    const char *mode=getenv("JARBOX_LAB_STARTUP_CAUSAL");
    if(mode&&(!strcmp(mode,"full")||!strcmp(mode,"shallow"))){
        jb_causal.active=1;jb_causal.shallow=!strcmp(mode,"shallow");
    }
}
static inline void jb_causal_alloc(Runtime *r,int array) {
    if(!jb_causal.active)return;
    uint64_t n=array?++jb_causal.arrays:++jb_causal.objects;
    if((n-1)%128)return;
    ++jb_causal.alloc_samples;
    jb_causal_site(jb_causal.allocations,&jb_causal.alloc_omitted,r);
}
static inline void jb_causal_trace(Runtime *r) {
    if(!jb_causal.active)return;
    ++jb_causal.requests;
    if((jb_causal.requests-1)%8)return;
    ++jb_causal.trace_samples;
    jb_causal_site(jb_causal.traces,&jb_causal.trace_omitted,r);
}
static inline void jb_causal_frame(void) {if(jb_causal.active)++jb_causal.frames;}
static inline int jb_causal_shallow(void) {return jb_causal.active&&jb_causal.shallow;}
static inline void jb_causal_dump_sites(const char *kind,JBCausalSite *sites,uint64_t total,uint64_t missing) {
    unsigned char used[JB_CAUSAL_SLOTS]={0};uint64_t shown=0;
    for(int i=0;i<12;i++){
        int best=-1;
        for(int j=0;j<JB_CAUSAL_SLOTS;j++)if(!used[j]&&sites[j].count&&(best<0||sites[j].count>sites[best].count))best=j;
        if(best<0)break;
        JBCausalSite *e=&sites[best];used[best]=1;shown+=e->count;
        fprintf(stderr,"LAB_CAUSAL_SITE kind=%s samples=%llu key_hex=",kind,(unsigned long long)e->count);
        for(unsigned j=0;j<e->len;j++)fprintf(stderr,"%02x",(unsigned)e->key[j]);
        fputc('\n',stderr);
    }
    fprintf(stderr,"LAB_CAUSAL_SITES kind=%s total=%llu omitted=%llu unrecorded=%llu\n",kind,
        (unsigned long long)total,(unsigned long long)(total-shown),(unsigned long long)missing);
}
static inline void jb_causal_end(void) {
    if(!jb_causal.active)return;
    jb_causal.active=0;
    fprintf(stderr,"LAB_CAUSAL mode=%s objects=%llu arrays=%llu requests=%llu frames=%llu\n",
        jb_causal.shallow?"shallow":"full",(unsigned long long)jb_causal.objects,
        (unsigned long long)jb_causal.arrays,(unsigned long long)jb_causal.requests,(unsigned long long)jb_causal.frames);
    fprintf(stderr,"LAB_LOADER lazy=%d direct=%d native_hits=%llu fallbacks=%llu\n",jb_loader_lazy(),jb_loader_direct(),(unsigned long long)jb_causal.loader_native_hits,(unsigned long long)jb_causal.loader_fallbacks);
    jb_causal_dump_sites("alloc",jb_causal.allocations,jb_causal.alloc_samples,jb_causal.alloc_omitted);
    jb_causal_dump_sites("trace",jb_causal.traces,jb_causal.trace_samples,jb_causal.trace_omitted);
}
#else
#define jb_causal_alloc(r,a) ((void)0)
#define jb_loader_native_hit(loader) ((void)0)
#define jb_loader_fallback() ((void)0)
#define jb_causal_trace(r) ((void)0)
#define jb_causal_frame() ((void)0)
#define jb_causal_shallow() (0)
#endif
#endif
