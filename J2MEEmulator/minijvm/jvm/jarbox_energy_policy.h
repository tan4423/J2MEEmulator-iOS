#ifndef JARBOX_ENERGY_POLICY_H
#define JARBOX_ENERGY_POLICY_H
#include <stdint.h>

/* One state per dedicated native worker, never shared between pthreads.
 * The OS adapter supplies verified get/set operations. No clocks or timers. */
typedef struct {
    int baseline, relative, applied;
    unsigned eligible, changed, verified, disabled, retry;
    uint64_t retry_after_ns;
} JarBoxEnergyWorker;
enum { JBE_APPLIED=1, JBE_RESTORED=2, JBE_ERROR=4, JBE_RESTORE_ERROR=8 };
typedef int (*JarBoxEnergyGet)(int *, int *);
typedef int (*JarBoxEnergySet)(int, int);

/* A compatible 2D park intent owns the energy decision. Canvas acknowledgement
 * only controls display/GC optimizations, not worker scheduling. */
static inline int jbe_should_request(int park_intent, int stopping) {
    // Memory headroom governs collection cadence, not scheduling priority.
    return park_intent && !stopping;
}

/* Transport workers retain normal scheduling through Java packet processing. */
static inline int jbe_network_request(int requested,int network_worker) {
    return requested && !network_worker;
}

/* Only failed workers consult a monotonic clock. Retry at an existing
 * worker checkpoint, not a timer. A missing clock falls back to a bounded
 * checkpoint countdown; no permanent disable on a transient OS error. */
static inline void jbe_note_retry(JarBoxEnergyWorker *w, uint64_t now, int restoring) {
    w->retry_after_ns=now ? now + (restoring ? UINT64_C(1000000000) : UINT64_C(5000000000)) : 0;
    w->retry=16;
}
static inline int jbe_retry_ready(JarBoxEnergyWorker *w, int requested, uint64_t now) {
    if (!w->disabled) return 1;
    if (!w->changed && !requested) return 0;
    if (now && w->retry_after_ns && now<w->retry_after_ns) return 0;
    if (!now && w->retry) { --w->retry; return 0; }
    w->retry=0;
    if (!w->changed) w->disabled=0;
    return 1;
}

static inline unsigned jbe_restore(JarBoxEnergyWorker *w, JarBoxEnergyGet get, JarBoxEnergySet set) {
    int actual=0, relative=0;
    if (!w->changed) return 0;
    if (set(w->baseline,w->relative) || get(&actual,&relative) ||
        actual!=w->baseline || relative!=w->relative) {
        w->disabled=1;
        w->verified=0; /* observed class no longer certain */
        w->retry=16; /* retry at natural checkpoints, never spin */
        return JBE_RESTORE_ERROR;
    }
    w->changed=0;
    w->verified=0;
    w->applied=0;
    w->retry=0;
    return JBE_RESTORED;
}

static inline unsigned jbe_checkpoint(JarBoxEnergyWorker *w, int requested, int utility,
                                      JarBoxEnergyGet get, JarBoxEnergySet set) {
    if (!w->eligible) return 0;
    if (w->changed) {
        if (requested && !w->disabled) {
            if (w->applied==utility) return 0;
            if (set(utility,0)) {
                w->disabled=1;
                w->verified=0;
                w->retry=16;
                return JBE_ERROR;
            }
            w->applied=utility;
            int actual=0, relative=0;
            if (get(&actual,&relative) || actual!=utility || relative!=0) {
                w->disabled=1;
                w->verified=0;
                return JBE_ERROR|jbe_restore(w,get,set);
            }
            w->verified=1;
            return JBE_APPLIED;
        }
        if (w->retry) { --w->retry; return 0; }
        return jbe_restore(w,get,set);
    }
    if (!requested || w->disabled) return 0;
    if (set(utility,0)) {
        w->disabled=1;
        return JBE_ERROR;
    }
    w->changed=1;
    w->applied=utility;
    int actual=0, relative=0;
    if (get(&actual,&relative) || actual!=utility || relative!=0) {
        w->disabled=1;
        return JBE_ERROR|jbe_restore(w,get,set);
    }
    w->verified=1;
    return JBE_APPLIED;
}
#endif
