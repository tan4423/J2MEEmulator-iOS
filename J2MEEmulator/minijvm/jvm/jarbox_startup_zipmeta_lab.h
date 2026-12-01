#ifndef JARBOX_STARTUP_ZIPMETA_LAB_H
#define JARBOX_STARTUP_ZIPMETA_LAB_H
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
typedef struct {uint64_t index_calls,size_calls;int active;} JBZipMetaLab;
extern _Thread_local JBZipMetaLab jb_zipmeta_lab;
static inline int jb_zipmeta_enabled(void){
    static _Thread_local int mode=-1;
    if(mode<0){const char *s=getenv("JARBOX_LAB_ZIP_META");mode=s&&!strcmp(s,"1");}
    return mode;
}
static inline int jb_zipmeta_lazy(void){
    static _Thread_local int mode=-1;
    if(mode<0){const char *s=getenv("JARBOX_LAB_LAZY_LINKING");mode=s&&!strcmp(s,"1");}
    return mode;
}
static inline void jb_zipmeta_begin(void){
    const char *s=getenv("JARBOX_LAB_ZIP_META");
    memset(&jb_zipmeta_lab,0,sizeof jb_zipmeta_lab);
    jb_zipmeta_lab.active=s&&(!strcmp(s,"0")||!strcmp(s,"1"));
}
static inline void jb_zipmeta_end(void){
    if(!jb_zipmeta_lab.active)return;
    jb_zipmeta_lab.active=0;
    fprintf(stderr,"LAB_ZIP_META enabled=%d lazy=%d index_calls=%llu size_calls=%llu\n",jb_zipmeta_enabled(),jb_zipmeta_lazy(),
        (unsigned long long)jb_zipmeta_lab.index_calls,(unsigned long long)jb_zipmeta_lab.size_calls);
}
#endif
#endif
