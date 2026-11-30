#ifndef JARBOX_GAME_HEALTH_H
#define JARBOX_GAME_HEALTH_H
#include <stdint.h>
#include <string.h>
#include <time.h>
/* Observations only. Roles are class metadata, not authorization to alter
 * game code. Exact archive profile is checked per owner before counting. */
enum { JBH_WORLD=1, JBH_AUTO_CALLER=2, JBH_SCREEN_CALLER=3,
       JBH_CHARACTER=4, JBH_QUEUE=5, JBH_ROUTE=6, JBH_MAP_WAIT=7, JBH_STONE_SUBMIT=8, JBH_STONE_REPLY=9, JBH_COMBAT_SERVICE=10, JBH_COMBAT_AUTO_A=11, JBH_COMBAT_AUTO_N=12 };
/* Fixed per-owner ledger: last packs monotonic ms and signed 16-bit value.
 * Counts and latest timestamps are independent atomic observations. */
typedef struct { uint64_t count,last; } JarBoxHealthEvent;
/* Native latency distribution, disjoint inclusive upper bounds in us.
 * Last bucket is >50ms. No hot-path file writes, allocations, or locks. */
#define JBH_LATENCY_BUCKETS 16
typedef struct { uint64_t bins[JBH_LATENCY_BUCKETS]; } JarBoxLatencyHistogram;
#define JBH_LATENCIES(X) X(rx_resume_latency) X(tx_native_latency) X(gc_gate_latency)
static inline uint64_t jbh_now_ns(void) {
#if defined(__APPLE__) && defined(CLOCK_MONOTONIC_RAW)
    return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)==0)
        return (uint64_t)ts.tv_sec*UINT64_C(1000000000)+(uint64_t)ts.tv_nsec;
#endif
    return 0;
}
static inline void jbh_latency(JarBoxLatencyHistogram *h,uint64_t end,uint64_t start) {
    static const uint32_t limits[JBH_LATENCY_BUCKETS-1]={1,2,5,10,20,50,100,250,500,1000,2000,5000,10000,20000,50000};
    if(!start||end<start)return;
    uint64_t elapsed=end-start;
    unsigned i=0;
    while(i<JBH_LATENCY_BUCKETS-1&&elapsed>(uint64_t)limits[i]*1000)i++;
    __atomic_fetch_add(&h->bins[i],1,__ATOMIC_RELAXED);
}
#define JBH_EVENTS(X) X(stone_s0) X(stone_s1) X(stone_s2) X(stone_s3) X(stone_ready_flag) X(auto_mode) X(map_id) X(route_on) X(route_off) X(map_loading_on) X(map_loading_off) X(route_begin) X(route_ok) X(route_fail) X(route_exception) X(map_wait_begin) X(map_wait_end) X(stone_submit_begin) X(stone_submit_end) X(stone_reply_begin) X(stone_reply_ok) X(stone_reply_fail) X(stone_reply_exception) X(rx_timeout) X(rx_terminal) X(tx_terminal) X(connect_failure) X(rx_wait_long) X(rx_resume_ms) X(gc_gate_ms) X(auto_gate_ready) X(auto_gate_blocked) X(auto_gate_exception) X(auto_strategy_exception) X(skill_q_return) X(skill_q_exception) X(combat_service_return) X(combat_service_exception) X(combat_auto_a) X(combat_auto_n) X(combat_direct_exception) X(combat_e4_ready) X(combat_e4_blocked) X(combat_e4_exception) X(combat_fs) X(combat_bang)
typedef struct {
    unsigned profile, exact_nick;
    uint64_t world_ticks, screen_updates, auto_calls, character_updates, queue_calls;
    uint64_t rx_ops, tx_ops, rx_bytes, tx_bytes;
    uint64_t rx_end_or_error, tx_error, connects_ok, connects_failed;
#define JBH_DECLARE(name) JarBoxHealthEvent name;
    JBH_EVENTS(JBH_DECLARE)
#undef JBH_DECLARE
#define JBH_HIST_DECLARE(name) JarBoxLatencyHistogram name;
    JBH_LATENCIES(JBH_HIST_DECLARE)
#undef JBH_HIST_DECLARE
} JarBoxGameHealth;
static inline unsigned jbh_exact_nick(const unsigned char digest[32]) {
    static const unsigned char expected[32]={0x11,0xb1,0xd4,0xc1,0x1f,0x90,0x82,0xb9,0xd0,0x7b,0xc7,0xbd,0x92,0xa9,0xad,0x3a,0xba,0xd4,0x07,0x64,0x85,0x3e,0x23,0x68,0x6c,0xc8,0x66,0x86,0x86,0x9c,0x96,0x6c};
    return digest && !memcmp(digest,expected,32);
}
static inline void jbh_mark(JarBoxHealthEvent *e,uint64_t ms,int value) {
    if(!ms || ms>(UINT64_MAX>>16))return;
    if(value>32767)value=32767;
    if(value< -32768)value=-32768;
    uint64_t stamp=(ms<<16)|(uint16_t)value;
    uint64_t prev=__atomic_load_n(&e->last,__ATOMIC_RELAXED);
    while ((prev>>16)<=ms &&
           !__atomic_compare_exchange_n(&e->last,&prev,stamp,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED)) {}
    __atomic_fetch_add(&e->count,1,__ATOMIC_RELAXED);
}
/* Only completed delays >=1ms enter the bounded ledger. Values are
 * elapsed milliseconds; no per-event file I/O or new worker. */
