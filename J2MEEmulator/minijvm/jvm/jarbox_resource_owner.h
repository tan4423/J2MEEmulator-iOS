#ifndef JARBOX_RESOURCE_OWNER_H
#define JARBOX_RESOURCE_OWNER_H
/* Startup-only candidate: per-session identity, no shared Java references. */
#include <sys/stat.h>
#include <stdint.h>
#if defined(__APPLE__)
#define JB_MTIME st_mtimespec
#define JB_CTIME st_ctimespec
#else
#define JB_MTIME st_mtim
#define JB_CTIME st_ctim
#endif
#include <stdlib.h>
#include <string.h>
typedef struct {
    char path[4096];
    struct stat identity;
    int status; /* 1 admitted, -1 syntax, -2 realpath, -3 nonregular/stat, -4 canonical syntax */
} JBResourceArchive;
typedef struct {
    JBResourceArchive archives[3];
    int ready;
    unsigned admitted_mask;
    unsigned phase; /* 0 waiting, 1 constructor, 2 closed */
    uint64_t calls, hits, misses, fallback;
    uint64_t data_calls,data_hits,data_fallback,data_misses;
    /* Positive hit, negative hit, and miss-or-bypass telemetry for class data. */
    uint64_t data_cache_hits,data_cache_negative_hits,data_cache_misses;
} JBResourceOwner;
static inline int jb_resource_same_stat(const struct stat *a,const struct stat *b) {
    return S_ISREG(a->st_mode)&&S_ISREG(b->st_mode)&&a->st_dev==b->st_dev&&
        a->st_ino==b->st_ino&&a->st_size==b->st_size&&a->st_mode==b->st_mode&&
        a->JB_MTIME.tv_sec==b->JB_MTIME.tv_sec&&a->JB_MTIME.tv_nsec==b->JB_MTIME.tv_nsec&&
        a->JB_CTIME.tv_sec==b->JB_CTIME.tv_sec&&a->JB_CTIME.tv_nsec==b->JB_CTIME.tv_nsec;
}
/* Conservative URL-safe path expansion: spaces and ordinary filename punctuation.
 * Preserve exact path spelling; never normalize or rewrite the URL. */
/* UTF-8 path only. Deliberately limited to common Latin letters/combining
 * marks and CJK unified ideographs. Reject malformed sequences, controls,
 * URL syntax, supplementary chars and untested Unicode categories. */
static inline int jb_resource_path_ok(const char *p) {
    if(!p||p[0]!='/'||strlen(p)>=4096||strstr(p,"//")||strstr(p,"/./")||strstr(p,"/../"))return 0;
    size_t len=strlen(p);
    if(len<=1||p[len-1]=='/'||p[len-1]==' '||
       (len>=2&&!strcmp(p+len-2,"/."))||(len>=3&&!strcmp(p+len-3,"/..")))return 0;
    const unsigned char *q=(const unsigned char*)p;
    const unsigned char *end=q+len;
    while(q<end) {
        unsigned c=*q++;
        if(c<128) {
            if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||strchr("/._-$ ()[]",c)))return 0;
            continue;
        }
        unsigned cp;
        if(c>=0xc2&&c<=0xdf&&end-q>=1&&(q[0]&0xc0)==0x80) {
            cp=((c&31)<<6)|(q[0]&63);q++;
        } else if(c>=0xe0&&c<=0xef&&end-q>=2&&(q[0]&0xc0)==0x80&&(q[1]&0xc0)==0x80) {
            cp=((c&15)<<12)|((q[0]&63)<<6)|(q[1]&63);q+=2;
            if(cp<0x800||(cp>=0xd800&&cp<=0xdfff))return 0;
        } else return 0;
        if(!((cp>=0xc0&&cp<=0x2af&&cp!=0xd7&&cp!=0xf7)||
             (cp>=0x300&&cp<=0x36f)||(cp>=0x1e00&&cp<=0x1eff)||
             (cp>=0x4e00&&cp<=0x9fff)))return 0;
    }
    return 1;
}
static inline int jb_resource_name_ok(const char *p) {
    if(!p||!*p||strlen(p)>4096||p[0]=='/'||strstr(p,"//")||strstr(p,"/./")||strstr(p,"/../"))return 0;
    for(const unsigned char *q=(const unsigned char*)p;*q;q++)
        if(!((*q>='A'&&*q<='Z')||(*q>='a'&&*q<='z')||(*q>='0'&&*q<='9')||strchr("/._-$",*q)))return 0;
    return 1;
}
/* Only called by launch owner before Java execution; one publication. */
static inline int jb_resource_configure(JBResourceOwner *o,const char *r,const char *a,const char *g) {
    if(!o||o->ready)return 0;
    const char *paths[]={r,a,g};
    for(int i=0;i<3;i++){
        JBResourceArchive *a=&o->archives[i];
        const char *p=paths[i];if(!jb_resource_path_ok(p)){a->status=-1;continue;}
        char *resolved=realpath(p,NULL);
        if(!resolved){a->status=-2;continue;}
        int canonical=jb_resource_path_ok(resolved);free(resolved);
        if(!canonical){a->status=-4;continue;}
        if(lstat(p,&a->identity)||!S_ISREG(a->identity.st_mode)){a->status=-3;continue;}
        memcpy(a->path,p,strlen(p)+1);
        a->status=1;o->admitted_mask|=1u<<i;
    }
    o->ready=o->admitted_mask!=0;return o->ready;
}
static inline const JBResourceArchive *jb_resource_admit(const JBResourceOwner *o,const char *path) {
    if(!o||!o->ready||!path)return NULL;
    for(int i=0;i<3;i++)if((o->admitted_mask&(1u<<i))&&!strcmp(o->archives[i].path,path)) {
        struct stat now;
        if(!lstat(path,&now)&&jb_resource_same_stat(&o->archives[i].identity,&now))return &o->archives[i];
        return NULL;
    }
    return NULL;
}
static inline int jb_resource_recheck(const JBResourceArchive *a) {
    struct stat now;
    return a&&!lstat(a->path,&now)&&jb_resource_same_stat(&a->identity,&now);
}
static inline void jb_resource_phase(JBResourceOwner *o,int phase) {
    if(!o||!o->ready)return;
    if(phase==2){unsigned expected=0;__atomic_compare_exchange_n(&o->phase,&expected,1,0,__ATOMIC_RELEASE,__ATOMIC_RELAXED);}
    if(phase>=3)__atomic_store_n(&o->phase,2,__ATOMIC_RELEASE);
}
static inline int jb_resource_active(const JBResourceOwner *o) {
    return o&&o->ready&&__atomic_load_n(&o->phase,__ATOMIC_ACQUIRE)==1;
}
static inline void jb_resource_count(JBResourceOwner *o,int r) {
    __atomic_add_fetch(&o->calls,1,__ATOMIC_RELAXED);
    __atomic_add_fetch(r==-2?&o->fallback:r<0?&o->misses:&o->hits,1,__ATOMIC_RELAXED);
}
#endif
