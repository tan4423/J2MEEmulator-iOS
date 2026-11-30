#ifndef JARBOX_COMBAT_RECORDER_H
#define JARBOX_COMBAT_RECORDER_H
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <inttypes.h>
#include "jarbox_game_health.h"
#define JBC_ROWS 120u
#define JBC_INCIDENTS 8u
#define JBC_PERIOD_MS 10000u
#define JBC_QUIET_MS 60000u
enum { JBC_S6=1,JBC_O=2,JBC_HP=4,JBC_X=8,JBC_Y=16,JBC_FA=32,JBC_EZ=64,JBC_CS=128,JBC_CW=256,JBC_CA=512 };
typedef struct {
    uint64_t ms,world,auto_calls,ready,blocked,service,direct_a,direct_n,q,e4_blocked,rx,tx,terminal,tx_error,conn_ok,conn_fail,map_stamp,loading_on,loading_off,fs_stamp,bang_stamp;
    int32_t mode,s6,o,hp,x,y;
    uint32_t valid,refs;
} JarBoxCombatRow;
typedef struct { JarBoxCombatRow before,first,last,next; unsigned valid,closed; } JarBoxCombatIncident;
typedef struct {
    unsigned lock;
    uint64_t next_ms,rows_total,incidents_total;
    JarBoxCombatRow rows[JBC_ROWS];
    JarBoxCombatIncident active,longest,incidents[JBC_INCIDENTS];
} JarBoxCombatRecorder;
static inline int jbc_try_lock(JarBoxCombatRecorder *r) {
    unsigned expected=0;
    return __atomic_compare_exchange_n(&r->lock,&expected,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED);
}
static inline void jbc_unlock(JarBoxCombatRecorder *r) { __atomic_store_n(&r->lock,0,__ATOMIC_RELEASE); }
static inline int jbc_due(JarBoxCombatRecorder *r,uint64_t ms) {
    return ms && ms>=__atomic_load_n(&r->next_ms,__ATOMIC_RELAXED);
}
static inline int jbc_begin(JarBoxCombatRecorder *r,uint64_t ms) {
    if(!jbc_due(r,ms)||!jbc_try_lock(r))return 0;
    if(!jbc_due(r,ms)){jbc_unlock(r);return 0;}
    __atomic_store_n(&r->next_ms,ms+JBC_PERIOD_MS,__ATOMIC_RELAXED);
    return 1;
}
static inline uint64_t jbc_duration(const JarBoxCombatIncident *i) {
    return i->valid && i->last.ms>=i->before.ms?i->last.ms-i->before.ms:0;
}
static inline void jbc_record_locked(JarBoxCombatRecorder *r,JarBoxCombatRow row) {
    if(r->rows_total) {
        JarBoxCombatRow prev=r->rows[(r->rows_total-1)%JBC_ROWS];
        /* Qualifying quiet interval, NOT a stall diagnosis. Network outage,
         * travel and idle qualify too. Do not span unsampled world pauses. */
        int quiet=row.ms>prev.ms && row.ms-prev.ms<=3*JBC_PERIOD_MS &&
            prev.service>0 && row.service==prev.service && row.world>prev.world;
        if(quiet) {
            if(!r->active.valid)r->active=(JarBoxCombatIncident){.before=prev,.first=row,.valid=1};
            r->active.last=row;
            if(jbc_duration(&r->active)>=jbc_duration(&r->longest))r->longest=r->active;
        } else if(r->active.valid) {
            r->active.next=row;r->active.closed=1;
            if(jbc_duration(&r->active)>=JBC_QUIET_MS) {
                r->incidents[r->incidents_total%JBC_INCIDENTS]=r->active;r->incidents_total++;
            }
            if(jbc_duration(&r->active)>=jbc_duration(&r->longest))r->longest=r->active;
            memset(&r->active,0,sizeof(r->active));
        }
    }
    r->rows[r->rows_total%JBC_ROWS]=row;r->rows_total++;jbc_unlock(r);
}
static inline int jbc_copy(JarBoxCombatRecorder *r,JarBoxCombatRecorder *out) {
    if(!jbc_try_lock(r))return 0;
    memcpy(out,r,sizeof(*out));out->lock=0;jbc_unlock(r);return 1;
}
static inline void jbc_append(char *buf,size_t cap,size_t *used,const char *fmt,...) {
    if(!cap||*used>=cap-1)return;
    va_list ap;va_start(ap,fmt);int n=vsnprintf(buf+*used,cap-*used,fmt,ap);va_end(ap);
    if(n>=0)*used+=(size_t)n>=cap-*used?cap-*used-1:(size_t)n;
}
static inline void jbc_row_text(char *buf,size_t cap,size_t *used,const char *label,const JarBoxCombatRow *p) {
    jbc_append(buf,cap,used,
        "%s,ms=%" PRIu64 ",mode=%d,world=%" PRIu64 ",auto=%" PRIu64
        ",ready=%" PRIu64 ",blocked=%" PRIu64 ",service=%" PRIu64
        ",direct_a=%" PRIu64 ",direct_n=%" PRIu64 ",q=%" PRIu64
        ",e4_blocked=%" PRIu64 ",rx=%" PRIu64 ",tx=%" PRIu64
        ",rx_terminal=%" PRIu64 ",tx_error=%" PRIu64 ",conn_ok=%" PRIu64 ",conn_fail=%" PRIu64
        ",map_stamp=%" PRIu64 ",loading_on=%" PRIu64 ",loading_off=%" PRIu64
        ",fs_stamp=%" PRIu64 ",bang_stamp=%" PRIu64
        ",valid=%u,refs=%u,s6=%d,o=%d,hp=%d,x=%d,y=%d\n",
        label,p->ms,p->mode,p->world,p->auto_calls,p->ready,p->blocked,
        p->service,p->direct_a,p->direct_n,p->q,p->e4_blocked,p->rx,p->tx,
        p->terminal,p->tx_error,p->conn_ok,p->conn_fail,p->map_stamp,p->loading_on,p->loading_off,
        p->fs_stamp,p->bang_stamp,p->valid,p->refs,p->s6,p->o,p->hp,p->x,p->y);
}
static inline void jbc_incident_text(char *buf,size_t cap,size_t *used,const char *label,const JarBoxCombatIncident *p) {
    if(!p->valid)return;
    jbc_append(buf,cap,used,"%s,quiet_ms=%" PRIu64 ",closed=%u\n",label,jbc_duration(p),p->closed);
    jbc_row_text(buf,cap,used,"before",&p->before);jbc_row_text(buf,cap,used,"first",&p->first);
    jbc_row_text(buf,cap,used,"last",&p->last);
    if(p->closed)jbc_row_text(buf,cap,used,"next",&p->next);
}
static inline void jbc_report(const JarBoxCombatRecorder *r,char *buf,size_t cap) {
    if(!cap)return;
    buf[0]=0;size_t used=0;
    jbc_append(buf,cap,&used,"JARBOX_COMBAT_RECORDER v1 period_ms=%u rows_total=%" PRIu64 " incidents_total=%" PRIu64 "\n",JBC_PERIOD_MS,r->rows_total,r->incidents_total);
    jbc_append(buf,cap,&used,"counts cumulative; service=normal return NOT enqueue/ack; quiet=service unchanged while world advances; next=first nonqualifying row, not proven recovery; valid mask s6=1,o=2,hp=4,x=8,y=16,fa=32,ez=64,cs=128,cw=256,ca=512; refs=nonnull mask; stamps=(ms<<16)|value; zero stamp=unobserved; no samples during world pause\n");
    jbc_incident_text(buf,cap,&used,"longest",&r->longest);jbc_incident_text(buf,cap,&used,"active",&r->active);
    uint64_t start=r->incidents_total>JBC_INCIDENTS?r->incidents_total-JBC_INCIDENTS:0;
    for(uint64_t n=start;n<r->incidents_total;n++)jbc_incident_text(buf,cap,&used,"incident",&r->incidents[n%JBC_INCIDENTS]);
    start=r->rows_total>JBC_ROWS?r->rows_total-JBC_ROWS:0;
    for(uint64_t n=start;n<r->rows_total;n++)jbc_row_text(buf,cap,&used,"sample",&r->rows[n%JBC_ROWS]);
    if(used==cap-1 && cap>=16)memcpy(buf+cap-15,"\nTRUNCATED\n",12);
}
#endif
