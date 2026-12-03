#ifndef JARBOX_CLOSE_GC_WAIT_H
#define JARBOX_CLOSE_GC_WAIT_H
/* Owner-local terminal wake. Initialize before publishing the collector;
 * dispose only after GC join (or final DEAD handshake) and lease drain.
 * No normal GC deadline or heap barrier is changed. */
#include <pthread.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>
typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    int ready;
} JBGCIdleWait;
static inline void jb_gc_idle_init(JBGCIdleWait *w) {
    w->ready=0;
    if (pthread_mutex_init(&w->lock,NULL)) return;
#if defined(__APPLE__)
    int rc=pthread_cond_init(&w->cond,NULL);
#else
    pthread_condattr_t attr;
    if (pthread_condattr_init(&attr)) { pthread_mutex_destroy(&w->lock); return; }
    int rc=pthread_condattr_setclock(&attr,CLOCK_MONOTONIC);
    if (!rc) rc=pthread_cond_init(&w->cond,&attr);
    pthread_condattr_destroy(&attr);
#endif
    if (rc) { pthread_mutex_destroy(&w->lock); return; }
    w->ready=1;
}
static inline void jb_gc_idle_dispose(JBGCIdleWait *w) {
    if (!w->ready) return;
    pthread_cond_destroy(&w->cond);
    pthread_mutex_destroy(&w->lock);
    w->ready=0;
}
static inline void jb_gc_idle_signal(JBGCIdleWait *w) {
    if (!w->ready) return;
    pthread_mutex_lock(&w->lock);
    pthread_cond_signal(&w->cond);
    pthread_mutex_unlock(&w->lock);
}
static inline int64_t jb_gc_idle_now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC,&t)) return -1;
    return (int64_t)t.tv_sec*INT64_C(1000000000)+t.tv_nsec;
}
/* Return 1 for normal deadline or terminal STOP; 0 requests old sleep
 * fallback. All status loads match the collector's acquire-load protocol. */
static inline int jb_gc_idle_wait(JBGCIdleWait *w,const uint8_t *status,
                                  uint8_t stop,int64_t ms) {
    if (__atomic_load_n(status,__ATOMIC_ACQUIRE)>=stop) return 1;
    if (!w->ready || ms<0 || ms>INT32_MAX) return 0;
    int64_t now=jb_gc_idle_now();
    if (now<0) return 0;
    int64_t deadline=now+ms*INT64_C(1000000);
    int ok=1;
    pthread_mutex_lock(&w->lock);
    while (__atomic_load_n(status,__ATOMIC_ACQUIRE)<stop) {
        now=jb_gc_idle_now();
        if (now<0) { ok=0; break; }
        int64_t left=deadline-now;
        if (left<=0) break;
#if defined(__APPLE__)
        struct timespec delay={.tv_sec=left/1000000000,.tv_nsec=left%1000000000};
        int rc=pthread_cond_timedwait_relative_np(&w->cond,&w->lock,&delay);
#else
        struct timespec until={.tv_sec=deadline/1000000000,.tv_nsec=deadline%1000000000};
        int rc=pthread_cond_timedwait(&w->cond,&w->lock,&until);
#endif
        if (rc && rc!=ETIMEDOUT) { ok=0; break; }
    }
    pthread_mutex_unlock(&w->lock);
    return ok;
}
#endif
