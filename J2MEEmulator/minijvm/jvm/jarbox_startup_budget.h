#ifndef JARBOX_STARTUP_BUDGET_H
#define JARBOX_STARTUP_BUDGET_H
/* Diagnostic-only, enabled by the desktop MIDlet phase callback on its
 * owning thread. Nested scopes charge only the innermost category. No
 * pointer is retained, no per-event logging, no iOS code generation. */
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
enum { JB_OTHER, JB_CLASS_IO, JB_CLASS_PARSE, JB_CLASS_PREPARE, JB_ZIP,
       JB_ALLOC, JB_IMAGE, JB_SUSPEND, JB_SLEEP, JB_WAIT, JB_GC_REQUEST, JB_N };
typedef struct {
    uint64_t wall[JB_N],cpu[JB_N],calls[JB_N];
    uint64_t wall0,cpu0,last_wall,last_cpu;
    uint64_t alloc_calls,alloc_sampled_calls,alloc_sample_wall_ns,alloc_sample_cpu_ns;
    uint64_t gc_cpu_start,gc_cycles_start;
    int active,current,depth,invalid;
} JBStartupBudget;
extern _Thread_local JBStartupBudget jb_startup_budget;
static inline uint64_t jb_budget_now(clockid_t clock) {
    struct timespec t;
    return clock_gettime(clock,&t)==0 ?
        (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec : 0;
}
static inline void jb_budget_charge(JBStartupBudget *b,uint64_t w,uint64_t c) {
    if(!w||!c||w<b->last_wall||c<b->last_cpu){b->invalid=1;return;}
    b->wall[b->current]+=w-b->last_wall;
    b->cpu[b->current]+=c-b->last_cpu;
    b->last_wall=w;b->last_cpu=c;
}
typedef struct {int enabled,previous;} JBBudgetScope;
static inline JBBudgetScope jb_budget_enter(int kind) {
    JBStartupBudget *b=&jb_startup_budget;
    if(!b->active)return (JBBudgetScope){0,0};
    JBBudgetScope s={1,b->current};
    jb_budget_charge(b,jb_budget_now(CLOCK_MONOTONIC),jb_budget_now(CLOCK_THREAD_CPUTIME_ID));
    b->current=kind;++b->depth;++b->calls[kind];return s;
}
static inline void jb_budget_leave(JBBudgetScope *s) {
    if(!s->enabled)return;
    JBStartupBudget *b=&jb_startup_budget;
    jb_budget_charge(b,jb_budget_now(CLOCK_MONOTONIC),jb_budget_now(CLOCK_THREAD_CPUTIME_ID));
    b->current=s->previous;--b->depth;
}
#define JB_ALLOC_SAMPLE_PERIOD UINT64_C(128)
typedef struct {int enabled;uint64_t wall0,cpu0;} JBBudgetAllocSample;
static inline JBBudgetAllocSample jb_budget_alloc_sample_begin(void) {
    JBStartupBudget *b=&jb_startup_budget;
    if(!b->active)return (JBBudgetAllocSample){0,0,0};
    ++b->alloc_calls;
    if((b->alloc_calls-1)%JB_ALLOC_SAMPLE_PERIOD)return (JBBudgetAllocSample){0,0,0};
    uint64_t w=jb_budget_now(CLOCK_MONOTONIC),c=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
    if(!w||!c){b->invalid=1;return (JBBudgetAllocSample){0,0,0};}
    ++b->alloc_sampled_calls;
    return (JBBudgetAllocSample){1,w,c};
}
static inline void jb_budget_alloc_sample_leave(JBBudgetAllocSample *s) {
    if(!s->enabled)return;
    JBStartupBudget *b=&jb_startup_budget;
    uint64_t w=jb_budget_now(CLOCK_MONOTONIC),c=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
    if(!w||!c||w<s->wall0||c<s->cpu0){b->invalid=1;return;}
    b->alloc_sample_wall_ns+=w-s->wall0;
    b->alloc_sample_cpu_ns+=c-s->cpu0;
}
#define JB_ALLOC_SAMPLE_SCOPE JBBudgetAllocSample jb_alloc_sample __attribute__((cleanup(jb_budget_alloc_sample_leave)))=jb_budget_alloc_sample_begin()
static inline void jb_budget_begin(uint64_t gc_cpu,uint64_t gc_cycles) {
    JBStartupBudget *b=&jb_startup_budget;
    memset(b,0,sizeof *b);b->active=1;b->gc_cpu_start=gc_cpu;b->gc_cycles_start=gc_cycles;
    b->wall0=b->last_wall=jb_budget_now(CLOCK_MONOTONIC);
    b->cpu0=b->last_cpu=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
    if(!b->wall0||!b->cpu0)b->invalid=1;
}
static inline void jb_budget_end(int phase,uint64_t gc_cpu,uint64_t gc_cycles) {
    JBStartupBudget *b=&jb_startup_budget;
    if(!b->active)return;
    uint64_t w=jb_budget_now(CLOCK_MONOTONIC),c=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
    jb_budget_charge(b,w,c);b->active=0;
    static const char *names[JB_N]={"other","class_io","class_parse","class_prepare","zip","alloc","image","suspend","sleep","wait","gc_request"};
    fprintf(stderr,"LAB_STARTUP_BUDGET phase=%d valid=%d wall_ns=%llu cpu_ns=%llu\n",phase,
        !b->invalid&&!b->depth&&b->current==JB_OTHER,
        (unsigned long long)(w>=b->wall0?w-b->wall0:0),(unsigned long long)(c>=b->cpu0?c-b->cpu0:0));
    for(int i=0;i<JB_N;i++)
        fprintf(stderr,"LAB_STARTUP_BUCKET phase=%d name=%s wall_ns=%llu cpu_ns=%llu calls=%llu\n",phase,names[i],
            (unsigned long long)b->wall[i],(unsigned long long)b->cpu[i],
            (unsigned long long)(i==JB_ALLOC?b->alloc_calls:b->calls[i]));
    uint64_t ew=b->alloc_sampled_calls?b->alloc_sample_wall_ns*b->alloc_calls/b->alloc_sampled_calls:0;
    uint64_t ec=b->alloc_sampled_calls?b->alloc_sample_cpu_ns*b->alloc_calls/b->alloc_sampled_calls:0;
    fprintf(stderr,"LAB_STARTUP_ALLOC_SAMPLE phase=%d period=%llu calls=%llu sampled_calls=%llu sample_wall_ns=%llu sample_cpu_ns=%llu estimated_wall_ns=%llu estimated_cpu_ns=%llu\n",
        phase,(unsigned long long)JB_ALLOC_SAMPLE_PERIOD,(unsigned long long)b->alloc_calls,
        (unsigned long long)b->alloc_sampled_calls,(unsigned long long)b->alloc_sample_wall_ns,
        (unsigned long long)b->alloc_sample_cpu_ns,(unsigned long long)ew,(unsigned long long)ec);
    if(gc_cpu<b->gc_cpu_start||gc_cycles<b->gc_cycles_start)b->invalid=1;
    fprintf(stderr,"LAB_STARTUP_GC_WORKER phase=%d cpu_ns=%llu cycles=%llu\n",phase,
        (unsigned long long)(gc_cpu>=b->gc_cpu_start?gc_cpu-b->gc_cpu_start:0),
        (unsigned long long)(gc_cycles>=b->gc_cycles_start?gc_cycles-b->gc_cycles_start:0));
}
#define JB_BUDGET_SCOPE(kind) JBBudgetScope jb_budget_scope __attribute__((cleanup(jb_budget_leave)))=jb_budget_enter(kind)
#else
#define JB_BUDGET_SCOPE(kind) ((void)0)
#define JB_ALLOC_SAMPLE_SCOPE ((void)0)
#endif
#endif
