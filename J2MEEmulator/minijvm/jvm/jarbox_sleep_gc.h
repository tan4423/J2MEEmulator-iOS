#ifndef JARBOX_SLEEP_GC_H
#define JARBOX_SLEEP_GC_H
#include <stdint.h>
/* Only periodic collection cadence changes. Pressure and explicit GC remain
 * authoritative. Inputs include native resource bytes, not just Java heap. */
static inline int jarbox_sleep_gc_period(int base, int asleep, int64_t heap, int64_t threshold) {
    if (!asleep || base <= 0 || heap < 0 || threshold <= 0 ||
        heap >= threshold - threshold / 4) return base;
    int target = heap >= threshold / 4 ? 1000 : 2000;
    return target > base ? target : base;
}
#endif
