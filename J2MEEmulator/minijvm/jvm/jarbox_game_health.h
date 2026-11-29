#ifndef JARBOX_GAME_HEALTH_H
#define JARBOX_GAME_HEALTH_H
#include <stdint.h>
#include <string.h>
/* Observations only. Roles are class metadata, not authorization to alter
 * game code. Exact archive profile is checked per owner before counting. */
enum { JBH_WORLD=1, JBH_AUTO_CALLER=2, JBH_SCREEN_CALLER=3,
       JBH_CHARACTER=4, JBH_QUEUE=5 };
typedef struct {
    unsigned profile;
    uint64_t world_ticks, screen_updates, auto_calls, character_updates, queue_calls;
    uint64_t rx_ops, tx_ops, rx_bytes, tx_bytes;
    uint64_t rx_end_or_error, tx_error, connects_ok, connects_failed;
} JarBoxGameHealth;
static inline unsigned jbh_role(const char *cl,const char *name,const char *desc) {
    if (!cl||!name||!desc) return 0;
    unsigned profile=0, role=0;
    if (!strcmp(desc,"()V")) {
        if (!strcmp(cl,"Class_hac")&&!strcmp(name,"a")) { profile=2;role=JBH_WORLD; }
        else if (!strcmp(cl,"Class_hpa")&&!strcmp(name,"run")) { profile=2;role=JBH_AUTO_CALLER; }
        else if (!strcmp(cl,"Class_hxb")&&!strcmp(name,"run")) { profile=2;role=JBH_SCREEN_CALLER; }
        else if (!strcmp(cl,"Class_hda")&&!strcmp(name,"n1")) { profile=2;role=JBH_CHARACTER; }
        else if (!strcmp(cl,"bp")&&!strcmp(name,"J")) { profile=1;role=JBH_CHARACTER; }
        else if (!strcmp(cl,"Class_bb")&&!strcmp(name,"al")) { profile=3;role=JBH_CHARACTER; }
        else if (!strcmp(cl,"Q")&&!strcmp(name,"aZ")) { profile=4;role=JBH_CHARACTER; }
    } else {
        if (!strcmp(cl,"Class_hhh")&&!strcmp(name,"a")&&!strcmp(desc,"(LClass_bk;)V")) profile=2;
        else if (!strcmp(cl,"dh")&&!strcmp(name,"a")&&!strcmp(desc,"(Lce;)V")) profile=1;
        else if (!strcmp(cl,"Class_fq")&&!strcmp(name,"a")&&!strcmp(desc,"(LClass_bo;)V")) profile=3;
        else if (!strcmp(cl,"dv")&&!strcmp(name,"X")&&!strcmp(desc,"(Lcj;)V")) profile=4;
        if (profile) role=JBH_QUEUE;
    }
    return (profile<<4)|role;
}
static inline unsigned jbh_owned_role(const JarBoxGameHealth *h,unsigned tag) {
    return tag && h->profile==(tag>>4) ? tag&15u : 0;
}
static inline unsigned jbh_call_role(const JarBoxGameHealth *h,unsigned caller,unsigned pc) {
    unsigned role=jbh_owned_role(h,caller);
    if (role==JBH_AUTO_CALLER && pc==550) return JBH_AUTO_CALLER;
    if (role==JBH_SCREEN_CALLER && pc==226) return JBH_SCREEN_CALLER;
    return 0;
}
static inline void jbh_note(JarBoxGameHealth *h,unsigned role) {
    uint64_t *counter=NULL;
    switch(role) {
        case JBH_WORLD:counter=&h->world_ticks;break;
        case JBH_AUTO_CALLER:counter=&h->auto_calls;break;
        case JBH_SCREEN_CALLER:counter=&h->screen_updates;break;
        case JBH_CHARACTER:counter=&h->character_updates;break;
        case JBH_QUEUE:counter=&h->queue_calls;break;
    }
    if(counter)__atomic_fetch_add(counter,1,__ATOMIC_RELAXED);
}
static inline void jbh_io(JarBoxGameHealth *h,int rx,int bytes) {
    if(bytes<=0) {
        if(bytes<0)__atomic_fetch_add(rx?&h->rx_end_or_error:&h->tx_error,1,__ATOMIC_RELAXED);
        return;
    }
    __atomic_fetch_add(rx?&h->rx_ops:&h->tx_ops,1,__ATOMIC_RELAXED);
    __atomic_fetch_add(rx?&h->rx_bytes:&h->tx_bytes,(uint64_t)bytes,__ATOMIC_RELAXED);
}
static inline void jbh_connect(JarBoxGameHealth *h,int result) {
    __atomic_fetch_add(result==0?&h->connects_ok:&h->connects_failed,1,__ATOMIC_RELAXED);
}
#define JBH_FIELDS(X) X(world_ticks) X(screen_updates) X(auto_calls) X(character_updates) X(queue_calls) X(rx_ops) X(tx_ops) X(rx_bytes) X(tx_bytes) X(rx_end_or_error) X(tx_error) X(connects_ok) X(connects_failed)
static inline JarBoxGameHealth jbh_snapshot(const JarBoxGameHealth *h) {
    JarBoxGameHealth p={0};p.profile=h->profile;
#define JBH_LOAD(field) p.field=__atomic_load_n(&h->field,__ATOMIC_RELAXED);
    JBH_FIELDS(JBH_LOAD)
#undef JBH_LOAD
    return p;
}
static inline JarBoxGameHealth jbh_delta(JarBoxGameHealth a,JarBoxGameHealth b) {
    JarBoxGameHealth p={0};if(a.profile!=b.profile)return p;
    p.profile=b.profile;
#define JBH_DELTA(field) p.field=b.field>=a.field?b.field-a.field:0;
    JBH_FIELDS(JBH_DELTA)
#undef JBH_DELTA
    return p;
}
#undef JBH_FIELDS
#endif
