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
enum { JB_ALLOC_INSTANCE, JB_ALLOC_ARRAY, JB_ALLOC_KIND_N };
enum { JB_ALLOC_TYPE_SLOTS=256, JB_ALLOC_NAME_MAX=96, JB_ALLOC_TOP=12 };
typedef struct {
    uint64_t hash,calls,bytes;
    unsigned char name[JB_ALLOC_NAME_MAX];
    int len,kind;
} JBAllocType;
typedef struct {
    uint64_t wall[JB_N],cpu[JB_N],calls[JB_N];
    uint64_t wall0,cpu0,last_wall,last_cpu;
    uint64_t alloc_calls[JB_ALLOC_KIND_N],alloc_bytes[JB_ALLOC_KIND_N],alloc_sampled_calls[JB_ALLOC_KIND_N];
    uint64_t alloc_malloc_wall_ns[JB_ALLOC_KIND_N],alloc_malloc_cpu_ns[JB_ALLOC_KIND_N];
    uint64_t alloc_post_wall_ns[JB_ALLOC_KIND_N],alloc_post_cpu_ns[JB_ALLOC_KIND_N];
    uint64_t gc_cpu_start,gc_cycles_start;
    JBAllocType types[JB_ALLOC_TYPE_SLOTS];
    uint64_t type_unrecorded;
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
typedef struct {int enabled,kind,stage;uint64_t wall0,cpu0;} JBBudgetAllocSample;
static inline JBBudgetAllocSample jb_budget_alloc_sample_begin(int kind,uint64_t bytes) {
    JBStartupBudget *b=&jb_startup_budget;
    if(!b->active||kind<0||kind>=JB_ALLOC_KIND_N)return (JBBudgetAllocSample){0,kind,0,0,0};
    uint64_t call=++b->alloc_calls[kind];b->alloc_bytes[kind]+=bytes;
    if((call-1)%JB_ALLOC_SAMPLE_PERIOD)return (JBBudgetAllocSample){0,kind,0,0,0};
    uint64_t w=jb_budget_now(CLOCK_MONOTONIC),c=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
    if(!w||!c){b->invalid=1;return (JBBudgetAllocSample){0,kind,0,0,0};}
    ++b->alloc_sampled_calls[kind];
    return (JBBudgetAllocSample){1,kind,0,w,c};
}
/* Record class names only from sampled allocations, outside the measured
 * allocator/post-registration intervals. Never retain JVM pointers. */
static inline void jb_budget_alloc_type(JBBudgetAllocSample *s,const unsigned char *name,int len,uint64_t bytes) {
    if(!s->enabled)return;
    JBStartupBudget *b=&jb_startup_budget;
    if(!name||len<=0||len>JB_ALLOC_NAME_MAX){++b->type_unrecorded;return;}
    uint64_t hash=UINT64_C(14695981039346656037);
    for(int i=0;i<len;i++){hash^=name[i];hash*=UINT64_C(1099511628211);}
    hash^=(uint64_t)s->kind;
    for(unsigned j=0;j<JB_ALLOC_TYPE_SLOTS;j++){
        JBAllocType *e=&b->types[(hash+j)&(JB_ALLOC_TYPE_SLOTS-1)];
        if(!e->calls){e->hash=hash;e->kind=s->kind;e->len=len;memcpy(e->name,name,(size_t)len);}
        else if(e->hash!=hash||e->kind!=s->kind||e->len!=len||memcmp(e->name,name,(size_t)len))continue;
        ++e->calls;e->bytes+=bytes;return;
    }
    ++b->type_unrecorded;
}
static inline void jb_budget_alloc_sample_after_malloc(JBBudgetAllocSample *s) {
    if(!s->enabled)return;
    JBStartupBudget *b=&jb_startup_budget;
    uint64_t w=jb_budget_now(CLOCK_MONOTONIC),c=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
    if(!w||!c||w<s->wall0||c<s->cpu0){b->invalid=1;s->enabled=0;return;}
    b->alloc_malloc_wall_ns[s->kind]+=w-s->wall0;
    b->alloc_malloc_cpu_ns[s->kind]+=c-s->cpu0;
    s->wall0=w;s->cpu0=c;s->stage=1;
}
static inline void jb_budget_alloc_sample_leave(JBBudgetAllocSample *s) {
    if(!s->enabled)return;
    JBStartupBudget *b=&jb_startup_budget;
    uint64_t w=jb_budget_now(CLOCK_MONOTONIC),c=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
    if(!w||!c||w<s->wall0||c<s->cpu0){b->invalid=1;return;}
    b->alloc_post_wall_ns[s->kind]+=w-s->wall0;
    b->alloc_post_cpu_ns[s->kind]+=c-s->cpu0;
    s->stage=2;
}
static inline void jb_budget_alloc_finish(JBBudgetAllocSample *s,const unsigned char *name,int len,uint64_t bytes) {
    if(!s->enabled)return;
    jb_budget_alloc_sample_leave(s);
    if(s->stage==2)jb_budget_alloc_type(s,name,len,bytes);
    s->enabled=0;
}
#define JB_ALLOC_SAMPLE_SCOPE(kind,bytes) JBBudgetAllocSample jb_alloc_sample __attribute__((cleanup(jb_budget_alloc_sample_leave)))=jb_budget_alloc_sample_begin(kind,bytes)
#define JB_ALLOC_FINISH(clazz,bytes) do { if(jb_alloc_sample.enabled) { const Utf8String *n=(clazz)->name; jb_budget_alloc_finish(&jb_alloc_sample,n?n->data:NULL,n?n->length:0,bytes); } } while(0)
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
    if(gc_cpu<b->gc_cpu_start||gc_cycles<b->gc_cycles_start)b->invalid=1;
    static const char *names[JB_N]={"other","class_io","class_parse","class_prepare","zip","alloc","image","suspend","sleep","wait","gc_request"};
    fprintf(stderr,"LAB_STARTUP_BUDGET phase=%d valid=%d wall_ns=%llu cpu_ns=%llu\n",phase,
        !b->invalid&&!b->depth&&b->current==JB_OTHER,
        (unsigned long long)(w>=b->wall0?w-b->wall0:0),(unsigned long long)(c>=b->cpu0?c-b->cpu0:0));
    for(int i=0;i<JB_N;i++) {
        uint64_t alloc_calls=b->alloc_calls[JB_ALLOC_INSTANCE]+b->alloc_calls[JB_ALLOC_ARRAY];
        fprintf(stderr,"LAB_STARTUP_BUCKET phase=%d name=%s wall_ns=%llu cpu_ns=%llu calls=%llu\n",phase,names[i],
            (unsigned long long)b->wall[i],(unsigned long long)b->cpu[i],
            (unsigned long long)(i==JB_ALLOC?alloc_calls:b->calls[i]));
    }
    static const char *alloc_names[JB_ALLOC_KIND_N]={"instance","array"};
    for(int k=0;k<JB_ALLOC_KIND_N;k++) {
        uint64_t sm=b->alloc_sampled_calls[k];
        uint64_t emw=sm?b->alloc_malloc_wall_ns[k]*b->alloc_calls[k]/sm:0;
        uint64_t emc=sm?b->alloc_malloc_cpu_ns[k]*b->alloc_calls[k]/sm:0;
        uint64_t epw=sm?b->alloc_post_wall_ns[k]*b->alloc_calls[k]/sm:0;
        uint64_t epc=sm?b->alloc_post_cpu_ns[k]*b->alloc_calls[k]/sm:0;
        fprintf(stderr,"LAB_STARTUP_ALLOC_SAMPLE phase=%d kind=%s period=%llu calls=%llu bytes=%llu sampled_calls=%llu malloc_sample_wall_ns=%llu malloc_sample_cpu_ns=%llu post_sample_wall_ns=%llu post_sample_cpu_ns=%llu estimated_malloc_wall_ns=%llu estimated_malloc_cpu_ns=%llu estimated_post_wall_ns=%llu estimated_post_cpu_ns=%llu\n",
            phase,alloc_names[k],(unsigned long long)JB_ALLOC_SAMPLE_PERIOD,
            (unsigned long long)b->alloc_calls[k],(unsigned long long)b->alloc_bytes[k],(unsigned long long)sm,
            (unsigned long long)b->alloc_malloc_wall_ns[k],(unsigned long long)b->alloc_malloc_cpu_ns[k],
            (unsigned long long)b->alloc_post_wall_ns[k],(unsigned long long)b->alloc_post_cpu_ns[k],
            (unsigned long long)emw,(unsigned long long)emc,(unsigned long long)epw,(unsigned long long)epc);
    }
    /* Top sampled types, with a conserved remainder; bounded output. */
    unsigned char used[JB_ALLOC_TYPE_SLOTS]={0};
    uint64_t shown=0,total=0;
    for(int k=0;k<JB_ALLOC_KIND_N;k++)total+=b->alloc_sampled_calls[k];
    for(int k=0;k<JB_ALLOC_TOP;k++){
        int best=-1;
        for(int j=0;j<JB_ALLOC_TYPE_SLOTS;j++)
            if(!used[j]&&b->types[j].calls&&(best<0||b->types[j].calls>b->types[best].calls))best=j;
        if(best<0)break;
        JBAllocType *e=&b->types[best];used[best]=1;shown+=e->calls;
        fprintf(stderr,"LAB_STARTUP_ALLOC_TYPE phase=%d kind=%s samples=%llu bytes=%llu name_hex=",phase,
                alloc_names[e->kind],(unsigned long long)e->calls,(unsigned long long)e->bytes);
        for(int j=0;j<e->len;j++)fprintf(stderr,"%02x",(unsigned)e->name[j]);
        fputc('\n',stderr);
    }
    fprintf(stderr,"LAB_STARTUP_ALLOC_TYPES phase=%d total=%llu omitted=%llu unrecorded=%llu\n",phase,
            (unsigned long long)total,(unsigned long long)(total-shown),(unsigned long long)b->type_unrecorded);
    fprintf(stderr,"LAB_STARTUP_GC_WORKER phase=%d cpu_ns=%llu cycles=%llu\n",phase,
        (unsigned long long)(gc_cpu>=b->gc_cpu_start?gc_cpu-b->gc_cpu_start:0),
        (unsigned long long)(gc_cycles>=b->gc_cycles_start?gc_cycles-b->gc_cycles_start:0));
}
static inline void jb_budget_clock_calibrate(void) {
    enum { N=4096 };
    uint64_t sw[2]={0},sc[2]={0};
    int valid=1;
    for(int i=0;i<N;i++){
        uint64_t w0=jb_budget_now(CLOCK_MONOTONIC),c0=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
        uint64_t w1=jb_budget_now(CLOCK_MONOTONIC),c1=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
        uint64_t w2=jb_budget_now(CLOCK_MONOTONIC),c2=jb_budget_now(CLOCK_THREAD_CPUTIME_ID);
        if(!w0||!c0||w1<w0||w2<w1||c1<c0||c2<c1){valid=0;break;}
        sw[0]+=w1-w0;sw[1]+=w2-w1;sc[0]+=c1-c0;sc[1]+=c2-c1;
    }
    fprintf(stderr,"LAB_STARTUP_CLOCK_CAL valid=%d n=%d first_wall_ns=%llu first_cpu_ns=%llu second_wall_ns=%llu second_cpu_ns=%llu\n",
            valid,N,(unsigned long long)sw[0],(unsigned long long)sc[0],(unsigned long long)sw[1],(unsigned long long)sc[1]);
}
#define JB_BUDGET_SCOPE(kind) JBBudgetScope jb_budget_scope __attribute__((cleanup(jb_budget_leave)))=jb_budget_enter(kind)
#else
#define JB_BUDGET_SCOPE(kind) ((void)0)
#define JB_ALLOC_SAMPLE_SCOPE(kind,bytes) ((void)0)
#define jb_budget_alloc_sample_after_malloc(sample) ((void)0)
#define JB_ALLOC_FINISH(clazz,bytes) ((void)0)
#endif
#endif
