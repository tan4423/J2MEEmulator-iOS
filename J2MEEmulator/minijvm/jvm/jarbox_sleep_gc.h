#ifndef JARBOX_SLEEP_GC_H
#define JARBOX_SLEEP_GC_H
#include <stdint.h>
#define JARBOX_SLEEP_GC_BUDGET_BYTES INT64_C(3145728)
#define JARBOX_SLEEP_GC_MAX_MS 5000
#define JARBOX_SLEEP_PRESSURE_RECOVERY_MS INT64_C(5000)
/* Reuse existing GC samples and the process warning cooldown. Recovery
 * requires healthy headroom and a safe local heap, not a foreground visit. */
static inline int jarbox_sleep_pressure_next(int requested, int latched,
        int headroom_state, int64_t heap, int64_t threshold,
        int64_t now_ms, int64_t *healthy_since) {
    if (!requested) { *healthy_since=-1; return latched; }
    if (headroom_state != 0) { *healthy_since=-1; return 1; }
    if (!latched) { *healthy_since=-1; return 0; }
    if (heap < 0 || threshold <= 0 || heap >= threshold-threshold/4) {
        *healthy_since=-1; return 1;
    }
    if (*healthy_since < 0 || now_ms < *healthy_since) *healthy_since=now_ms;
    if (now_ms-*healthy_since < JARBOX_SLEEP_PRESSURE_RECOVERY_MS) return 1;
    *healthy_since=-1;
    return 0;
}
/* Use the already sampled Java/native total. No predictor, allocation hook,
 * clock read or additional worker. Budget is a sampled trigger, not a cap. */
static inline int jarbox_sleep_gc_budget_hit(int64_t heap, int64_t after_gc) {
    return after_gc >= 0 && heap >= after_gc &&
        heap - after_gc >= JARBOX_SLEEP_GC_BUDGET_BYTES;
}
static inline int jarbox_sleep_gc_period(int base, int asleep, int64_t heap,
                                        int64_t threshold, int64_t after_gc) {
    if (!asleep || base <= 0 || heap < 0 || threshold <= 0 || after_gc < 0 ||
        heap >= threshold - threshold / 4 ||
        jarbox_sleep_gc_budget_hit(heap, after_gc)) return base;
    return JARBOX_SLEEP_GC_MAX_MS > base ? JARBOX_SLEEP_GC_MAX_MS : base;
}
#endif