static inline void jbh_delay(JarBoxHealthEvent *e,uint64_t end_ns,uint64_t start_ns) {
    if(!start_ns || end_ns<start_ns)return;
    uint64_t ms=(end_ns-start_ns)/1000000;
    if(ms)jbh_mark(e,end_ns/1000000,(int)(ms>32767?32767:ms));
}
enum { JBH_F_STONE=1, JBH_F_STONE_FLAG, JBH_F_AUTO, JBH_F_MAP, JBH_F_ROUTE, JBH_F_LOADING, JBH_F_FS, JBH_F_BANG };
static inline unsigned jbh_field_role(const char *cl,const char *n,const char *d) {
    if(!cl||!n||!d)return 0;
    if(!strcmp(cl,"Class_hpa")&&!strcmp(d,"Z")) {
        if(!strcmp(n,"a5"))return JBH_F_FS;
        if(!strcmp(n,"c5"))return JBH_F_BANG;
    }
    if(!strcmp(cl,"Class_hbd")) {
        if(!strcmp(n,"s")&&!strcmp(d,"I"))return JBH_F_STONE;
        if(!strcmp(n,"r")&&!strcmp(d,"Z"))return JBH_F_STONE_FLAG;
    }
    if(!strcmp(cl,"Class_hpi")&&!strcmp(n,"z2")&&!strcmp(d,"I"))return JBH_F_AUTO;
    if(!strcmp(cl,"Class_hii")) {
        if(!strcmp(n,"o4")&&!strcmp(d,"S"))return JBH_F_MAP;
        if(!strcmp(n,"r1")&&!strcmp(d,"Z"))return JBH_F_ROUTE;
    }
    if(!strcmp(cl,"Class_hxb")&&!strcmp(n,"t4")&&!strcmp(d,"Z"))return JBH_F_LOADING;
    return 0;
}
static inline void jbh_field_note(JarBoxGameHealth *h,unsigned role,int value,uint64_t ms,int pc) {
    if(!h->exact_nick)return;
    JarBoxHealthEvent *e=NULL;int data=value;
    switch(role) {
        case JBH_F_STONE:
            switch(value) {
                case 0:e=&h->stone_s0;break;case 1:e=&h->stone_s1;break;
                case 2:e=&h->stone_s2;break;case 3:e=&h->stone_s3;break;
            }
            data=pc;break;
        case JBH_F_STONE_FLAG:e=&h->stone_ready_flag;break;
        case JBH_F_AUTO:e=&h->auto_mode;break;
        case JBH_F_MAP:e=&h->map_id;break;
        case JBH_F_ROUTE:e=value?&h->route_on:&h->route_off;data=pc;break;
        case JBH_F_LOADING:e=value?&h->map_loading_on:&h->map_loading_off;data=pc;break;
        case JBH_F_FS:e=&h->combat_fs;break;
        case JBH_F_BANG:e=&h->combat_bang;break;
    }
    if(e)jbh_mark(e,ms,data);
}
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
    if(!role) {
        if(!strcmp(cl,"Class_hgh")&&!strcmp(name,"a")&&!strcmp(desc,"(LClass_hjf;LClass_hjf;I)V"))role=JBH_COMBAT_SERVICE;
        else if(!strcmp(cl,"Class_hf")&&!strcmp(name,"a")&&!strcmp(desc,"(IIZ)V"))role=JBH_COMBAT_AUTO_A;
        else if(!strcmp(cl,"Class_hf")&&!strcmp(name,"n")&&!strcmp(desc,"()V"))role=JBH_COMBAT_AUTO_N;
        else if(!strcmp(cl,"Class_hii")&&!strcmp(name,"k4")&&!strcmp(desc,"(I)Z"))role=JBH_ROUTE;
        else if(!strcmp(cl,"Class_hnf")&&!strcmp(name,"c")&&!strcmp(desc,"(I)V"))role=JBH_MAP_WAIT;
        else if(!strcmp(cl,"Class_hbd")&&!strcmp(name,"o")&&!strcmp(desc,"([LClass_hzb;)Z"))role=JBH_STONE_SUBMIT;
        else if(!strcmp(cl,"Class_hbd")&&!strcmp(name,"h")&&!strcmp(desc,"(LClass_bk;)Z"))role=JBH_STONE_REPLY;
        if(role)profile=2;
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
/* Verified Nick t5 original caller sites only. Values are observed returns,
 * not attack acknowledgements. Exceptions are counted separately. */
static inline void jbh_nick_call_observe(JarBoxGameHealth *h,unsigned tag,unsigned pc,
                                        int normal,int boolean_result,uint64_t ms) {
    if(!h->exact_nick || h->profile!=2)return;
    unsigned role=jbh_owned_role(h,tag);
    JarBoxHealthEvent *event=NULL;
    int value=-1;
    if(role==JBH_AUTO_CALLER && pc==13) {
        if(!normal)event=&h->auto_gate_exception;
        else if(boolean_result==0) {event=&h->auto_gate_blocked;value=0;}
        else if(boolean_result==1) {event=&h->auto_gate_ready;value=1;}
    } else if(role==JBH_AUTO_CALLER && pc==550 && !normal) {
        event=&h->auto_strategy_exception;
    } else if(role==JBH_CHARACTER && pc==364) {
        event=normal?&h->skill_q_return:&h->skill_q_exception;
        value=normal?0:-1;
    }
    if(event)jbh_mark(event,ms,value);
}
static inline void jbh_combat_call(JarBoxGameHealth *h,unsigned kind,unsigned pc,int normal,int result,uint64_t ms) {
    if(!h->exact_nick || h->profile!=2)return;
    JarBoxHealthEvent *e=NULL;
    if((kind==JBH_COMBAT_AUTO_A&&pc==2266)||(kind==JBH_COMBAT_AUTO_N&&pc==2793))
        e=normal?(kind==JBH_COMBAT_AUTO_A?&h->combat_auto_a:&h->combat_auto_n):&h->combat_direct_exception;
    else if(kind==JBH_COMBAT_AUTO_A&&pc==2209)
        e=!normal?&h->combat_e4_exception:result==0?&h->combat_e4_blocked:result==1?&h->combat_e4_ready:NULL;
    if(e)jbh_mark(e,ms,normal?result:-1);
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
    JarBoxGameHealth p={0};p.profile=h->profile;p.exact_nick=h->exact_nick;
#define JBH_LOAD(field) p.field=__atomic_load_n(&h->field,__ATOMIC_RELAXED);
    JBH_FIELDS(JBH_LOAD)
#undef JBH_LOAD
#define JBH_EVENT_LOAD(name) p.name.count=__atomic_load_n(&h->name.count,__ATOMIC_RELAXED);p.name.last=__atomic_load_n(&h->name.last,__ATOMIC_RELAXED);
    JBH_EVENTS(JBH_EVENT_LOAD)
#undef JBH_EVENT_LOAD
#define JBH_HIST_LOAD(name) for(unsigned i=0;i<JBH_LATENCY_BUCKETS;i++)p.name.bins[i]=__atomic_load_n(&h->name.bins[i],__ATOMIC_RELAXED);
    JBH_LATENCIES(JBH_HIST_LOAD)
#undef JBH_HIST_LOAD
    return p;
}
static inline JarBoxGameHealth jbh_delta(JarBoxGameHealth a,JarBoxGameHealth b) {
    JarBoxGameHealth p={0};if(a.profile!=b.profile)return p;
    p.profile=b.profile;p.exact_nick=b.exact_nick;
#define JBH_DELTA(field) p.field=b.field>=a.field?b.field-a.field:0;
    JBH_FIELDS(JBH_DELTA)
#undef JBH_DELTA
#define JBH_EVENT_DELTA(name) p.name.count=b.name.count>=a.name.count?b.name.count-a.name.count:0; p.name.last=p.name.count?b.name.last:0;
    JBH_EVENTS(JBH_EVENT_DELTA)
#undef JBH_EVENT_DELTA
#define JBH_HIST_DELTA(name) for(unsigned i=0;i<JBH_LATENCY_BUCKETS;i++)p.name.bins[i]=b.name.bins[i]>=a.name.bins[i]?b.name.bins[i]-a.name.bins[i]:0;
    JBH_LATENCIES(JBH_HIST_DELTA)
#undef JBH_HIST_DELTA
    return p;
}
#undef JBH_FIELDS
#undef JBH_EVENTS
#undef JBH_LATENCIES
#endif
