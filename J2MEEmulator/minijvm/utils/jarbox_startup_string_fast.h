#ifndef JARBOX_STARTUP_STRING_FAST_H
#define JARBOX_STARTUP_STRING_FAST_H
/* Lab-only A/B candidate. Production still executes the original path. */
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
#include <stdlib.h>
#include <string.h>
static inline int jarbox_startup_string_fast(void) {
    static _Thread_local int enabled=-1;
    if(enabled<0) {
        const char *mode=getenv("JARBOX_LAB_STRING_FAST");
        enabled=mode&&!strcmp(mode,"1");
    }
    return enabled;
}
#endif
#endif
