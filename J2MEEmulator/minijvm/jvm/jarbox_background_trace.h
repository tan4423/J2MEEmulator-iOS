#ifndef JARBOX_BACKGROUND_TRACE_H
#define JARBOX_BACKGROUND_TRACE_H
#include <stdint.h>
#define JARBOX_GAP_BINS 16

// Diagnostic only, one record per JVM. No worker, timer or Java reference.
// A contended observation is dropped rather than blocking the game thread.
typedef struct {
    int lock, enabled;
    uint64_t start_ns, first_ns, last_ns, max_gap_ns, samples;
    uint64_t interior_max_ns, gap_bins[JARBOX_GAP_BINS];
} JarBoxBackgroundTrace;
typedef struct {
    uint64_t start_ns, end_ns, first_ns, last_ns, max_gap_ns, samples;
    uint64_t interior_max_ns, gap_bins[JARBOX_GAP_BINS];
} JarBoxBackgroundProgress;
static inline int jarbox_background_try_lock(JarBoxBackgroundTrace *t) {
    int expected=0;
    return __atomic_compare_exchange_n(&t->lock,&expected,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED);
}
static inline void jarbox_background_unlock(JarBoxBackgroundTrace *t) {
    __atomic_store_n(&t->lock,0,__ATOMIC_RELEASE);
}
static inline int jarbox_background_enabled(const JarBoxBackgroundTrace *t) {
    return __atomic_load_n(&t->enabled,__ATOMIC_ACQUIRE);
}
static inline int jarbox_background_begin(JarBoxBackgroundTrace *t,uint64_t now) {
    __atomic_store_n(&t->enabled,0,__ATOMIC_RELEASE);
    if (!now || !jarbox_background_try_lock(t)) return 0;
    t->start_ns=now; t->first_ns=0; t->last_ns=0; t->max_gap_ns=0; t->samples=0;
    t->interior_max_ns=0;
    for(unsigned i=0;i<JARBOX_GAP_BINS;i++)t->gap_bins[i]=0;
    __atomic_store_n(&t->enabled,1,__ATOMIC_RELEASE);
    jarbox_background_unlock(t);
    return 1;
}
static inline void jarbox_background_note_interval(JarBoxBackgroundTrace *t,uint64_t now,uint64_t interval) {
    if (!jarbox_background_enabled(t) || !jarbox_background_try_lock(t)) return;
    if (jarbox_background_enabled(t) && now>=t->start_ns &&
        (!t->last_ns || (now>=t->last_ns && now-t->last_ns>=interval))) {
        uint64_t gap=now-(t->last_ns?t->last_ns:t->start_ns);
        if (gap>t->max_gap_ns) t->max_gap_ns=gap;
        if (t->last_ns) {
            static const uint32_t bounds[]={10,20,30,40,50,75,100,150,200,250,350,500,750,1000,2000};
            unsigned i=0;
            while(i<JARBOX_GAP_BINS-1 && gap>(uint64_t)bounds[i]*UINT64_C(1000000))++i;
            ++t->gap_bins[i];
            if(gap>t->interior_max_ns)t->interior_max_ns=gap;
        }
        if (!t->first_ns) t->first_ns=now;
        t->last_ns=now; ++t->samples;
    }
    jarbox_background_unlock(t);
}
static inline void jarbox_background_note(JarBoxBackgroundTrace *t,uint64_t now) {
    jarbox_background_note_interval(t,now,UINT64_C(1000000000));
}
static inline int jarbox_background_end(JarBoxBackgroundTrace *t,uint64_t now,JarBoxBackgroundProgress *out) {
    int was=__atomic_exchange_n(&t->enabled,0,__ATOMIC_ACQ_REL);
    if (!was || !jarbox_background_try_lock(t)) return 0;
    int valid=now>=t->start_ns && now>=t->last_ns;
    if (valid) {
        uint64_t tail=now-(t->last_ns?t->last_ns:t->start_ns);
        *out=(JarBoxBackgroundProgress){.start_ns=t->start_ns,.end_ns=now,
            .first_ns=t->first_ns,.last_ns=t->last_ns,
            .max_gap_ns=tail>t->max_gap_ns?tail:t->max_gap_ns,.samples=t->samples,
            .interior_max_ns=t->interior_max_ns};
        for(unsigned i=0;i<JARBOX_GAP_BINS;i++)out->gap_bins[i]=t->gap_bins[i];
    }
    jarbox_background_unlock(t);
    return valid;
}
#endif
