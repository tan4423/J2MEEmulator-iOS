#include <assert.h>
#include <stdio.h>
#include "jarbox_sleep_gc.h"
int main(void) {
    const int64_t b=JARBOX_SLEEP_GC_BUDGET_BYTES, after=8*INT64_C(1048576), threshold=90*INT64_C(1048576);
    assert(jarbox_sleep_gc_period(500,0,after,threshold,after)==500);
    assert(jarbox_sleep_gc_period(500,1,after,threshold,after)==5000);
    assert(jarbox_sleep_gc_period(500,1,after+b-1,threshold,after)==5000);
    assert(jarbox_sleep_gc_period(500,1,after+b,threshold,after)==500);
    assert(jarbox_sleep_gc_period(500,1,after-1,threshold,after)==5000);
    assert(jarbox_sleep_gc_period(500,1,threshold-threshold/4,threshold,threshold-threshold/4)==500);
    assert(jarbox_sleep_gc_period(500,1,-1,threshold,after)==500);
    assert(jarbox_sleep_gc_period(500,1,after,0,after)==500);
    assert(jarbox_sleep_gc_period(500,1,after,threshold,-1)==500);
    assert(jarbox_sleep_gc_period(6000,1,after,threshold,after)==6000);
    assert(!jarbox_sleep_gc_budget_hit(after+b,-1));
    puts("LAB_SLEEP_GC_PRESSURE_POLICY_PASS");
    return 0;
}
