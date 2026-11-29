#include <assert.h>
#include <stdio.h>
#include "jarbox_sleep_gc.h"
int main(void) {
    for(int i=0;i<=100;i++){
        assert(jarbox_sleep_gc_period(500,0,i,100)==500);
        assert(jarbox_sleep_gc_period(500,1,i,100)==(i<25?2000:i<75?1000:500));
    }
    assert(jarbox_sleep_gc_period(500,1,-1,100)==500);
    assert(jarbox_sleep_gc_period(500,1,1,0)==500);
    assert(jarbox_sleep_gc_period(3000,1,1,100)==3000);
    assert(jarbox_sleep_gc_period(500,1,101,100)==500);
    puts("LAB_SLEEP_GC_PRESSURE_POLICY_PASS");
    return 0;
}
