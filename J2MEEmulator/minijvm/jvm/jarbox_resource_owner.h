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
} JBResourceArchive;
typedef struct {
    JBResourceArchive archives[3];
    int ready;
    unsigned phase; /* 0 waiting, 1 constructor, 2 closed */
    uint64_t calls, hits, misses, fallback;
} JBResourceOwner;
static inline int jb_resource_same_stat(const struct stat *a,const struct stat *b) {
    return S_ISREG(a->st_mode)&&S_ISREG(b->st_mode)&&a->st_dev==b->st_dev&&
        a->st_ino==b->st_ino&&a->st_size==b->st_size&&a->st_mode==b->st_mode&&
        a->JB_MTIME.tv_sec==b->JB_MTIME.tv_sec&&a->JB_MTIME.tv_nsec==b->JB_MTIME.tv_nsec&&
        a->JB_CTIME.tv_sec==b->JB_CTIME.tv_sec&&a->JB_CTIME.tv_nsec==b->JB_CTIME.tv_nsec;
}
static inline int jb_resource_path_ok(const char *p) {
    if(!p||p[0]!='/'||strlen(p)>=4096||strstr(p,"//")||strstr(p,"/./")||strstr(p,"/../"))return 0;
    for(const unsigned char *q=(const unsigned char*)p;*q;q++)
        if(!((*q>='A'&&*q<='Z')||(*q>='a'&&*q<='z')||(*q>='0'&&*q<='9')||strchr("/._-$",*q)))return 0;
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
        const char *p=paths[i];if(!jb_resource_path_ok(p))return 0;
        char *resolved=realpath(p,NULL);
        /* Preserve the original URL path; /var may resolve to /private/var on iOS. */
        int canonical=resolved&&jb_resource_path_ok(resolved);free(resolved);
        if(!canonical||lstat(p,&o->archives[i].identity)||!S_ISREG(o->archives[i].identity.st_mode))return 0;
        memcpy(o->archives[i].path,p,strlen(p)+1);
    }
    o->ready=1;return 1;
}
static inline const JBResourceArchive *jb_resource_admit(const JBResourceOwner *o,const char *path) {
    if(!o||!o->ready||!path)return NULL;
    for(int i=0;i<3;i++)if(!strcmp(o->archives[i].path,path)) {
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
