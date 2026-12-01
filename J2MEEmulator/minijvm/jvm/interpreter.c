#include "jvm.h"
#include "jvm_util.h"
#include "jit.h"
#include "garbage.h"
#include "jarbox_int_leaf.h"
#include "jarbox_decoded_int.h"
#include "jarbox_array_index.h"
#include "jarbox_java_integer.h"
#if __JVM_OS_IOS__
#include <time.h>
#endif

#if defined(JARBOX_HOST_GLYPH_LOOP_TEST) || (defined(JARBOX_RECONSTRUCT_EXPERIMENT) && JARBOX_RECONSTRUCT_EXPERIMENT)
#include "jarbox_glyph_vm.h"
#endif
#if defined(JARBOX_HOST_GLYPH_LOOP_TEST)
#if __JVM_OS_IOS__ || defined(TREO_IOS_GAME_JIT)
#error Glyph fixture is not a device admission policy
#endif
static FieldInfo *jbg_fixture_field(Instance *o,const char *name,const char *desc,size_t bytes,int ref){
    if(!o||!o->mb.clazz||!jbg_obj(o,o->mb.clazz))return NULL;
    JClass *cl=o->mb.clazz;
    for(int i=0;i<cl->fieldPool.field_used;i++){
        FieldInfo *f=cl->fieldPool.field+i;
        if(f->name&&f->descriptor&&utf8_equals_c(f->name,name)&&utf8_equals_c(f->descriptor,desc)&&
           jbg_layout(f,cl,bytes,ref))return f;
    }
    return NULL;
}
static int jbg_fixture_closed(Instance *sink){
    if(!jbg_named(sink,"GlyphLoopMain$Sink"))return 0;
    FieldInfo *f=jbg_fixture_field(sink,"closed","Z",1,0);
    return f&&sink->obj_fields[f->offset_instance]!=0;
}
/* Both fixture owners use the same closed leaf as the live Graphics
 * interception: no Java sink frame, no scratch writes past wrapper slots. */
static int jbg_fixture_sink_return(MethodInfo *m,Runtime *r){
    if(!r||!r->jvm||!r->stack||!r->thrd_info||r->thrd_info->is_stop||
       r->thrd_info->suspend_count||r->jvm->jdwp_enable||m->breakpoint||
       m->is_sync||m->is_native||m->is_static||m->para_slots!=10||m->return_slots||
       !utf8_equals_c(m->_this_class->name,"GlyphLoopMain$Sink")||
       !utf8_equals_c(m->name,"region")||
       !utf8_equals_c(m->descriptor,"(Ljava/lang/Object;IIIIIIII)V")||
       stack_size(r->stack)<10)return 0;
    StackEntry *args=r->stack->sp-10;
    if(!jbg_fixture_closed(args[0].rvalue))return 0;
    r->stack->sp=args;return 1;
}
static unsigned jbg_fixture_kind(MethodInfo *m,CodeAttribute *ca){
    unsigned kind=ca->code_length==154?1:ca->code_length==254?2:0;
    if(!kind||m->is_static||m->is_native||m->is_sync||m->breakpoint||
       m->return_slots||m->para_slots!=5+kind||ca->max_locals!=7+kind||
       ca->max_stack!=10||ca->exception_table_length||
       !utf8_equals_c(m->_this_class->name,"GlyphLoopMain$Font")||
       !utf8_equals_c(m->name,"draw")||
       !utf8_equals_c(m->descriptor,kind==1?"(LGlyphLoopMain$Wrapper;Ljava/lang/String;III)V":
         "(LGlyphLoopMain$Wrapper;Ljava/lang/String;IIILGlyphLoopMain$Font;)V"))return 0;
    return kind;
}
static Instance *jbg_fixture_guard(Runtime *r,unsigned kind,JbgProof *proof){
    Instance *w=r->localvar[1].rvalue;
    if(!jbg_named(w,"GlyphLoopMain$Wrapper")){jbg_host_note(r,6);return NULL;}
    FieldInfo *f=jbg_fixture_field(w,"sink","LGlyphLoopMain$Sink;",sizeof(Instance *),1);
    Instance *g=f?jbg_ref(w,f):NULL;
    if(!jbg_fixture_closed(g)){jbg_host_note(r,7);return NULL;}
    MethodInfo *draw=jbg_virtual(r,r->method,kind==1?126:129,w,"draw","(Ljava/lang/Object;IIIIIIII)V");
    if(!draw||draw->is_native||!draw->converted_code||
       draw->converted_code->max_locals!=10||draw->converted_code->max_stack!=10){
        jbg_host_note(r,8);return NULL;
    }
    if(!jbg_vm_preflight(r,kind,"Ljava/lang/Object;",proof))return NULL;
    jbg_host_note(r,9);
    return g;
}
typedef struct {unsigned end;uint64_t gc_epoch;StackEntry slots[22];} JbgShadow;
#endif


#if defined(JARBOX_HOST_RENDER_ISLAND_TEST)
#if __JVM_OS_IOS__ || defined(TREO_IOS_GAME_JIT)
#error Fixture sink is not an iOS admission policy
#endif
#include "jarbox_render_island.h"
static ConstantItem *jri_item(JClass *cl,unsigned ix){
    return cl&&cl->constant_item_ptr&&ix&&ix<(unsigned)cl->constant_item_count?
           class_get_constant_item(cl,ix):NULL;
}
static unsigned jri_fixture_cp(void *ctx,unsigned raw,unsigned ix){
    ConstantItem *item=jri_item(ctx,ix);
    if(!item)return 0;
    if(raw==0xb2&&item->tag==CONSTANT_FIELD_REF){
        ConstantFieldRef *f=(ConstantFieldRef *)item;
        if(f->descriptor&&utf8_equals_c(f->descriptor,"I"))return 1;
    }
    if(raw==0xb6&&item->tag==CONSTANT_METHOD_REF){
        ConstantMethodRef *m=(ConstantMethodRef *)item;
        if(m->clsName&&m->name&&m->descriptor&&
           utf8_equals_c(m->clsName,"RenderIslandMain$Sink")&&utf8_equals_c(m->name,"draw")&&
           utf8_equals_c(m->descriptor,"(IIII)V"))return jri_shape(5,1);
    }
    return 0;
}
static const JriPlan *jri_fixture_plan(Runtime *r,MethodInfo *m,CodeAttribute *ca){
    if(!r->jvm->host_render_island_enabled||r->jvm->jdwp_enable||m->breakpoint||
       r->thrd_info->is_stop||r->thrd_info->suspend_count||
       !utf8_equals_c(m->_this_class->name,"RenderIslandMain")||
       ca->code_length<5||ca->code_length>JBI_MAX_CODE||!ca->bytecode_for_jit||
       ca->exception_table_length>JBI_MAX_HANDLERS)return NULL;
    unsigned state=__atomic_load_n(&ca->render_island_state,__ATOMIC_ACQUIRE);
    if(state==2)return ca->render_island_plan;
    if(state||!__atomic_compare_exchange_n(&ca->render_island_state,&state,1,0,
                                         __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))return NULL;
    JbiHandler handlers[JBI_MAX_HANDLERS];
    for(unsigned i=0;i<ca->exception_table_length;i++){
        ExceptionTable *h=ca->exception_table+i;
        handlers[i]=(JbiHandler){h->start_pc,h->end_pc,h->handler_pc};
    }
    JriPlan *p=jri_build(ca->bytecode_for_jit,ca->code_length,ca->max_locals,ca->max_stack,
                        handlers,ca->exception_table_length,0,jri_fixture_cp,m->_this_class);
    ca->render_island_plan=p;
    __atomic_store_n(&ca->render_island_state,p?2:3,__ATOMIC_RELEASE);
    return p;
}
static inline MethodInfo *jarbox_virtual_lookup(MiniJVM *,ConstantMethodRef *,Instance *);
static int jri_fixture_sink_closed(Runtime *r,ConstantMethodRef *mr,Instance *obj,MethodInfo *resolved){
    JClass *cl=r->method->_this_class;
    if(!obj||obj->mb.type!=MEM_TYPE_INS||!obj->mb.clazz||!obj->obj_fields)return 0;
    JClass *sc=obj->mb.clazz;
    if(sc->status!=CLASS_STATUS_CLINITED||sc->jloader!=cl->jloader||
       !(sc->cff.access_flags&ACC_FINAL)||!utf8_equals_c(sc->name,"RenderIslandMain$Sink"))return 0;
    if(!mr||!mr->clsName||!mr->name||!mr->descriptor||
       !utf8_equals_c(mr->clsName,"RenderIslandMain$Sink")||
       !utf8_equals_c(mr->name,"draw")||!utf8_equals_c(mr->descriptor,"(IIII)V"))return 0;
    MethodInfo *target=jarbox_virtual_lookup(r->jvm,mr,obj);
    if(!target||(resolved&&resolved!=target)||target->_this_class!=sc||
       target->is_sync||target->is_native||target->is_static||target->breakpoint||
       !target->converted_code||target->para_slots!=5||target->return_slots||
       target->converted_code->max_locals!=5)return 0;
    /* Trusted fixture: scope owned by the invoking Java thread; no mutable
     * owner state is shared. Only its deliberately effect-free draw branch. */
    for(int i=0;i<sc->fieldPool.field_used;i++){
        FieldInfo *f=sc->fieldPool.field+i;
        if(f->name&&f->descriptor&&utf8_equals_c(f->name,"closed")&&
           utf8_equals_c(f->descriptor,"Z")&&!(f->access_flags&ACC_STATIC)&&
           !f->isvolatile&&f->datatype_bytes==1&&
           (size_t)f->offset_instance<(size_t)sc->field_instance_len)
            return obj->obj_fields[f->offset_instance]!=0;
    }
    return 0;
}
static int jri_fixture_guard(Runtime *r,const JriIsland *s,StackEntry *locals){
    JClass *cl=r->method->_this_class;
    ConstantItem *item=jri_item(cl,s->cp);
    if(!item||item->tag!=CONSTANT_METHOD_REF||!jri_fixture_cp(cl,0xb6,s->cp)||
       !jri_fixture_sink_closed(r,(ConstantMethodRef *)item,locals[s->receiver].rvalue,NULL))return 0;
    /* No resolver or class init in a guard. All candidate static reads
     * must already be naturally linked and nonvolatile. */
    for(unsigned i=0;i<s->nreads;i++){
        ConstantItem *ci=jri_item(cl,s->reads[i]);
        if(!ci||ci->tag!=CONSTANT_FIELD_REF)return 0;
        ConstantFieldRef *ref=(ConstantFieldRef *)ci;FieldInfo *f=ref->fieldInfo;
        if(!f||!f->_this_class||f->isvolatile||f->isrefer||
           !(f->access_flags&ACC_STATIC)||(f->access_flags&ACC_VOLATILE)||
           f->datatype_bytes!=4||!utf8_equals_c(f->descriptor,"I")||
           f->_this_class->status!=CLASS_STATUS_CLINITED||
           f->_this_class->jloader!=cl->jloader||!f->_this_class->field_static||
           (size_t)f->offset+4>(size_t)f->_this_class->field_static_len||
           !utf8_equals(f->_this_class->name,ref->clsName)||
           !utf8_equals(f->name,ref->name)||!utf8_equals(f->descriptor,ref->descriptor))return 0;
    }
    return 1;
}
/* Real invoke handler fixture: arguments were evaluated by ordinary JVM.
 * Unlike source-island admission this needs no expression certificate.
 * Sink.draw's closed path reads only its own boolean field; reproduce its
 * receiver scratch lane using the same replay primitive as live wrappers. */
static unsigned jri_fixture_call_skip(Runtime *r,ConstantMethodRef *mr,MethodInfo *m,
        StackEntry *sp,StackEntry *operand_base){
    if(!r->jvm->host_render_island_enabled||r->jvm->jdwp_enable||
       r->method->breakpoint||!utf8_equals_c(r->method->_this_class->name,"RenderIslandMain")||
       !utf8_equals_c(r->method->name,"complex"))return 0;
    StackEntry *args=jri_call_args(sp,operand_base,r->stack->store+r->stack->max_size,5);
    if(!args||!jri_fixture_sink_closed(r,mr,args[0].rvalue,m))return 0;
    JriIsland shape={.argc=5};
    jri_replay_wrapper_refs(args,&shape,args[0].rvalue,args[0].rvalue,NULL);
    return 5;
}
#endif

#if defined(JARBOX_BLOCK_IR_EXPERIMENT) && JARBOX_BLOCK_IR_EXPERIMENT
#include "jarbox_block_ir.h"
#include <stddef.h>
#if defined(JARBOX_DESKTOP_LAB)
#include "jarbox_desktop_tier.h"
extern int jarbox_lab_sink_level(int64_t context);
extern int jarbox_lab_logic_ir_enabled(void);
extern void jarbox_lab_logic_ir_note(uint64_t spans,uint64_t ops);
#endif
#if defined(JARBOX_HOST_BLOCK_IR_TEST) && (__JVM_OS_IOS__ || defined(TREO_IOS_GAME_JIT))
#error Host block IR selection must never be used on iOS
#endif
/* A single builder per CodeAttribute; competing threads interpret instead
 * of spinning. Plans contain no class/heap pointers. A 1 MiB lifetime
 * publication budget bounds total per-owner allocation even with unloads. */
static const JbiPlan *jbi_method_plan(Runtime *r,MethodInfo *m,CodeAttribute *ca) {
#if defined(JARBOX_HOST_BLOCK_IR_TEST)
    if(!r->jvm->host_block_ir_enabled||
       !utf8_equals_c(m->_this_class->name,"BlockMain"))return NULL;
#elif defined(JARBOX_DESKTOP_LAB)
    // Full-render logic-only experiment. The desktop owner verifies the
    // exact archive before selecting this immutable per-VM profile.
    if(!r->jvm->desktop_block_ir_enabled && !jarbox_desktop_ir_mode(jarbox_lab_sink_level(0)) && !jarbox_lab_logic_ir_enabled())return NULL;
    const char *name=utf8_cstr(m->_this_class->name);
    if((strncmp(name,"Class_",6) &&
        !(r->jvm->desktop_block_ir_fixture &&
          (!strcmp(name,"LabFixture")||!strncmp(name,"LabFixture$",11)))))return NULL;
#elif __JVM_OS_IOS__ && defined(TREO_RESIDUAL_EXPERIMENT) && TREO_RESIDUAL_EXPERIMENT
    // Exact Nick archive AND packaged API/boot identity verified by the
    // existing bridge. No new authorization for render effects.
    JarBoxSession *owner=r->jvm->session;
    if(!owner||!__atomic_load_n(&owner->treo_state.residual_archive_verified,__ATOMIC_ACQUIRE)||
       jarbox_session_phase(owner)!=JARBOX_SESSION_PARKED||
       jarbox_treo_mode_get(&owner->treo_state)!=1||treo_game_jit_enabled_fast()||
       strncmp(utf8_cstr(m->_this_class->name),"Class_",6))return NULL;
#else
    return NULL;
#endif
    if(r->jvm->jdwp_enable||m->breakpoint||r->thrd_info->is_stop||
       r->thrd_info->suspend_count||ca->jit.state==JIT_GEN_SUCCESS||
       !ca->bytecode_for_jit||ca->code_length<5||ca->code_length>JBI_MAX_CODE||
       ca->exception_table_length>JBI_MAX_HANDLERS)return NULL;
    unsigned state=__atomic_load_n(&ca->block_ir_state,__ATOMIC_ACQUIRE);
    if(state==2)return (const JbiPlan *)ca->block_ir_plan;
    if(state||__atomic_load_n(&r->jvm->block_ir_bytes,__ATOMIC_RELAXED)>=1048576u)return NULL;
    if(!__atomic_compare_exchange_n(&ca->block_ir_state,&state,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))return NULL;
    int hit=0;
    JbiPlan *p=jarbox_block_ir_acquire(ca,&hit);
    if(p){
        uint32_t used=__atomic_load_n(&r->jvm->block_ir_bytes,__ATOMIC_RELAXED);
        for(;;){
            if(used>1048576u||p->bytes>1048576u-used){jarbox_block_ir_release(ca,p);p=NULL;break;}
            if(__atomic_compare_exchange_n(&r->jvm->block_ir_bytes,&used,used+p->bytes,0,
                                           __ATOMIC_RELAXED,__ATOMIC_RELAXED))break;
        }
    }
    ca->block_ir_plan=p;
    if(p){
        __atomic_fetch_add(&r->jvm->block_ir_plans,1,__ATOMIC_RELAXED);
        if(hit)__atomic_fetch_add(&r->jvm->block_ir_shared_hits,1,__ATOMIC_RELAXED);
    }
#if defined(JARBOX_HOST_BLOCK_IR_TEST)
    if(p)__atomic_fetch_add(&r->jvm->host_block_ir_compiles,1,__ATOMIC_RELAXED);
#endif
    __atomic_store_n(&ca->block_ir_state,p?2u:3u,__ATOMIC_RELEASE);
    return p;
}
#endif
#if defined(JARBOX_HOST_BINDING_TEST)
#if __JVM_OS_IOS__ || defined(TREO_IOS_GAME_JIT)
#error Host binding fixture cannot be used for iOS admission
#endif
#include "jarbox_residual_binding.h"
#include "jarbox_host_binding_fixture.h"
#endif
#if defined(JARBOX_HOST_RESIDUAL_TEST) && (__JVM_OS_IOS__ || defined(TREO_IOS_GAME_JIT))
#error Host residual fixtures cannot be used on iOS
#endif
#if (defined(JARBOX_HOST_RESIDUAL_TEST) && !__JVM_OS_IOS__) || (defined(TREO_RESIDUAL_EXPERIMENT) && TREO_RESIDUAL_EXPERIMENT && __JVM_OS_IOS__) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
#define JARBOX_RESIDUAL_EXECUTOR 1
#include <stdlib.h>
#include "jarbox_residual_compile.h"
#include "jarbox_residual_binding.h"
#if (defined(TREO_RESIDUAL_EXPERIMENT) && TREO_RESIDUAL_EXPERIMENT && __JVM_OS_IOS__) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
#include "mbedtls/sha256.h"
extern int jarbox_lab_sink_level(int64_t context);
extern int jarbox_lab_array_lookup_enabled(void);
extern void jarbox_lab_deep_note(unsigned kind,unsigned count);
extern void jarbox_lab_residual_fault(void);
static int treo_residual_scope_valid(Runtime *r,Instance *w,const JarBoxResidualScope *s) {
    return r&&r->jvm&&r->thrd_info&&s&&s->owner==(uintptr_t)r->jvm&&
        !r->thrd_info->is_stop&&!r->thrd_info->suspend_count&&!r->jvm->jdwp_enable&&
        jarbox_desktop_residual_mode(jarbox_lab_sink_level(s->context))&&jbr_scope_fields_valid(s,w);
}
static int treo_residual_scope_capture(Runtime *r,Instance *w,JarBoxResidualScope *s) {
    JarBoxResidualBinding b;
    if(!jarbox_desktop_residual_mode(jarbox_lab_sink_level(0))||!jbr_nick_binding(r,w,&b)||
       !jarbox_desktop_residual_mode(jarbox_lab_sink_level(b.context)))return 0;
    *s=(JarBoxResidualScope){.owner=(uintptr_t)r->jvm,.context=b.context,
        .wrapper=(uintptr_t)b.wrapper,.canvas=(uintptr_t)b.canvas,.graphics=(uintptr_t)b.graphics};
    return jbr_scope_prepare_fields(s)&&treo_residual_scope_valid(r,w,s);
}
#else
#if !defined(TREO_NINJA_CORE_EXPERIMENT) || !TREO_NINJA_CORE_EXPERIMENT
#error Residual candidate requires the paired Canvas sink
#endif
#include <CommonCrypto/CommonDigest.h>
extern int treo_residual_scope_capture(Runtime *,Instance *,JarBoxResidualScope *);
extern int treo_residual_scope_valid(Runtime *,Instance *,const JarBoxResidualScope *);
#endif
static const int jbr_resolved_reads=1,jbr_resume=1,jbr_skip_draws=1,jbr_draw_effects=0;
#else
#include "jarbox_host_residual_fixture.h"
#define JBR_COUNT (sizeof(jbr_plan)/sizeof(jbr_plan[0]))
#if defined(JARBOX_HOST_RESIDUAL_EXTENDED_TEST)
#define JBR_EXTENDED_FIXTURE 1
#else
#define JBR_EXTENDED_FIXTURE 0
#endif
#if defined(JARBOX_HOST_RESIDUAL_WIDE_TEST)
#define JBR_WIDE_FIXTURE 1
#else
#define JBR_WIDE_FIXTURE 0
#endif
#if defined(JARBOX_HOST_RESIDUAL_BACKGROUND_TEST)
#define JBR_BACKGROUND_FIXTURE 1
#else
#define JBR_BACKGROUND_FIXTURE 0
#endif
// Controlled closed sink fixture ONLY. Actual game admission also needs
// original archive/API identities and immutable binding for each region.
static int jbr_fixture_scope(Instance *wrapper) {
    if(!wrapper||!jbr_bname(wrapper->mb.clazz,"Class_hvi")||
       !jbr_bobject(wrapper,wrapper->mb.clazz))return -1;
    const void *p=jbr_bfield(wrapper->mb.clazz,wrapper,"a",
        "Ljavax/microedition/lcdui/Graphics;",sizeof(Instance *),1,0);
    Instance *g=NULL;
    if(p)memcpy(&g,p,sizeof(g));
    if(!g||!jbr_bname(g->mb.clazz,"javax/microedition/lcdui/Graphics")||
       !jbr_bobject(g,g->mb.clazz))return -1;
    const unsigned char *scope=jbr_bfield(g->mb.clazz,NULL,"scope","Z",1,0,1);
    return scope?(*scope!=0):-1;
}
static int jbr_fixture_admit(Runtime *r,MethodInfo *m,CodeAttribute *ca) {
    RuntimeStack *s=r->stack;
    const uint16_t endian=1;
    // Only this trusted test fixture. In production exact JAR/API/CP and
    // resolved effect/sink identities must be proved; a name is insufficient.
    const int eligible=*(const unsigned char *)&endian==1 &&
        r->jvm->session && r->jvm->session->treo_state.host_residual_enabled &&
        !r->jvm->jdwp_enable && !r->thrd_info->is_stop &&
        !m->breakpoint && m->is_static && !m->is_sync && !m->is_native &&
        m->para_slots==1 && !m->return_slots &&
        utf8_equals_c(m->_this_class->name,"Class_hii") &&
        utf8_equals_c(m->name,"k1") && utf8_equals_c(m->descriptor,"(LClass_hvi;)V") &&
        ca->max_locals<=(JBR_EXTENDED_FIXTURE?5:4) && ca->max_locals>=1 && !ca->exception_table_length &&
        ca->code_length==sizeof(jbr_expected_code) && ca->bytecode_for_jit &&
        ca->jit.state!=JIT_GEN_SUCCESS &&
        stack_size(s)>=1 && stack_size(s)<=s->max_size &&
        JBR_SLOTS-1+ca->max_stack+2<=s->max_size-stack_size(s) &&
        (jbr_skip_draws?jbr_fixture_scope((s->sp-1)->rvalue)>=0:
            (jbr_draw_effects || (s->sp-1)->rvalue)) &&
        !memcmp(ca->bytecode_for_jit,jbr_expected_code,sizeof(jbr_expected_code)) &&
        (JBR_EXTENDED_FIXTURE||jbr_validate(jbr_plan,JBR_COUNT,jbr_expected_code,sizeof(jbr_expected_code)));
    // GC may request suspension just as an otherwise eligible invocation
    // arrives. Count this specific refusal; never hide missing admissions.
    if(eligible&&r->thrd_info->suspend_count){
        __atomic_fetch_add(&r->jvm->session->treo_state.host_residual_suspended,1,__ATOMIC_RELAXED);
        return 0;
    }
    return eligible;
}
#endif // host-only generated fixture and admission
static int jbr_eq(Utf8String *s,const char *str) { return s && utf8_equals_c(s,str); }
// Host oracle only: resolution must have occurred naturally in the original
// interpreter. Never resolve, initialize, pin, or sample a field's value here.
// Metadata must be owned by this loaded class's loader and still valid.
static int jbr_plain_int_read(JClass *cl,ConstantFieldRef *ref) {
    FieldInfo *f=ref->fieldInfo;
    if(!f||!f->_this_class||f->isrefer||f->isvolatile||
       !(f->access_flags&8)||(f->access_flags&0x40))return 0;
    JClass *owner=f->_this_class;
    if(owner->status!=CLASS_STATUS_CLINITED||owner->jloader!=cl->jloader||
       !owner->name||!ref->clsName||!utf8_equals(owner->name,ref->clsName)||
       !f->name||!ref->name||!utf8_equals(f->name,ref->name)||
       !f->descriptor||!ref->descriptor||!utf8_equals(f->descriptor,ref->descriptor))return 0;
    unsigned bytes=jbr_eq(f->descriptor,"I")?4:jbr_eq(f->descriptor,"S")?2:(jbr_eq(f->descriptor,"B")||jbr_eq(f->descriptor,"Z"))?1:0;
    return bytes&&f->datatype_bytes==bytes&&owner->field_static&&owner->field_static_len>=0&&
        (size_t)f->offset+bytes<=(size_t)owner->field_static_len;
}
// A closed region cannot invoke a class initializer between its entry guard
// and omitted draw. Inspect the immutable original code and existing linked
// metadata only. No resolution, initialization or Java execution here.
static int jbr_closed_region_ready(JClass *cl,const CodeAttribute *ca,unsigned pc) {
    const unsigned char *code=ca->bytecode_for_jit;
    const unsigned size=ca->code_length;
    if(!code||pc>=size||code[pc]!=0x2a)return 0;
    for(unsigned p=pc+1;p<size;) {
        unsigned raw=code[p],len=jbr_raw_size(raw);
        if(!len||len>size-p)return 0;
        if(raw==0xb6)return 1; // structural certificate checked by compiler
        if(raw==0xb2) {
            unsigned ix=jbr_u16(code+p+1);
            if(!cl->constant_item_ptr||!ix||ix>=(unsigned)cl->constant_item_count)return 0;
            ConstantItem *item=class_get_constant_item(cl,ix);
            if(!item||item->tag!=CONSTANT_FIELD_REF)return 0;
            ConstantFieldRef *ref=(ConstantFieldRef *)item;
            FieldInfo *f=ref->fieldInfo;
            if(!f||!f->_this_class||!(f->access_flags&8))return 0;
            JClass *owner=f->_this_class;
            if(owner->status!=CLASS_STATUS_CLINITED||owner->jloader!=cl->jloader||
               !owner->name||!ref->clsName||!utf8_equals(owner->name,ref->clsName)||
               !f->name||!ref->name||!utf8_equals(f->name,ref->name)||
               !f->descriptor||!ref->descriptor||!utf8_equals(f->descriptor,ref->descriptor))return 0;
            unsigned bytes=f->isrefer?sizeof(void *):jbr_eq(f->descriptor,"I")?4:jbr_eq(f->descriptor,"S")?2:(jbr_eq(f->descriptor,"B")||jbr_eq(f->descriptor,"Z"))?1:0;
            if(!bytes||f->datatype_bytes!=bytes||!owner->field_static||owner->field_static_len<0||
               (size_t)f->offset+bytes>(size_t)owner->field_static_len)return 0;
        }
        p+=len;
    }
    return 0;
}
#if defined(JARBOX_HOST_RESIDUAL_WIDE_TEST) || (defined(TREO_RESIDUAL_EXPERIMENT) && TREO_RESIDUAL_EXPERIMENT && __JVM_OS_IOS__) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
// Category-1 effect shapes only. A descriptor alone never authorizes game
// admission or draw omission; the outer exact archive/method gates do.
static int jbr_fixture_desc(const char **p,int allow_void){
    char c=*(*p)++;if(!c)return -1;
    if(c=='V')return allow_void?0:-1;
    if(c=='I'||c=='Z'||c=='B'||c=='C'||c=='S')return 1;
    int array=0;while(c=='['){array=1;c=*(*p)++;if(!c)return -1;}
    if(c=='L'){const char *end=strchr(*p,';');if(!end||end==*p)return -1;*p=end+1;return 2;}
    return array&&strchr("IZBCSJFD",c)?2:-1;
}
static int jbr_fixture_call(unsigned op,const char *p){
    if(!p||*p++!='(')return 0;
    unsigned n=op==0xb6?1:0,refs=n;
    while(*p&&*p!=')'){
        int t=jbr_fixture_desc(&p,0);if(t<=0||n>=12)return 0;
        if(t==2)refs|=1u<<n;
        ++n;
    }
    if(*p++!=')'||!*p)return 0;
    int t=jbr_fixture_desc(&p,1);return t>=0&&!*p?jbr_call_shape(n,refs,t):0;
}
static int jbr_wide_cp(void *ctx,unsigned op,unsigned ix) {
    JClass *cl=ctx;
    if(!cl->constant_item_ptr||!ix||ix>=(unsigned)cl->constant_item_count)return JBR_CP_REJECT;
    ConstantItem *item=class_get_constant_item(cl,ix);
    if(!item)return JBR_CP_REJECT;
    if((op==0x12||op==0x13)&&item->tag==CONSTANT_INTEGER)return JBR_CP_LITERAL_INT;
    if(op==0xc0&&item->tag==CONSTANT_CLASS)return JBR_CP_CAST;
    if((op==0xb2||op==0xb3||op==0xb4)&&item->tag==CONSTANT_FIELD_REF){
        ConstantFieldRef *f=(ConstantFieldRef *)item;
        if(!f->descriptor)return JBR_CP_REJECT;
        const char *p=utf8_cstr(f->descriptor);int t=jbr_fixture_desc(&p,0);
        if(*p||t<1||(op==0xb3&&t!=1))return JBR_CP_REJECT;
        if(t==2)return JBR_CP_REF;
        return op==0xb2&&jbr_resolved_reads&&jbr_plain_int_read(cl,f)?JBR_CP_PLAIN_INT:JBR_CP_INT;
    }
    if((op==0xb6||op==0xb8)&&item->tag==CONSTANT_METHOD_REF){
        ConstantMethodRef *m=(ConstantMethodRef *)item;
        if(op==0xb6&&jbr_eq(m->clsName,"Class_hvi")){
            if(jbr_eq(m->name,"a")&&jbr_eq(m->descriptor,"(Ljavax/microedition/lcdui/Image;III)V"))return JBR_CP_DRAW_IMAGE;
            if(jbr_eq(m->name,"a")&&jbr_eq(m->descriptor,"(Ljavax/microedition/lcdui/Image;IIIIIIII)V"))return JBR_CP_DRAW;
            if((jbr_eq(m->name,"b")||jbr_eq(m->name,"c"))&&jbr_eq(m->descriptor,"(IIII)V"))return JBR_CP_DRAW_RECT;
        }
        return m->descriptor?jbr_fixture_call(op,utf8_cstr(m->descriptor)):0;
    }
    return JBR_CP_REJECT;
}
#endif
static int jbr_fixture_cp(void *ctx,unsigned op,unsigned ix) {
#if defined(JARBOX_HOST_RESIDUAL_WIDE_TEST)
    return jbr_wide_cp(ctx,op,ix);
#endif
    JClass *cl=ctx;
    if(!cl->constant_item_ptr || !ix || ix>=(unsigned)cl->constant_item_count)return JBR_CP_REJECT;
    ConstantItem *item=class_get_constant_item(cl,ix);
    if(!item)return JBR_CP_REJECT;
    if((op==0xb2||op==0xb3)&&item->tag==CONSTANT_FIELD_REF) {
        ConstantFieldRef *f=(ConstantFieldRef *)item;
        if(op==0xb3) {
            if(jbr_eq(f->clsName,"Class_hii")&&jbr_eq(f->descriptor,"I")&&
               (jbr_eq(f->name,"a2")||jbr_eq(f->name,"b2")||jbr_eq(f->name,"c2")||jbr_eq(f->name,"d2")||jbr_eq(f->name,"t2")))
                return JBR_CP_INT;
            return JBR_CP_REJECT;
        }
        if(!jbr_eq(f->clsName,"Class_hii")&&!jbr_eq(f->clsName,"Class_hac")&&!jbr_eq(f->clsName,"Class_hxb"))
            return JBR_CP_REJECT;
        if(jbr_eq(f->descriptor,"I")||jbr_eq(f->descriptor,"B")||jbr_eq(f->descriptor,"Z")||jbr_eq(f->descriptor,"S"))
            return jbr_resolved_reads&&jbr_plain_int_read(cl,f)?JBR_CP_PLAIN_INT:JBR_CP_INT;
        if(jbr_eq(f->descriptor,"[C")||jbr_eq(f->descriptor,"Ljavax/microedition/lcdui/Image;"))return JBR_CP_REF;
    }
    if(item->tag==CONSTANT_METHOD_REF) {
        ConstantMethodRef *m=(ConstantMethodRef *)item;
        if(op==0xb8&&jbr_eq(m->clsName,"Class_hii")&&jbr_eq(m->descriptor,"(II)I")&&
           (jbr_eq(m->name,"q3")||jbr_eq(m->name,"m3")))return JBR_CP_INT2;
        if(op==0xb6&&jbr_eq(m->clsName,"Class_hvi")&&jbr_eq(m->name,"a")&&
           jbr_eq(m->descriptor,"(Ljavax/microedition/lcdui/Image;IIIIIIII)V"))return JBR_CP_DRAW;
        if(op==0xb6&&jbr_eq(m->clsName,"Class_hvi")&&jbr_eq(m->name,"a")&&
           jbr_eq(m->descriptor,"(Ljavax/microedition/lcdui/Image;III)V"))return JBR_CP_DRAW_IMAGE;
    }
    return JBR_CP_REJECT;
}
#if defined(JARBOX_HOST_RESIDUAL_TEST)
static int jbr_same_op(const JarBoxResidualOp *a,const JarBoxResidualOp *b) {
    return a->kind==b->kind&&a->a==b->a&&a->b==b->b&&a->dst==b->dst&&
           a->pc==b->pc&&a->next==b->next&&a->alt==b->alt&&
           a->length==b->length&&a->checkpoint==b->checkpoint&&a->imm==b->imm;
}
static const JarBoxResidualOp *jbr_fixture_compile(Runtime *r,MethodInfo *m,CodeAttribute *ca) {
    if(!jbr_fixture_admit(r,m,ca))return NULL;
    if(jbr_resolved_reads && !r->jvm->session->treo_state.host_residual_warmed) {
        // The fixture has exactly one warm-up invocation. Keep the whole
        // original method on this invocation; no eager resolution or init.
        r->jvm->session->treo_state.host_residual_warmed=1;
        return NULL;
    }
    JarBoxResidualOp *plan=__atomic_load_n(&ca->host_residual_plan,__ATOMIC_ACQUIRE);
    if(plan)return plan;
    // No resolution, Java execution or VM heap allocation while holding
    // this lock. The owner class retains the immutable pointer-free plan.
    spin_lock(&ca->compile_lock);
    plan=__atomic_load_n(&ca->host_residual_plan,__ATOMIC_RELAXED);
    if(!plan) {
        const unsigned capacity=JBR_EXTENDED_FIXTURE?JBR_MAX_NODES:JBR_COUNT;
        JarBoxResidualOp *candidate=calloc(capacity,sizeof(*candidate));
        if(candidate) {
            unsigned count=jbr_compile(ca->bytecode_for_jit,ca->code_length,
                jbr_fixture_cp,m->_this_class,JBR_BACKGROUND_FIXTURE?6:JBR_WIDE_FIXTURE?5:JBR_EXTENDED_FIXTURE?4:jbr_skip_draws?3:jbr_draw_effects+jbr_resume,candidate,capacity);
            int valid=count&&(JBR_EXTENDED_FIXTURE||count==JBR_COUNT)&&jbr_validate(candidate,count,ca->bytecode_for_jit,ca->code_length);
            if(!JBR_EXTENDED_FIXTURE)for(unsigned i=0;valid&&i<count;i++)valid=jbr_same_op(candidate+i,jbr_plan+i);
#if defined(JARBOX_HOST_RESIDUAL_BACKGROUND_TEST)
            // Prove non-vacuous elimination of both array-argument draws,
            // not merely the old r2-shaped closed draws elsewhere.
            unsigned matches=0,wide_inc=0,lengths=0;
            for(unsigned i=0;i<count;i++){
                const JarBoxResidualOp *o=candidate+i;
                if(o->checkpoint&&(o->pc==JBR_TEST_BG_ARRAY_PC||o->pc==JBR_TEST_BG_WIDE_PC))++matches;
                if(o->kind==JBR_INC&&o->imm==192)++wide_inc;
                if(o->kind==JBR_WIDE_EFFECT&&jbr_effect_raw(o)==0xbe)++lengths;
            }
            valid=valid&&matches==2&&wide_inc&&lengths;
#endif
            if(valid) {
                ca->residual_plan_count=count;plan=candidate;
                __atomic_store_n(&ca->host_residual_plan,plan,__ATOMIC_RELEASE);
                __atomic_fetch_add(&r->jvm->session->treo_state.host_residual_compiles,1,__ATOMIC_RELAXED);
            } else free(candidate);
        }
    }
    spin_unlock(&ca->compile_lock);
    return plan;
}
#else // isolated real iOS candidate
static int jbr_live_code(CodeAttribute *ca,unsigned length,const unsigned char digest[32]) {
    unsigned char actual[32];
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
    if(!ca||!ca->bytecode_for_jit||ca->code_length!=length)return 0;
    // Callers supply static expected digests. bytecode_for_jit is the
    // immutable original copy, not the interpreter's quickened code.
    if(__atomic_load_n(&ca->desktop_verified_digest,__ATOMIC_ACQUIRE)==digest)return 1;
    mbedtls_sha256(ca->bytecode_for_jit,length,actual,0);
    if(memcmp(actual,digest,32))return 0;
    __atomic_store_n(&ca->desktop_verified_digest,digest,__ATOMIC_RELEASE);
    return 1;
#else
    return ca&&ca->bytecode_for_jit&&ca->code_length==length&&
        CC_SHA256(ca->bytecode_for_jit,(CC_LONG)length,actual)&&!memcmp(actual,digest,32);
#endif
}
static MethodInfo *jbr_live_declared(JClass *c,const char *name,const char *desc) {
    if(!c||c->status!=CLASS_STATUS_CLINITED||!c->methodPool.method||
       c->methodPool.method_used<0||c->methodPool.method_used>4096)return NULL;
    MethodInfo *found=NULL;
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    unsigned slot=jbr_proof_slot(name,desc);
    MethodInfo *cached=__atomic_load_n(&c->desktop_proof_methods[slot],__ATOMIC_ACQUIRE);
    if(cached&&jbr_eq(cached->name,name)&&jbr_eq(cached->descriptor,desc)){
        if(cached->_this_class!=c||cached->is_static||cached->is_native||cached->is_sync||
           !cached->converted_code||cached->converted_code->exception_table_length||
           !(cached->access_flags&ACC_PUBLIC))return NULL;
        return cached;
    }
#endif
    for(int i=0;i<c->methodPool.method_used;i++){
        MethodInfo *m=c->methodPool.method+i;
        if(!jbr_eq(m->name,name)||!jbr_eq(m->descriptor,desc))continue;
        if(found||m->_this_class!=c||m->is_static||m->is_native||m->is_sync||
           !m->converted_code||m->converted_code->exception_table_length||
           !(m->access_flags&ACC_PUBLIC))return NULL;
        found=m;
    }
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    if(found)__atomic_store_n(&c->desktop_proof_methods[slot],found,__ATOMIC_RELEASE);
#endif
    return found;
}
static inline MethodInfo *jarbox_virtual_lookup(MiniJVM *,ConstantMethodRef *,Instance *);
static int jbr_live_target_ready(MiniJVM *vm,ConstantMethodRef *mr,Instance *receiver,MethodInfo *expected) {
    return mr&&expected&&(!mr->methodInfo||mr->methodInfo==expected)&&
           (mr->methodInfo==expected||jarbox_virtual_lookup(vm,mr,receiver)==expected);
}
// Variant 0 region, 1 image, 2 drawRect, 3 fillRect; generic tiers also
// use 4 line, 5 roundRect, 6 fillRoundRect, 7 arc. Graphics state
// operations (clip, translation, color and queries) remain ordinary.
static int jbr_live_wrapper_ready(MiniJVM *vm,Instance *w,const JarBoxResidualScope *scope,unsigned variant) {
    static const unsigned char digest[32]={0x13,0xca,0x49,0xde,0x94,0x27,0xbe,0x04,0xff,0xe4,0xb4,0xe0,0xe3,0xa9,0x6a,0xf0,0x0e,0x0d,0x16,0x56,0x20,0x93,0xf8,0x93,0x6a,0x1c,0xa1,0x18,0xf3,0xa8,0x7f,0xa1};
    static const unsigned char image_digest[32]={0x1e,0xe7,0x75,0x00,0xc0,0x72,0xc0,0x94,0xc3,0x87,0x4f,0x28,0xef,0x0f,0xc4,0x48,0x0a,0xd9,0xac,0x0c,0xa2,0xce,0x1e,0x6b,0x52,0x8e,0x21,0x71,0x77,0x09,0x64,0xcc};
    static const unsigned char rect_digest[32]={0x73,0xb1,0xc9,0xbe,0xf7,0x6d,0x1b,0x44,0x57,0x75,0x35,0x26,0x5e,0xf2,0xe1,0x06,0xc9,0x8c,0xb3,0x9a,0xb0,0xb9,0x82,0x7c,0x0e,0x49,0x8d,0x9d,0xf5,0x73,0x40,0x91};
    static const unsigned char fill_digest[32]={0xf9,0x70,0x36,0x5c,0x2b,0x2f,0x1a,0xb0,0x24,0x5b,0x63,0xff,0x3e,0x12,0xfc,0xe6,0xd4,0x8d,0x70,0xb3,0x86,0x13,0xbe,0x9c,0x21,0x33,0x6a,0xfa,0xf7,0x75,0xd7,0xa1};
    static const unsigned char line_digest[32]={0x16,0xef,0x10,0x49,0xc6,0xb5,0xff,0xe2,0x97,0x21,0x69,0xd9,0x21,0xf1,0x57,0xda,0xbb,0x04,0x88,0x5f,0x43,0xfa,0xd8,0x76,0xc3,0x7c,0xc1,0x4c,0x35,0x58,0xf7,0xe3};
    static const unsigned char round_digest[32]={0x5b,0xfa,0xa7,0x10,0x35,0xf9,0x0a,0xa9,0x74,0x61,0x23,0x53,0x31,0xad,0xde,0x12,0xe7,0xd2,0xc0,0xd5,0xf2,0xcd,0x2d,0xa4,0xd1,0xcd,0xd1,0x69,0x13,0x60,0xd7,0x04};
    static const unsigned char fill_round_digest[32]={0x2b,0x83,0xae,0xf0,0xf9,0x87,0x02,0x6c,0xac,0x48,0xf7,0x7a,0xbd,0x50,0xb6,0x88,0xea,0xdf,0x25,0xb1,0xd2,0x72,0x50,0x28,0x2c,0x7b,0xb8,0x70,0x45,0x05,0xd0,0x1a};
    static const unsigned char arc_digest[32]={0xf2,0x74,0x7b,0xfb,0xb7,0x74,0x0f,0xe8,0x75,0xdf,0xb8,0x6d,0x7a,0xaf,0xc2,0x6a,0x0f,0x75,0x17,0xc7,0x38,0x7b,0xd5,0x67,0x8d,0x28,0x11,0x68,0x03,0x1f,0xa9,0xaf};
    static const char *names[]={"drawRegion","drawImage","drawRect","fillRect","drawLine","drawRoundRect","fillRoundRect","drawArc"};
    static const char *wrappers[]={"a","a","b","c","a","a","b","c"};
    static const unsigned lengths[]={67,25,39,39,39,59,59,43},
        scale_pc[]={3,2,2,2,2,2,2,2},field_pc[]={46,14,28,28,28,44,44,28},
        call_pc[]={64,22,36,36,36,56,56,40};
    if(variant>7||!w||!scope||!scope->graphics)return 0;
    const unsigned char *digests[]={digest,image_digest,rect_digest,fill_digest,line_digest,round_digest,fill_round_digest,arc_digest};
    const char *desc=variant>=5?"(IIIIII)V":variant>=2?"(IIII)V":variant==1?"(Ljavax/microedition/lcdui/Image;III)V":"(Ljavax/microedition/lcdui/Image;IIIIIIII)V";
    const char *name=names[variant];
    JClass *wc=w->mb.clazz;
    Instance *g=(Instance *)scope->graphics;
    MethodInfo *wm=jbr_live_declared(wc,wrappers[variant],desc);
    MethodInfo *gm=jbr_live_declared(g->mb.clazz,name,desc);
    if(!wm||!gm||!jbr_live_code(wm->converted_code,lengths[variant],digests[variant])||
       !jbr_bfield(wc,NULL,"g","I",4,0,1))return 0;
    // Exact JAR and packaged API identities are launch-gated. Verify that
    // the wrapper's actual CP refers to those loaded declarations. No
    // resolver or Java execution on this path.
    CodeAttribute *ca=wm->converted_code;
    unsigned ix=jbr_u16(ca->bytecode_for_jit+scale_pc[variant]);
    ConstantItem *item=ix&&ix<(unsigned)wc->constant_item_count?class_get_constant_item(wc,ix):NULL;
    if(!item||item->tag!=CONSTANT_FIELD_REF||!jbr_plain_int_read(wc,(ConstantFieldRef *)item))return 0;
    ConstantFieldRef *f=(ConstantFieldRef *)item;
    if(!jbr_eq(f->name,"g")||f->fieldInfo->_this_class!=wc)return 0;
    ix=jbr_u16(ca->bytecode_for_jit+field_pc[variant]);
    item=ix&&ix<(unsigned)wc->constant_item_count?class_get_constant_item(wc,ix):NULL;
    if(!item||item->tag!=CONSTANT_FIELD_REF)return 0;
    f=(ConstantFieldRef *)item;
    if(!f->fieldInfo||f->fieldInfo->_this_class!=wc||f->fieldInfo->isvolatile||
       !jbr_eq(f->name,"a")||!jbr_eq(f->descriptor,"Ljavax/microedition/lcdui/Graphics;"))return 0;
    ix=jbr_u16(ca->bytecode_for_jit+call_pc[variant]);
    item=ix&&ix<(unsigned)wc->constant_item_count?class_get_constant_item(wc,ix):NULL;
    if(!item||item->tag!=CONSTANT_METHOD_REF)return 0;
    ConstantMethodRef *mr=(ConstantMethodRef *)item;
    return jbr_eq(mr->clsName,"javax/microedition/lcdui/Graphics")&&
        jbr_eq(mr->name,name)&&jbr_eq(mr->descriptor,desc)&&
        jbr_live_target_ready(vm,mr,g,gm);
}

#if defined(JARBOX_RENDER_ISLAND_EXPERIMENT) && JARBOX_RENDER_ISLAND_EXPERIMENT
#if !defined(TREO_IOS_GAME_JIT) || defined(TREO_VM_PAINT_BRIDGE_DISABLED) || !defined(JARBOX_BLOCK_IR_EXPERIMENT)
#error Live render islands require the audited Headless candidate and existing paired VM sink
#endif
#define JARBOX_LIVE_RENDER_ISLAND 1
#include "jarbox_render_island.h"
extern int treo_render_island_scope_capture(Runtime *,Instance *,JarBoxResidualScope *);
static int treo_headless_eligible(MethodInfo *);
typedef struct {
    JarBoxResidualScope scope;
    MethodInfo *wrapper[8],*graphics[8];
} JriLiveFrame;

static ConstantItem *jri_live_item(JClass *cl,unsigned ix){
    return cl&&cl->constant_item_ptr&&ix&&ix<(unsigned)cl->constant_item_count?
           class_get_constant_item(cl,ix):NULL;
}
static int jri_live_variant(ConstantMethodRef *m){
    if(!m||!jbr_eq(m->clsName,"Class_hvi"))return -1;
    if(jbr_eq(m->name,"a")){
        if(jbr_eq(m->descriptor,"(Ljavax/microedition/lcdui/Image;IIIIIIII)V"))return 0;
        if(jbr_eq(m->descriptor,"(Ljavax/microedition/lcdui/Image;III)V"))return 1;
    }
    if(jbr_eq(m->descriptor,"(IIII)V")){
        if(jbr_eq(m->name,"b"))return 2;
        if(jbr_eq(m->name,"c"))return 3;
        if(jbr_eq(m->name,"a"))return 4;
    }
    if(jbr_eq(m->descriptor,"(IIIIII)V")){
        if(jbr_eq(m->name,"a"))return 5;
        if(jbr_eq(m->name,"b"))return 6;
        if(jbr_eq(m->name,"c"))return 7;
    }
    return -1;
}
static unsigned jri_live_argc(int v){return v==0?10:v>=5?7:5;}
static unsigned jri_live_cp(void *ctx,unsigned raw,unsigned ix){
    ConstantItem *item=jri_live_item(ctx,ix);
    if(!item)return 0;
    if(raw==0xb2&&item->tag==CONSTANT_FIELD_REF){
        ConstantFieldRef *f=(ConstantFieldRef *)item;
        if(jbr_eq(f->descriptor,"I")||jbr_eq(f->descriptor,"S")||
           jbr_eq(f->descriptor,"B")||jbr_eq(f->descriptor,"Z"))return 1;
        if(jbr_eq(f->descriptor,"Ljavax/microedition/lcdui/Image;"))return 2;
    }
    if(raw==0xb6&&item->tag==CONSTANT_METHOD_REF){
        int v=jri_live_variant((ConstantMethodRef *)item);
        return v>=0?jri_shape(jri_live_argc(v),v<2?3:1):0;
    }
    return 0;
}
static const JriPlan *jri_live_plan(Runtime *r,MethodInfo *m,CodeAttribute *ca,int *eligible){
    *eligible=0;
    JarBoxSession *owner=r->jvm->session;
    if(!owner||!r->thrd_info->jarbox_headless_scope||r->jvm->jdwp_enable||
       r->thrd_info->is_stop||r->thrd_info->suspend_count||m->breakpoint||
       m->is_sync||m->is_native||ca->jit.state==JIT_GEN_SUCCESS||
       strncmp(utf8_cstr(m->_this_class->name),"Class_",6)||
       !__atomic_load_n(&owner->treo_state.residual_archive_verified,__ATOMIC_ACQUIRE)||
       __atomic_load_n(&owner->treo_state.residual_faults,__ATOMIC_RELAXED)||
       jarbox_session_phase(owner)!=JARBOX_SESSION_PARKED||
       !jarbox_ninja_core_active(&owner->treo_state.ninja_core,jarbox_treo_mode_get(&owner->treo_state))||
       treo_game_jit_enabled_fast())return NULL;
    *eligible=1; // also allow exact wrapper contraction after ordinary arguments
    if(!ca->bytecode_for_jit||ca->code_length<5||
       ca->code_length>JBI_MAX_CODE||ca->exception_table_length>JBI_MAX_HANDLERS)return NULL;
    unsigned state=__atomic_load_n(&ca->render_island_state,__ATOMIC_ACQUIRE);
    if(state==2)return ca->render_island_plan;
    if(state||__atomic_load_n(&r->jvm->render_island_bytes,__ATOMIC_RELAXED)>=262144u||
       !__atomic_compare_exchange_n(&ca->render_island_state,&state,1,0,
                                    __ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))return NULL;
    JbiHandler handlers[JBI_MAX_HANDLERS];
    for(unsigned i=0;i<ca->exception_table_length;++i){
        ExceptionTable *h=ca->exception_table+i;
        handlers[i]=(JbiHandler){h->start_pc,h->end_pc,h->handler_pc};
    }
    JriPlan *p=jri_build(ca->bytecode_for_jit,ca->code_length,ca->max_locals,ca->max_stack,
                        handlers,ca->exception_table_length,0,jri_live_cp,m->_this_class);
    if(p){
        size_t bytes=sizeof(*p)+p->count*sizeof(JriIsland);
        uint32_t used=__atomic_load_n(&r->jvm->render_island_bytes,__ATOMIC_RELAXED);
        for(;;){
            if(used>262144u||bytes>262144u-used){free(p);p=NULL;break;}
            if(__atomic_compare_exchange_n(&r->jvm->render_island_bytes,&used,used+(uint32_t)bytes,0,
                                           __ATOMIC_RELAXED,__ATOMIC_RELAXED))break;
        }
    }
    ca->render_island_plan=p;
    if(p)__atomic_fetch_add(&r->jvm->render_island_plans,1,__ATOMIC_RELAXED);
    __atomic_store_n(&ca->render_island_state,p?2:3,__ATOMIC_RELEASE);
    return p;
}

/* Every removed static read has already been linked by ordinary execution.
 * An Image source is read once to reproduce the caller and wrapper's
 * conservative reference lanes. Never evaluate class initialization here. */
static int jri_live_static(JClass *cl,unsigned ix,Instance **image){
    ConstantItem *item=jri_live_item(cl,ix);
    if(!item||item->tag!=CONSTANT_FIELD_REF)return 0;
    ConstantFieldRef *ref=(ConstantFieldRef *)item;
    if(jri_live_cp(cl,0xb2,ix)==1)return jbr_plain_int_read(cl,ref);
    FieldInfo *f=ref->fieldInfo;
    if(jri_live_cp(cl,0xb2,ix)!=2||!image||!f||!f->_this_class||
       !f->isrefer||f->isvolatile||!(f->access_flags&ACC_STATIC)||
       (f->access_flags&ACC_VOLATILE)||f->datatype_bytes!=sizeof(Instance *))return 0;
    JClass *owner=f->_this_class;
    if(owner->status!=CLASS_STATUS_CLINITED||owner->jloader!=cl->jloader||
       !owner->field_static||owner->field_static_len<0||
       (size_t)f->offset>(size_t)owner->field_static_len||
       sizeof(Instance *)>(size_t)owner->field_static_len-(size_t)f->offset||
       !owner->name||!ref->clsName||!utf8_equals(owner->name,ref->clsName)||
       !f->name||!ref->name||!utf8_equals(f->name,ref->name)||
       !f->descriptor||!ref->descriptor||!utf8_equals(f->descriptor,ref->descriptor))return 0;
    memcpy(image,owner->field_static+f->offset,sizeof(*image));
    return 1;
}

/* No new renderer mode. Reuse the existing paired, owner-local Canvas
 * sink, but eliminate the certified argument expression AND wrapper
 * execution before dispatch. All proof obligations precede any writes. */
static int jri_live_wrapper_proof(Runtime *r,ConstantMethodRef *mr,Instance *w,
                                  JriLiveFrame *f,int variant,MethodInfo *resolved){
    static const char *const names[]={"drawRegion","drawImage","drawRect","fillRect","drawLine","drawRoundRect","fillRoundRect","drawArc"};
    unsigned argc=jri_live_argc(variant);
    if(variant<0||variant>7||!w||!jbr_bname(w->mb.clazz,"Class_hvi")||!jbr_bobject(w,w->mb.clazz))return 0;
    if(__atomic_load_n(&r->jvm->session->treo_state.residual_faults,__ATOMIC_RELAXED))return 0;
    if(!f->scope.serial&&!treo_render_island_scope_capture(r,w,&f->scope))return 0;
    if(!treo_residual_scope_valid(r,w,&f->scope))return 0;
    Instance *g=(Instance *)f->scope.graphics;
    if(!f->wrapper[variant]){
        if(!jbr_live_wrapper_ready(r->jvm,w,&f->scope,(unsigned)variant))return 0;
        const char *desc=utf8_cstr(mr->descriptor);
        MethodInfo *wm=jbr_live_declared(w->mb.clazz,utf8_cstr(mr->name),desc);
        MethodInfo *gm=jbr_live_declared(g->mb.clazz,names[variant],desc);
        if(!wm||!gm||wm->para_slots!=argc||gm->para_slots!=argc||
           wm->return_slots||gm->return_slots||wm->converted_code->max_locals!=argc||
           wm->converted_code->max_stack!=argc||!treo_headless_eligible(gm)||
           __atomic_load_n(&gm->treo_afk_kind,__ATOMIC_RELAXED)!=3)return 0;
        f->wrapper[variant]=wm;f->graphics[variant]=gm;
    }
    MethodInfo *wm=f->wrapper[variant],*gm=f->graphics[variant];
    return (!resolved||resolved==wm)&&!wm->breakpoint&&!gm->breakpoint&&
       wm->converted_code->jit.state!=JIT_GEN_SUCCESS&&
       jbr_live_target_ready(r->jvm,mr,w,wm);
}

#if defined(JARBOX_RECONSTRUCT_EXPERIMENT) && JARBOX_RECONSTRUCT_EXPERIMENT
extern int treo_glyph_scope_capture(Runtime *,Instance *,JarBoxResidualScope *);
static unsigned jbg_live_kind(MethodInfo *m,CodeAttribute *ca){
    unsigned kind=ca->code_length==154?1:ca->code_length==254?2:0;
    if(!kind)return 0;
    unsigned state=__atomic_load_n(&ca->glyph_loop_state,__ATOMIC_ACQUIRE);
    if(state)return state<=2?state:0;
    static const unsigned char single[32]={0x5e,0xd4,0x14,0xd5,0x2a,0xad,0x54,0x0f,0x17,0x20,0xf1,0xcc,0x12,0xa2,0x47,0xed,0x59,0xbd,0xdb,0x36,0xb1,0xea,0x0e,0x4e,0x08,0xbb,0x91,0x20,0xe5,0x6d,0x53,0xe8};
    static const unsigned char triple[32]={0xff,0xd9,0x09,0x3b,0xb7,0xc4,0xb3,0xb4,0x52,0x48,0x4c,0x82,0x65,0xa7,0xf3,0x44,0x17,0x0c,0xf9,0xf5,0x24,0xdd,0xa6,0xd0,0x97,0x79,0xee,0x9a,0x48,0x61,0x40,0x23};
    if(m->is_static||m->is_sync||m->is_native||m->return_slots||
       m->para_slots!=5+kind||ca->max_locals!=7+kind||ca->max_stack!=10||
       ca->exception_table_length||!(m->_this_class->cff.access_flags&ACC_FINAL)||
       !jbr_eq(m->_this_class->name,"Class_hui")||!jbr_eq(m->name,"a")||
       !jbr_eq(m->descriptor,kind==1?"(LClass_hvi;Ljava/lang/String;III)V":
          "(LClass_hvi;Ljava/lang/String;IIILClass_hui;)V")||
       !jbr_live_code(ca,kind==1?154:254,kind==1?single:triple))kind=3;
    __atomic_store_n(&ca->glyph_loop_state,kind,__ATOMIC_RELEASE);
    return kind<=2?kind:0;
}
/* Only the loop is contracted. The original alignment and width calls at
 * PCs 0..48, including their faults, have already executed. All primitive
 * writes inside the loop are dead at the original void return. */
static int jbg_live_skip(Runtime *r,unsigned kind,StackEntry *sp){
    Instance *w=r->localvar[1].rvalue;
    JriLiveFrame f={0};
    ConstantMethodRef *mr=jbg_methodref_at(r->method,kind==1?126:129);
    JbgProof proof;
    __atomic_fetch_add(&r->jvm->glyph_attempts,1,__ATOMIC_RELAXED);
    if(!mr||jri_live_variant(mr)!=0||!w||
       !treo_glyph_scope_capture(r,w,&f.scope)){
        __atomic_fetch_add(&r->jvm->glyph_scope_refusals,1,__ATOMIC_RELAXED);return 0;
    }
    if(!jri_live_wrapper_proof(r,mr,w,&f,0,NULL)){
        __atomic_fetch_add(&r->jvm->glyph_link_refusals,1,__ATOMIC_RELAXED);return 0;
    }
    if(!jbg_vm_preflight(r,kind,"Ljavax/microedition/lcdui/Image;",&proof)){
        __atomic_fetch_add(&r->jvm->glyph_data_refusals,1,__ATOMIC_RELAXED);return 0;
    }
    if(!treo_residual_scope_valid(r,w,&f.scope)){
        __atomic_fetch_add(&r->jvm->glyph_scope_refusals,1,__ATOMIC_RELAXED);return 0;
    }
    jbg_replay(sp,w,proof.font,proof.row,(Instance *)f.scope.graphics,proof.image);
    __atomic_fetch_add(&r->jvm->glyph_loops,1,__ATOMIC_RELAXED);
    __atomic_fetch_add(&r->jvm->glyph_chars,proof.count,__ATOMIC_RELAXED);
    __atomic_fetch_add(&r->jvm->glyph_draws,proof.count*(kind==1?1u:3u),__ATOMIC_RELAXED);
    return 1;
}
#endif

static int jri_live_skip(Runtime *r,const JriIsland *s,JriLiveFrame *f,
                         StackEntry *locals,StackEntry *sp){
    JClass *cl=r->method->_this_class;
    ConstantItem *item=jri_live_item(cl,s->cp);
    if(!item||item->tag!=CONSTANT_METHOD_REF)return 0;
    ConstantMethodRef *mr=(ConstantMethodRef *)item;
    int variant=jri_live_variant(mr);
    if(variant<0||s->argc!=jri_live_argc(variant)||
       (variant<2)!=(s->ref_kind!=JRI_REF_NONE))return 0;
    Instance *w=locals[s->receiver].rvalue,*image=NULL;
    if(!jri_live_wrapper_proof(r,mr,w,f,variant,NULL))return 0;
    for(unsigned i=0;i<s->nreads;++i){
        unsigned ix=s->reads[i];
        if(!jri_live_static(cl,ix,s->ref_kind==JRI_REF_STATIC&&ix==s->ref_index?&image:NULL))
            return 0;
    }
    if(s->ref_kind==JRI_REF_LOCAL)image=locals[s->ref_index].rvalue;
    if(!treo_residual_scope_valid(r,w,&f->scope))return 0;
    jri_replay_wrapper_refs(sp,s,w,(Instance *)f->scope.graphics,image);
    return 1;
}

/* Second tier: all source arguments (including array reads, allocation,
 * arbitrary calls, exceptions and their safepoints) have already executed.
 * Only contract the exact known wrapper, including its scratch ref writes.
 * Thus glyph/skill callers outside the closed-island grammar still benefit.
 * This is an original resolved invokevirtual continuation, not a new sink. */
static unsigned jri_live_call_skip(Runtime *r,ConstantMethodRef *mr,MethodInfo *m,
        JriLiveFrame *f,StackEntry *sp,StackEntry *operand_base){
    int variant=jri_live_variant(mr);
    if(variant<0||!m||!m->_this_class||!jbr_bname(m->_this_class,"Class_hvi"))return 0;
    unsigned argc=jri_live_argc(variant);
    RuntimeStack *stack=r->stack;
    StackEntry *args=jri_call_args(sp,operand_base,stack->store+stack->max_size,argc);
    if(!args)return 0;
    Instance *w=args[0].rvalue;
    if(!jri_live_wrapper_proof(r,mr,w,f,variant,m)||
       !treo_residual_scope_valid(r,w,&f->scope))return 0;
    JriIsland shape={.argc=(uint16_t)argc,.ref_kind=variant<2?JRI_REF_LOCAL:JRI_REF_NONE};
    jri_replay_wrapper_refs(args,&shape,w,(Instance *)f->scope.graphics,
                            variant<2?args[1].rvalue:NULL);
    return argc;
}
#endif

static const JarBoxResidualOp *jbr_live_compile(Runtime *r,MethodInfo *m,CodeAttribute *ca,
                                                JarBoxResidualScope *scope,unsigned *count) {
    static const unsigned char digest[32]={0x96,0xd7,0xab,0x33,0x79,0x07,0xcf,0x79,0xd4,0x50,0x14,0x30,0x16,0x8f,0x6f,0x65,0xc2,0x91,0xc6,0xa1,0xba,0x8f,0xe3,0xbd,0x77,0x51,0x56,0x26,0x4c,0xb7,0xd0,0xa5};
    static const unsigned char overlay_digest[32]={0xa9,0x55,0x03,0x4d,0x66,0xfe,0x26,0xeb,0x66,0x10,0x36,0x93,0x6c,0x6a,0xcb,0x2d,0x2c,0xcc,0x3e,0x0f,0x82,0x00,0x07,0x48,0xfe,0x7e,0x5b,0x01,0x4c,0xaf,0x85,0x4d};
    RuntimeStack *s=r->stack;
#if !(defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
    JarBoxTreoState *st=r->jvm->session?&r->jvm->session->treo_state:NULL;
#endif
    *count=0;
    static const unsigned char minimap_digest[32]={0x2e,0xa5,0xa4,0xe7,0xb0,0x59,0x8b,0xa7,0x65,0x8c,0x4d,0x65,0x60,0x5c,0x4c,0x77,0xb8,0xe8,0x51,0xe5,0x50,0xd5,0x2a,0x12,0x5c,0x82,0x6d,0x84,0xa3,0xde,0xa1,0x63};
    static const unsigned char background_digest[32]={0xbd,0xac,0xc8,0x7a,0x00,0x3a,0x35,0x6a,0x0a,0x01,0xb2,0xdd,0x41,0x99,0x76,0x9f,0x40,0xa3,0xb5,0xc5,0x7f,0x0a,0xf1,0x74,0xad,0x54,0x74,0x6e,0xca,0xd7,0x15,0x5e};
    if((ca->code_length!=1368||ca->max_locals!=4)&&(ca->code_length!=413||ca->max_locals!=5)&&
       (ca->code_length!=746||ca->max_locals!=5)&&(ca->code_length!=1216||ca->max_locals!=2))return NULL;
    const int overlay=ca->code_length==413,minimap=ca->code_length==746,background=ca->code_length==1216;
    JarBoxResidualCPKind cp=(minimap||background)?jbr_wide_cp:jbr_fixture_cp;
    const unsigned expected_checkpoints=background?25:minimap?12:overlay?5:21;
    // Cheap signature rejection precedes control-plane reads for ordinary
    // methods. No active JIT or debugger, exact method and rooted receiver.
    if(!m->is_static||m->is_sync||m->is_native||m->para_slots!=1||m->return_slots||
       ca->max_stack!=(background?6:minimap?7:10)||ca->exception_table_length||
       !jbr_eq(m->_this_class->name,background?"Class_hxb":"Class_hii")||
       !jbr_eq(m->name,background?"j1":minimap?"r2":overlay?"i3":"k1")||!jbr_eq(m->descriptor,"(LClass_hvi;)V")||
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
       !jarbox_desktop_residual_mode(jarbox_lab_sink_level(0))||
#else
       !st||!__atomic_load_n(&st->residual_archive_verified,__ATOMIC_ACQUIRE)||
       __atomic_load_n(&st->residual_faults,__ATOMIC_RELAXED)||
       treo_game_jit_enabled_fast()||
#endif
       r->jvm->jdwp_enable||r->thrd_info->is_stop||
       r->thrd_info->suspend_count||m->breakpoint||ca->jit.state==JIT_GEN_SUCCESS||
       stack_size(s)<1||stack_size(s)>s->max_size||
       JBR_SLOTS-1+ca->max_stack+2>s->max_size-stack_size(s))return NULL;
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
    const int in_scope=1;
#else
    const int in_scope=r->thrd_info->jarbox_headless_scope;
    const unsigned bit=background?8u:minimap?4u:overlay?2u:1u;
    // Only exact audited method candidates reach these one-way masks.
    // Foreground warmup publishes code metadata, never executes residual.
    __atomic_fetch_or(&st->residual_seen_mask,bit,__ATOMIC_RELAXED);
    const unsigned phase=jarbox_session_phase(r->jvm->session);
    const int mode=jarbox_treo_mode_get(st);
    const int parked=phase==JARBOX_SESSION_PARKED &&
        jarbox_ninja_core_active(&st->ninja_core,mode);
    const int visible_warmup=phase==JARBOX_SESSION_FOREGROUND && mode==0 && !in_scope;
    if(!parked&&!visible_warmup)return NULL;
    __atomic_fetch_or(&st->residual_admission_mask,bit,__ATOMIC_RELAXED);
    if(in_scope&&!parked)return NULL;
#endif
    Instance *wrapper=(s->sp-1)->rvalue;
    if(in_scope) {
        if(!treo_residual_scope_capture(r,wrapper,scope))return NULL;
    } else {
        // Precompile during an ordinary full-raster invocation. Do not
        // arm pixel omission merely because the archive was recognized.
        JarBoxResidualBinding binding;
        if(!jbr_nick_binding(r,wrapper,&binding))return NULL;
        scope->graphics=(uintptr_t)binding.graphics;
    }
#if !(defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
    __atomic_fetch_or(&st->residual_binding_mask,bit,__ATOMIC_RELAXED);
#endif
    JarBoxResidualOp *plan=__atomic_load_n(&ca->host_residual_plan,__ATOMIC_ACQUIRE);
    if(plan){
        if(!in_scope)return NULL;
        *count=ca->residual_plan_count;return plan;
    }
    // Only the exact audited Nick map/wrapper. All removed regions must
    // already have linked and initialized operands; never warm by executing
    // extra Java. A still-cold map takes the original interpreter.
    if(!jbr_live_code(ca,background?1216:minimap?746:overlay?413:1368,
                         background?background_digest:minimap?minimap_digest:overlay?overlay_digest:digest))return NULL;
#if !(defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
    __atomic_fetch_or(&st->residual_code_mask,bit,__ATOMIC_RELAXED);
#endif
    if((!minimap&&!background&&!jbr_live_wrapper_ready(r->jvm,wrapper,scope,0))||
       ((overlay||minimap||background)&&!jbr_live_wrapper_ready(r->jvm,wrapper,scope,1))||
       (minimap&&!jbr_live_wrapper_ready(r->jvm,wrapper,scope,2))||
       ((minimap||background)&&!jbr_live_wrapper_ready(r->jvm,wrapper,scope,3)))return NULL;
#if !(defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
    __atomic_fetch_or(&st->residual_wrapper_mask,bit,__ATOMIC_RELAXED);
#endif
#if !(defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
#define JBR_TARGET_REFUSE(reason,pc) do{if(background)__atomic_store_n(&st->residual_bg_refusal,((unsigned)(reason)<<16)|(pc),__ATOMIC_RELAXED);return NULL;}while(0)
#else
#define JBR_TARGET_REFUSE(reason,pc) return NULL
#endif
    for(unsigned p=0;p<(unsigned)ca->code_length;) {
        unsigned raw=ca->bytecode_for_jit[p],len=jbr_raw_size(raw);
        if(!len||len>(unsigned)ca->code_length-p)JBR_TARGET_REFUSE(1,p);
        if(raw==0xb6){
            JClass *cl=m->_this_class;
            unsigned ix=jbr_u16(ca->bytecode_for_jit+p+1);
            int typ=cp(cl,raw,ix);
            if(!jbr_draw_shape(typ)){
                if((!minimap&&!background)||!(typ&JBR_CP_CALL_FLAG))JBR_TARGET_REFUSE(2,p);
            } else {
                if((typ==JBR_CP_DRAW_RECT&&!minimap&&!background)||(typ==JBR_CP_DRAW_IMAGE&&!overlay&&!minimap&&!background)||
                   (typ==JBR_CP_DRAW&&(minimap||background)))JBR_TARGET_REFUSE(3,p);
                ConstantMethodRef *mr=(ConstantMethodRef *)class_get_constant_item(cl,ix);
                const char *desc=typ==JBR_CP_DRAW_RECT?"(IIII)V":typ==JBR_CP_DRAW_IMAGE?
                    "(Ljavax/microedition/lcdui/Image;III)V":"(Ljavax/microedition/lcdui/Image;IIIIIIII)V";
                if(!jbr_live_target_ready(r->jvm,mr,wrapper,jbr_live_declared(wrapper->mb.clazz,utf8_cstr(mr->name),desc)))JBR_TARGET_REFUSE(4,p);
            }
        }
        p+=len;
    }
#undef JBR_TARGET_REFUSE
#if !(defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
    if(background)__atomic_store_n(&st->residual_bg_refusal,0,__ATOMIC_RELAXED);
    __atomic_fetch_or(&st->residual_target_mask,bit,__ATOMIC_RELAXED);
#endif
    spin_lock(&ca->compile_lock);
    plan=__atomic_load_n(&ca->host_residual_plan,__ATOMIC_RELAXED);
    if(!plan) {
        JarBoxResidualOp *candidate=calloc(JBR_MAX_NODES,sizeof(*candidate));
        if(candidate) {
            unsigned n=jbr_compile(ca->bytecode_for_jit,ca->code_length,
                cp,m->_this_class,background?6:minimap?5:overlay?4:3,candidate,JBR_MAX_NODES);
            int valid=n&&jbr_validate(candidate,n,ca->bytecode_for_jit,ca->code_length);
            unsigned checkpoints=0;
            for(unsigned i=0;valid&&i<n;i++)if(candidate[i].checkpoint){
                ++checkpoints;
                valid=jbr_closed_region_ready(m->_this_class,ca,candidate[i].pc);
            }
            if(valid&&checkpoints==expected_checkpoints){
                ca->residual_plan_count=n;plan=candidate;
                __atomic_store_n(&ca->host_residual_plan,plan,__ATOMIC_RELEASE);
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
                jarbox_lab_deep_note(10,1);
#else
                __atomic_fetch_add(&st->host_residual_compiles,1,__ATOMIC_RELAXED);
                __atomic_fetch_or(&st->residual_plan_ready,bit,__ATOMIC_RELEASE);
                if(visible_warmup)__atomic_fetch_or(&st->residual_visible_ready,bit,__ATOMIC_RELAXED);
#endif
            } else free(candidate);
        }
    }
    if(plan&&in_scope)*count=ca->residual_plan_count;
    spin_unlock(&ca->compile_lock);
    return in_scope?plan:NULL;
}
#endif
#endif

// Host differential uses the same interpreter candidate blocks and JIT stubs.
#if defined(JARBOX_HOST_INTRINSIC_TEST)
#if __JVM_OS_IOS__ || defined(TREO_IOS_GAME_JIT)
#error Host intrinsic differential must never be compiled into the iOS/JIT build
#endif
static inline int treo_game_jit_enabled_fast(void) { return 0; }
#define JARBOX_HOST_INTRINSIC_ALLOWED(r,bit) ((r)->jvm->session && (__atomic_load_n(&(r)->jvm->session->treo_state.host_intrinsic_mask,__ATOMIC_RELAXED)&(bit)))
#else
#define JARBOX_HOST_INTRINSIC_ALLOWED(r,bit) 1
#endif
#include <string.h>

// Keep the legacy map in baseline builds. Ordinary iOS dispatch uses two
// immutable receiver identity slots without allocating or reading a map.
static inline MethodInfo *jarbox_virtual_lookup(MiniJVM *jvm, ConstantMethodRef *ref, Instance *receiver) {
#if JARBOX_VM_INLINE_DISPATCH
    (void)jvm;
    return (MethodInfo *)jarbox_dispatch_find(&ref->dispatch_cache, receiver->mb.clazz->dispatch_id);
#else
    spin_lock(&jvm->lock_cloader);
    MethodInfo *m=(MethodInfo *)pairlist_get(ref->virtual_methods,receiver->mb.clazz);
    spin_unlock(&jvm->lock_cloader);
    return m;
#endif
}
static inline int jarbox_virtual_publish(MiniJVM *jvm, ConstantMethodRef *ref, Instance *receiver, MethodInfo *method) {
    if (!method) return 0;
#if JARBOX_VM_INLINE_DISPATCH
    JClass *cl=receiver->mb.clazz, *owner=method->_this_class;
    // GC retains an ordinary instance's class, loader and the loader's
    // defined classes; bootstrap classes are separately rooted.
    // Do not rely on array marking or unrelated loaders for target lifetime.
    if (!owner || receiver->mb.type!=MEM_TYPE_INS ||
        (owner!=cl && owner->jloader && owner->jloader!=cl->jloader)) return 0;
    int fixed=jarbox_dispatch_fixed_result(&ref->dispatch_cache,cl->dispatch_id,method);
    if (fixed>=0) return fixed;
    spin_lock(&jvm->lock_cloader);
    int retained=jarbox_dispatch_publish_locked(&ref->dispatch_cache,cl->dispatch_id,method);
    spin_unlock(&jvm->lock_cloader);
    return retained;
#else
    spin_lock(&jvm->lock_cloader);
    if (!ref->virtual_methods) ref->virtual_methods=pairlist_create(0);
    int retained=pairlist_put(ref->virtual_methods,receiver->mb.clazz,method)>=0;
    spin_unlock(&jvm->lock_cloader);
    return retained;
#endif
}
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>

#if defined(TREO_NATIVE_PAINT_DIAG) && TREO_NATIVE_PAINT_DIAG && __JVM_OS_IOS__
#include <time.h>
#include "jarbox_native_paint_diag.h"
// One invoking pthread, one active paint. No other thread inspects this
// scratch state or dereferences a suspended interpreter frame.
typedef struct {
    JarBoxSession *owner;
    unsigned scope, selected, invalid, in_native, kind;
    uint64_t start, calls[3], ns[3], rgb_calls[2], rgb_pixels[2];
} JarBoxNativePaintDiag;
static _Thread_local JarBoxNativePaintDiag native_paint_diag;
static inline uint64_t native_paint_clock(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)) return 0;
    return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;
}
void treo_native_paint_diag_begin(Runtime *r) {
    JarBoxNativePaintDiag *d=&native_paint_diag;
    JarBoxSession *s=r->jvm->session;
    if (d->scope) {
        d->invalid=1;
        ++d->scope;
        return;
    }
    if (!s || jarbox_treo_mode_get(&s->treo_state)!=1) return;
    *d=(JarBoxNativePaintDiag){.owner=s,.scope=1};
    uint64_t n=__atomic_fetch_add(&s->treo_state.native_diag_seen,1,__ATOMIC_RELAXED);
    d->selected=jarbox_native_paint_selected(n);
}
#define NATIVE_DIAG_ADD(s,f,n) __atomic_fetch_add(&(s)->f,(uint64_t)(n),__ATOMIC_RELAXED)
void treo_native_paint_diag_end(Runtime *r,uint64_t total,int valid) {
    JarBoxNativePaintDiag *d=&native_paint_diag;
    if (!d->scope) return;
    if (--d->scope) return;
    JarBoxSession *s=r->jvm->session;
    if (s && d->owner==s) {
        JarBoxTreoState *t=&s->treo_state;
        if (!valid || !total || d->invalid || d->in_native ||
            jarbox_treo_mode_get(t)!=1 ||
            !jarbox_native_paint_valid(total,d->ns[0],d->ns[1],d->ns[2])) {
            NATIVE_DIAG_ADD(t,native_diag_discarded_frames,1);
        } else if (d->selected) {
            NATIVE_DIAG_ADD(t,native_diag_selected_cpu_ns,total);
            NATIVE_DIAG_ADD(t,native_diag_draw_calls,d->calls[0]);
            NATIVE_DIAG_ADD(t,native_diag_draw_ns,d->ns[0]);
            NATIVE_DIAG_ADD(t,native_diag_lcd_other_calls,d->calls[1]);
            NATIVE_DIAG_ADD(t,native_diag_lcd_other_ns,d->ns[1]);
            NATIVE_DIAG_ADD(t,native_diag_other_calls,d->calls[2]);
            NATIVE_DIAG_ADD(t,native_diag_other_ns,d->ns[2]);
            NATIVE_DIAG_ADD(t,native_diag_drawrgb_calls,d->rgb_calls[0]);
            NATIVE_DIAG_ADD(t,native_diag_drawrgb_pixels,d->rgb_pixels[0]);
            NATIVE_DIAG_ADD(t,native_diag_getrgb_calls,d->rgb_calls[1]);
            NATIVE_DIAG_ADD(t,native_diag_getrgb_pixels,d->rgb_pixels[1]);
            NATIVE_DIAG_ADD(t,native_diag_selected_frames,1);
        } else {
            NATIVE_DIAG_ADD(t,native_diag_plain_cpu_ns,total);
            NATIVE_DIAG_ADD(t,native_diag_plain_frames,1);
        }
    }
    *d=(JarBoxNativePaintDiag){0};
}
#undef NATIVE_DIAG_ADD
static inline int treo_native_paint_enter(Runtime *r, MethodInfo *m) {
    JarBoxNativePaintDiag *d=&native_paint_diag;
    if (!d->scope || !d->selected || d->invalid || d->in_native ||
        d->owner!=r->jvm->session) return 0;
    unsigned kind=2;
    if (utf8_equals_c(m->_this_class->name,"javax/microedition/lcdui/NativeBridge")) {
        // These two methods own scope transitions; don't time themselves.
        if (utf8_equals_c(m->name,"profilePaintBegin") ||
            utf8_equals_c(m->name,"profilePaintEnd")) return 0;
        kind=1;
        static const char *const draw[]={"drawLine","fillRect","drawRect",
            "fillArc","drawArc","fillRoundRect","drawRoundRect","drawString",
            "drawImage","drawRegion","drawRGB","fillPolygon","drawPolygon","copyArea"};
        for(unsigned k=0;k<sizeof(draw)/sizeof(draw[0]);k++)
            if (utf8_equals_c(m->name,draw[k])) {kind=0;break;}
        int rgb=-1;
        if (utf8_equals_c(m->name,"drawRGB") &&
            utf8_equals_c(m->descriptor,"(J[IIIIIIII)V")) rgb=0;
        else if (utf8_equals_c(m->name,"getImageRGB") &&
                 utf8_equals_c(m->descriptor,"(J[IIIIIII)V")) rgb=1;
        if (rgb>=0) {
            const s32 w=r->jnienv->localvar_getInt(r->localvar,7);
            const s32 h=r->jnienv->localvar_getInt(r->localvar,8);
            d->rgb_calls[rgb]++;
            d->rgb_pixels[rgb]=jarbox_native_paint_add(d->rgb_pixels[rgb],
                jarbox_native_paint_pixels(w,h));
        }
    }
    d->kind=kind;
    d->start=native_paint_clock();
    if (!d->start) {d->invalid=1;return 0;}
    d->in_native=1;
    return 1;
}
static inline void treo_native_paint_exit(int token) {
    if (!token) return;
    JarBoxNativePaintDiag *d=&native_paint_diag;
    const uint64_t end=native_paint_clock();
    if (!d->in_native || !end || end<d->start) d->invalid=1;
    else {
        d->ns[d->kind]=jarbox_native_paint_add(d->ns[d->kind],end-d->start);
        ++d->calls[d->kind];
    }
    d->in_native=0;
}
#endif

#if (defined(TREO_HOTSPOT_DIAG) && TREO_HOTSPOT_DIAG && __JVM_OS_IOS__) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
#include <time.h>
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
#include <stdatomic.h>
extern _Atomic int jarbox_lab_hot_enabled;
#endif
static inline void jarbox_hot_checkpoint(Runtime *r,MethodInfo *m,const u8 *pc) {
    JavaThreadInfo *t=r->thrd_info;
    if (!t || (++t->jarbox_hot_ticks&255u)!=0) return;
    JarBoxSession *s=r->jvm->session;
    if (!s || r->jvm->jdwp_enable || t->is_stop || t->suspend_count) return;
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    if (!atomic_load_explicit(&jarbox_lab_hot_enabled,memory_order_relaxed) ||
        !__atomic_load_n(&s->treo_state.angel_sleep_gc,__ATOMIC_ACQUIRE)) return;
#else
    if (jarbox_treo_mode_get(&s->treo_state)!=1) return;
#endif
    struct timespec ts;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&ts)) {
        __atomic_fetch_add(&s->treo_state.hotspot.invalid,1,__ATOMIC_RELAXED);
        return;
    }
    uint64_t now=(uint64_t)ts.tv_sec*UINT64_C(1000000000)+(uint64_t)ts.tv_nsec;
    if (!jarbox_hot_due(now,&t->jarbox_hot_next_ns)) return;
    if (!m || !m->_this_class || !m->_this_class->name || !m->name || !m->descriptor) {
        __atomic_fetch_add(&s->treo_state.hotspot.invalid,1,__ATOMIC_RELAXED);
        return;
    }
    unsigned scope=0;
#if defined(TREO_NATIVE_PAINT_DIAG) && TREO_NATIVE_PAINT_DIAG
    // 1: inside observed paint scope; 2: outside observed scope, not proof of game logic.
    scope=native_paint_diag.scope && native_paint_diag.owner==s ? 1u : 2u;
#endif
    uint32_t offset=UINT32_MAX; // method entry, or unavailable target
    if (pc && m->converted_code && m->converted_code->code) {
        uintptr_t p=(uintptr_t)pc, start=(uintptr_t)m->converted_code->code;
        if (p>=start && p-start<(uintptr_t)m->converted_code->code_length &&
            p-start<UINT32_MAX) offset=(uint32_t)(p-start);
    }
    jarbox_hot_note(&s->treo_state.hotspot,utf8_cstr(m->_this_class->name),
                    utf8_cstr(m->name),utf8_cstr(m->descriptor),scope,offset);
}
#define JARBOX_HOT_CHECK(r,m,p) jarbox_hot_checkpoint(r,m,p)
#else
#define JARBOX_HOT_CHECK(r,m,p) ((void)0)
#endif

/*
 * JarBox no-dynamic-JIT interpreter. Clang's labels-as-values point only
 * to opcode handlers already compiled and code-signed inside the app.
 * Preserve the original switch for non-Clang/standard builds and JDWP.
 * Use -DTREO_VM_FORCE_SWITCH=1 to compile a matched baseline IPA.
 */
#if defined(JARBOX_DESKTOP_LAB) && defined(__GNUC__) && !defined(TREO_VM_FORCE_SWITCH) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL == 0 && !defined(__JVM_DEBUG__)
#define JARBOX_DESKTOP_DIRECT_DISPATCH 1
#include <stdatomic.h>
extern _Atomic int jarbox_lab_sink_requested;
extern int jarbox_lab_dispatch_fixture;
static _Atomic uint64_t desktop_direct_methods;
static _Thread_local unsigned desktop_direct_pending;
uint64_t jarbox_desktop_direct_method_batches(void){
    return atomic_load_explicit(&desktop_direct_methods,memory_order_relaxed);
}
static inline void desktop_direct_note(void){
    if(++desktop_direct_pending==64u){
        atomic_fetch_add_explicit(&desktop_direct_methods,64,memory_order_relaxed);
        desktop_direct_pending=0;
    }
}
#else
#define JARBOX_DESKTOP_DIRECT_DISPATCH 0
#if defined(JARBOX_DESKTOP_LAB)
uint64_t jarbox_desktop_direct_method_batches(void){return 0;}
#endif
#endif
#if (defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && defined(__clang__) && !defined(TREO_VM_FORCE_SWITCH)) || JARBOX_DESKTOP_DIRECT_DISPATCH
#define TREO_VM_DIRECT_DISPATCH 1
#define TREO_VM_HANDLER(op) treo_vm_label_##op:
#else
#define TREO_VM_DIRECT_DISPATCH 0
#define TREO_VM_HANDLER(op)
#endif

#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
static _Atomic uint64_t treo_vm_fast_method_batches;
static _Atomic uint64_t treo_vm_switch_method_batches;
// Batched per-thread instrumentation: no atomic increment on each bytecode
// and no expensive clock or event logging inside the interpreter hot loop.
static _Thread_local unsigned treo_vm_fast_pending;
static _Thread_local unsigned treo_vm_switch_pending;
static inline void treo_vm_note_method(int fast) {
    if (fast) {
        if (++treo_vm_fast_pending == 64) {
            atomic_fetch_add_explicit(&treo_vm_fast_method_batches, 64, memory_order_relaxed);
            treo_vm_fast_pending = 0;
        }
    } else if (++treo_vm_switch_pending == 64) {
        atomic_fetch_add_explicit(&treo_vm_switch_method_batches, 64, memory_order_relaxed);
        treo_vm_switch_pending = 0;
    }
}
uint64_t treo_vm_fast_method_calls(void) {
    return atomic_load_explicit(&treo_vm_fast_method_batches, memory_order_relaxed);
}
uint64_t treo_vm_switch_method_calls(void) {
    return atomic_load_explicit(&treo_vm_switch_method_batches, memory_order_relaxed);
}
#else
uint64_t treo_vm_fast_method_calls(void) { return 0; }
uint64_t treo_vm_switch_method_calls(void) { return 0; }
#endif
int treo_vm_direct_dispatch_build(void) { return TREO_VM_DIRECT_DISPATCH; }

// A bounded two-opcode dispatch fusion: the first handler has already
// pushed its local and advanced PC. Enter ONLY an already-quickened field
// read, with its original PC, stack, null exception and width handling.
// No code rewrite, no extra heap access, no bypass of resolution or calls.
// The ordinary loop has no safepoint between these two forward opcodes
// outside JDWP. Debug/profiling builds and switch dispatch stay untouched.
#if TREO_VM_DIRECT_DISPATCH && !JARBOX_DESKTOP_DIRECT_DISPATCH && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL == 0 && !defined(__JVM_DEBUG__) && !defined(TREO_VM_ALOAD_FIELD_FUSION_DISABLED)
#define TREO_VM_FUSE_ALOAD_FIELD() do { \
    if (treo_vm_use_direct && runtime->pc < treo_vm_code_end && \
        treo_vm_code_end - runtime->pc >= 3) { \
        const u8 next = *runtime->pc; \
        if (next >= op_getfield_ref && next <= op_getfield_byte) { \
            if (++thrd_info->jarbox_aload_field_pending == 256) { \
                thrd_info->jarbox_aload_field_pending = 0; \
                if (jvm->session) \
                    __atomic_fetch_add(&jvm->session->treo_state.aload_field_fusions, \
                                       256, __ATOMIC_RELAXED); \
            } \
            goto *treo_vm_targets[next]; \
        } \
    } \
} while (0)
#define TREO_VM_ALOAD_FIELD_FUSION 1
#else
#define TREO_VM_FUSE_ALOAD_FIELD() ((void)0)
#define TREO_VM_ALOAD_FIELD_FUSION 0
#endif

// Count only accepted chains, never a failed eligibility probe.
// Like aload-field fusion, publish per owner in batches, not per opcode.
#define JARBOX_CONST_FUSION_NOTE(op) do { \
    const int branch = (op) >= op_if_icmpeq && (op) <= op_if_icmple; \
    u16 *pending = branch ? &thrd_info->jarbox_const_branch_pending : &thrd_info->jarbox_const_arith_pending; \
    if (++*pending == 256) { \
        *pending = 0; \
        if (jvm->session) { \
            uint64_t *total = branch ? &jvm->session->const_branch_fusions : &jvm->session->const_arith_fusions; \
            __atomic_fetch_add(total, 256, __ATOMIC_RELAXED); \
        } \
    } \
} while (0)
#include "jarbox_const_fusion.h"


// "Paint bridge": preserve the JAR's Canvas.paint() Java logic but skip a
// verified bundled Graphics draw wrapper when its Canvas target is headless.
// This build flag produces a matched baseline without changing the renderer.
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && !defined(TREO_VM_PAINT_BRIDGE_DISABLED)
#define TREO_VM_PAINT_BRIDGE 1
#else
#define TREO_VM_PAINT_BRIDGE 0
#endif
int treo_vm_paint_bridge_build(void) { return TREO_VM_PAINT_BRIDGE; }

#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && !defined(TREO_VM_UTF16_FAST_DISABLED)
#define TREO_VM_UTF16_FAST 1
#else
#define TREO_VM_UTF16_FAST 0
#endif
int treo_vm_utf16_fast_build(void) { return TREO_VM_UTF16_FAST; }
#if TREO_VM_UTF16_FAST
static _Atomic uint64_t treo_vm_utf16_batches;
static _Thread_local unsigned treo_vm_utf16_pending;
uint64_t treo_vm_utf16_fast_calls(void) {
    return atomic_load_explicit(&treo_vm_utf16_batches, memory_order_relaxed);
}
static inline void treo_vm_utf16_note(void) {
    if (++treo_vm_utf16_pending == 64) {
        atomic_fetch_add_explicit(&treo_vm_utf16_batches, 64, memory_order_relaxed);
        treo_vm_utf16_pending = 0;
    }
}
static inline int treo_vm_is_bootstrap_high_surrogate(MethodInfo *m) {
    u8 kind = __atomic_load_n(&m->treo_utf16_kind, __ATOMIC_RELAXED);
    if (kind != 0) return kind == 2;
    const JClass *clazz = m->_this_class;
    kind = clazz->jloader == NULL &&
           utf8_equals_c(clazz->name, "java/lang/Character") &&
           utf8_equals_c(m->name, "isHighSurrogate") &&
           utf8_equals_c(m->descriptor, "(C)Z") ? 2 : 1;
    __atomic_store_n(&m->treo_utf16_kind, kind, __ATOMIC_RELAXED);
    return kind == 2;
}
#else
uint64_t treo_vm_utf16_fast_calls(void) { return 0; }
#endif




/*
 * Experimental, opt-in micro-method inline for a narrow *bytecode pattern*,
 * not for any named JAR/class. Pattern matches the 17-byte Java method:
 *    getstatic int[]; iload_1; getstatic int; imul; iload_0; iadd;
 *    iaload; ireturn; astore_2; sipush 1000; ireturn
 * with a matching 0..11 -> 12 exception handler. All invalid/exceptional
 * accesses execute the original Java method; only valid in-bounds reads are
 * accelerated. No JAR bytecode or game state is modified.
 *
 * Dynamic static fields are read on EACH call, so map arrays and dimensions
 * can change. The 32-bit index arithmetic intentionally wraps as Java does.
 * Disabled in all production and existing diagnostic workflows until A/B
 * confirms both behavior and CPU benefit.
 */
// Keep the historical mode-8 flag independent. The new candidate never
// changes mode or paint policy, and is disabled by default.
#if defined(TREO_VM_ARRAY_LOOKUP_EXPERIMENT)
#define TREO_VM_ARRAY_LOOKUP_LEGACY 1
#else
#define TREO_VM_ARRAY_LOOKUP_LEGACY 0
#endif
#if defined(TREO_VM_ARRAY_LOOKUP_MODE1_EXPERIMENT) && TREO_VM_ARRAY_LOOKUP_MODE1_EXPERIMENT && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL == 0 && !TREO_VM_PAINT_SAMPLE && !defined(__JVM_DEBUG__)
#define TREO_VM_ARRAY_LOOKUP_MODE1 1
#else
#define TREO_VM_ARRAY_LOOKUP_MODE1 0
#endif
#if defined(JARBOX_DESKTOP_ARRAY_LOOKUP_TEST) && JARBOX_DESKTOP_ARRAY_LOOKUP_TEST && defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
#define TREO_VM_ARRAY_LOOKUP_DESKTOP 1
#else
#define TREO_VM_ARRAY_LOOKUP_DESKTOP 0
#endif
#if ((defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__) || defined(JARBOX_HOST_INTRINSIC_TEST) || TREO_VM_ARRAY_LOOKUP_DESKTOP) && (TREO_VM_ARRAY_LOOKUP_LEGACY || TREO_VM_ARRAY_LOOKUP_MODE1)
#define TREO_VM_ARRAY_LOOKUP 1
#else
#define TREO_VM_ARRAY_LOOKUP 0
#endif
int treo_vm_array_lookup_build(void) { return TREO_VM_ARRAY_LOOKUP; }
#if TREO_VM_ARRAY_LOOKUP
static _Atomic uint64_t treo_vm_array_lookup_batches;
static _Thread_local unsigned treo_vm_array_lookup_pending;
uint64_t treo_vm_array_lookup_fast_calls(void) {
    return atomic_load_explicit(&treo_vm_array_lookup_batches, memory_order_relaxed);
}
static inline void treo_vm_array_lookup_note(void) {
    if (++treo_vm_array_lookup_pending == 64) {
        atomic_fetch_add_explicit(&treo_vm_array_lookup_batches, 64, memory_order_relaxed);
        treo_vm_array_lookup_pending = 0;
    }
}
static inline int treo_vm_matches_array_lookup(MethodInfo *m) {
    u8 kind = __atomic_load_n(&m->treo_array_lookup_kind, __ATOMIC_RELAXED);
    if (kind) return kind == 2;
    CodeAttribute *ca = m->converted_code;
    int match = 0;
    if (ca && ca->code_length == 17 && ca->code &&
        utf8_equals_c(m->descriptor,"(II)I") &&
        ca->exception_table_length == 1 && ca->exception_table) {
        const u8 *c = ca->code;
        const ExceptionTable *e = ca->exception_table;
        // class_load.c::_changeBytesOrder rewrites the sipush immediate
        // to host byte order in converted_code. Class-file bytes 03 e8
        // therefore become e8 03 on arm64 iOS, unlike javap output.
#if __JVM_LITTLE_ENDIAN__
        const int returns_1000 = c[14] == 0xe8 && c[15] == 0x03;
#else
        const int returns_1000 = c[14] == 0x03 && c[15] == 0xe8;
#endif
        match =
            (c[0] == op_getstatic || c[0] == op_getstatic_ref) &&
            c[3] == op_iload_1 &&
            (c[4] == op_getstatic || c[4] == op_getstatic_int) &&
            c[7] == op_imul && c[8] == op_iload_0 &&
            c[9] == op_iadd && c[10] == op_iaload && c[11] == op_ireturn &&
            c[12] == op_astore_2 && c[13] == op_sipush &&
            returns_1000 && c[16] == op_ireturn &&
            e->start_pc == 0 && e->end_pc == 11 && e->handler_pc == 12;
    }
    kind = match ? 2 : 1;
    __atomic_store_n(&m->treo_array_lookup_kind, kind, __ATOMIC_RELAXED);
    return match;
}
#else
uint64_t treo_vm_array_lookup_fast_calls(void) { return 0; }
#endif


#if TREO_VM_ARRAY_LOOKUP && defined(TREO_VM_ARRAY_LOOKUP_DIAGNOSTIC)
#define TREO_VM_ARRAY_LOOKUP_DIAG 1
#else
#define TREO_VM_ARRAY_LOOKUP_DIAG 0
#endif
#if TREO_VM_ARRAY_LOOKUP_DIAG
// Lightweight staged gate counters, only in the dedicated diagnostic build.
// Batches of 64; cannot be used to compare CPU with normal A/B builds.
static _Atomic uint64_t treo_array_diag_counts[9];
static _Thread_local unsigned treo_array_diag_pending[9];
static _Atomic int treo_array_diag_sample_taken;
static char treo_array_diag_sample[256];
static inline void treo_array_diag_note(int stage) {
    if (++treo_array_diag_pending[stage] == 64) {
        atomic_fetch_add_explicit(&treo_array_diag_counts[stage], 64,
                                  memory_order_relaxed);
        treo_array_diag_pending[stage] = 0;
    }
}
// A single readout, not a per-method print. Low cost on the game thread.
static inline void treo_array_diag_capture(MethodInfo *m, const u8 *code) {
    int not_started = 0;
    if (atomic_compare_exchange_strong_explicit(&treo_array_diag_sample_taken,
            &not_started, 1, memory_order_acq_rel, memory_order_relaxed)) {
        const CodeAttribute *ca = m->converted_code;
        const ExceptionTable *e = ca->exception_table;
        snprintf(treo_array_diag_sample, sizeof(treo_array_diag_sample),
                 "%s.%s b0=%02x b3=%02x b4=%02x b7=%02x b8=%02x "
                 "b9=%02x b10=%02x b11=%02x b12=%02x b13=%02x "
                 "b14=%02x b15=%02x b16=%02x et=%u %u-%u->%u",
                 utf8_cstr(m->_this_class->name), utf8_cstr(m->name),
                 code[0], code[3], code[4], code[7], code[8],
                 code[9], code[10], code[11], code[12], code[13],
                 code[14], code[15], code[16],
                 ca->exception_table_length,
                 e ? e->start_pc : 0, e ? e->end_pc : 0,
                 e ? e->handler_pc : 0);
        atomic_store_explicit(&treo_array_diag_sample_taken, 2,
                              memory_order_release);
    }
}
#endif
const char *treo_vm_array_lookup_diag_report(void) {
#if TREO_VM_ARRAY_LOOKUP_DIAG
    static char report[700];
    snprintf(report, sizeof(report),
             "[JarBoxVM][ArrayLookupDiag] enabled=1 "
             "arity_calls~%llu shape_calls~%llu loose_calls~%llu match_calls~%llu "
             "entered_calls~%llu fields_resolved~%llu "
             "types_ok~%llu array_ok~%llu inbounds_fast~%llu "
             "sample={%s}. Counts batched/64, cumulative per process; "
             "diagnostic CPU is not a valid A/B measurement.",
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[8], memory_order_relaxed),
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[0], memory_order_relaxed),
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[1], memory_order_relaxed),
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[2], memory_order_relaxed),
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[3], memory_order_relaxed),
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[4], memory_order_relaxed),
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[5], memory_order_relaxed),
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[6], memory_order_relaxed),
             (unsigned long long)atomic_load_explicit(&treo_array_diag_counts[7], memory_order_relaxed),
             atomic_load_explicit(&treo_array_diag_sample_taken,
                                  memory_order_acquire) == 2 ? treo_array_diag_sample : "none");
    return report;
#else
    return "[JarBoxVM][ArrayLookupDiag] enabled=0";
#endif
}

/* Sampled PaintHot attribution. No Java work is omitted; no bytecode hooks. */
#if (defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && !defined(TREO_VM_PAINT_SAMPLE_DISABLED)) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB && !defined(TREO_VM_PAINT_SAMPLE_DISABLED))
#define TREO_VM_PAINT_SAMPLE 1
#else
#define TREO_VM_PAINT_SAMPLE 0
#endif

#if TREO_VM_PAINT_SAMPLE
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
extern _Atomic int treo_afk_mode;
#endif
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
extern _Atomic int jarbox_lab_paint_profile_enabled;
#endif
#include <pthread.h>
#include <time.h>
#include <stdio.h>
#include <string.h>
#define PAINT_RATE 32u
#define PAINT_DEPTH 384u
#define PAINT_LOCAL 256u
#define PAINT_GLOBAL 512u
#define PAINT_PATH_KINDS 3u
#define PAINT_PATH_VARIANTS 2u
#define PAINT_PATH_LEN 640u
typedef struct {
    MethodInfo *method;
    uint64_t self_ns, all_ns, calls;
    // Copy while this method is on the live VM stack, never dereference a
    // possibly unloaded class after its paint callback has returned.
    char signature[176];
} PaintRow;
typedef struct { MethodInfo *method; uint64_t start_ns, children_ns; } PaintFrame;
typedef struct {
    unsigned scope, depth, sampled;
    uint64_t epoch, start_ns, overflow, overflow_ns, depth_errors;
    PaintRow rows[PAINT_LOCAL];
    PaintFrame frames[PAINT_DEPTH];
    char representative_path[PAINT_PATH_KINDS][PAINT_PATH_LEN];
} PaintThread;
typedef struct {
    MethodInfo *method;
    uint64_t self_ns, all_ns, calls;
    char signature[176];
} PaintGlobal;
static _Thread_local PaintThread paint_tls;
static PaintGlobal paint_global[PAINT_GLOBAL];
static pthread_mutex_t paint_lock = PTHREAD_MUTEX_INITIALIZER;
static _Atomic uint64_t paint_epoch = 1, paint_seen;
static uint64_t paint_samples, paint_cpu_ns, paint_overflow, paint_overflow_ns, paint_depth_errors;
// Compare measured CPU of selected and ordinary paints without any extra clock.
static _Atomic uint64_t paint_selected_count, paint_plain_count;
static _Atomic uint64_t paint_selected_ns, paint_plain_ns;
static char paint_report[8192];
static char paint_paths[PAINT_PATH_KINDS][PAINT_PATH_VARIANTS][PAINT_PATH_LEN];

static inline uint64_t paint_clock_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts)) return 0;
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
static inline unsigned paint_hash(MethodInfo *m, unsigned mask) {
    uintptr_t n = (uintptr_t)m;
    return (unsigned)((n >> 4) ^ (n >> 13) ^ (n >> 23)) & mask;
}
void treo_vm_paint_sample_reset(void) {
    pthread_mutex_lock(&paint_lock);
    atomic_fetch_add_explicit(&paint_epoch, 1, memory_order_release);
    atomic_store_explicit(&paint_seen, 0, memory_order_relaxed);
    memset(paint_global, 0, sizeof(paint_global));
    memset(paint_paths, 0, sizeof(paint_paths));
    paint_samples = paint_cpu_ns = paint_overflow = paint_overflow_ns = paint_depth_errors = 0;
    atomic_store_explicit(&paint_selected_count,0,memory_order_relaxed);
    atomic_store_explicit(&paint_plain_count,0,memory_order_relaxed);
    atomic_store_explicit(&paint_selected_ns,0,memory_order_relaxed);
    atomic_store_explicit(&paint_plain_ns,0,memory_order_relaxed);
    pthread_mutex_unlock(&paint_lock);
}
void treo_vm_paint_sample_begin(void) {
    PaintThread *t = &paint_tls;
    if (t->scope) { t->scope++; return; }
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    if (!__atomic_load_n(&jarbox_lab_paint_profile_enabled,__ATOMIC_RELAXED)) return;
#else
    if (atomic_load_explicit(&treo_afk_mode, memory_order_relaxed) != 8) return;
#endif
    t->scope = 1;
    t->epoch = atomic_load_explicit(&paint_epoch, memory_order_acquire);
    unsigned n = (unsigned)atomic_fetch_add_explicit(&paint_seen, 1, memory_order_relaxed);
    t->sampled = (n % PAINT_RATE) == 0;
    if (!t->sampled) return;
    t->depth = 0;
    t->overflow = t->overflow_ns = t->depth_errors = 0;
    memset(t->rows, 0, sizeof(t->rows));
    memset(t->representative_path, 0, sizeof(t->representative_path));
    t->start_ns = paint_clock_ns();
}

// Only one call-chain snapshot per target per sampled paint. Crucially this
// uses the already-maintained method stack, not a new CPU clock or timer.
// Representative paths are *not* an exhaustive call graph.
static inline void paint_capture_origin(PaintThread *t, MethodInfo *method) {
    unsigned kind = PAINT_PATH_KINDS;
    if (!t->representative_path[0][0] &&
        utf8_equals_c(method->_this_class->name, "java/io/ByteArrayOutputStream") &&
        utf8_equals_c(method->name, "write") &&
        utf8_equals_c(method->descriptor, "([BII)V")) kind = 0;
    else if (!t->representative_path[1][0] &&
        utf8_equals_c(method->_this_class->name, "com/sun/cldc/i18n/j2me/UTF_8_Writer") &&
        utf8_equals_c(method->name, "write") &&
        utf8_equals_c(method->descriptor, "([CII)V")) kind = 1;
    else if (!t->representative_path[2][0] &&
        utf8_equals_c(method->_this_class->name, "org/mini/fs/InnerFile") &&
        utf8_equals_c(method->name, "loadFS") &&
        utf8_equals_c(method->descriptor, "([BLorg/mini/fs/InnerFileStat;)I")) kind = 2;
    if (kind == PAINT_PATH_KINDS) return;
    char *dst = t->representative_path[kind];
    const size_t cap = PAINT_PATH_LEN;
    int used = snprintf(dst, cap, "%s.%s", utf8_cstr(method->_this_class->name),
                        utf8_cstr(method->name));
    // Show the immediate caller first and walk up toward game paint.
    const unsigned bounded_depth = t->depth < PAINT_DEPTH ? t->depth : PAINT_DEPTH;
    for (int depth = (int)bounded_depth - 1, shown = 0;
         depth >= 0 && shown < 12 && used >= 0 && (size_t)used < cap;
         --depth, ++shown) {
        MethodInfo *caller = t->frames[depth].method;
        if (!caller) break;
        used += snprintf(dst + used, cap - (size_t)used, " <- %s.%s",
                         utf8_cstr(caller->_this_class->name),
                         utf8_cstr(caller->name));
    }
}

static inline int treo_vm_paint_method_enter(MethodInfo *m) {
    PaintThread *t = &paint_tls;
    if (__builtin_expect(!t->sampled, 1)) return 0;
    // Its native callback terminates the scope before execute_method_impl returns.
    if (m->is_native && utf8_equals_c(m->name, "profilePaintEnd") &&
        utf8_equals_c(m->_this_class->name, "javax/microedition/lcdui/NativeBridge")) return 0;
    // Do not inspect bytecode or modify calls; only snapshot ancestry for
    // three known runtime hot methods, once each per sampled paint.
    if (!t->representative_path[0][0] || !t->representative_path[1][0] ||
        !t->representative_path[2][0])
        paint_capture_origin(t, m);
    unsigned d = t->depth++;
    if (d >= PAINT_DEPTH) { t->depth_errors++; return 2; }
    PaintFrame *f = &t->frames[d];
    f->method = m;
    f->children_ns = 0;
    f->start_ns = paint_clock_ns();
    return 1;
}
static inline void treo_vm_paint_method_exit(MethodInfo *m, int token) {
    if (!token) return;
    PaintThread *t = &paint_tls;
    if (!t->sampled || !t->depth) return;
    unsigned d = --t->depth;
    if (token == 2 || d >= PAINT_DEPTH) return;
    PaintFrame *f = &t->frames[d];
    uint64_t now = paint_clock_ns();
    if (f->method != m || now < f->start_ns) { t->depth_errors++; return; }
    uint64_t all = now - f->start_ns;
    uint64_t self = all >= f->children_ns ? all - f->children_ns : 0;
    if (d && d - 1 < PAINT_DEPTH) t->frames[d - 1].children_ns += all;
    unsigned index = paint_hash(m, PAINT_LOCAL - 1);
    for (unsigned i = 0; i < PAINT_LOCAL; i++) {
        PaintRow *r = &t->rows[index];
        if (!r->method || r->method == m) {
            if (!r->method) {
                snprintf(r->signature, sizeof(r->signature), "%s.%s%s",
                    utf8_cstr(m->_this_class->name), utf8_cstr(m->name),
                    utf8_cstr(m->descriptor));
            }
            r->method = m; r->calls++; r->self_ns += self; r->all_ns += all; return;
        }
        index = (index + 1) & (PAINT_LOCAL - 1);
    }
    t->overflow++; t->overflow_ns += self;
}
int treo_vm_paint_sample_end(void) {
    PaintThread *t = &paint_tls;
    if (!t->scope || --t->scope) return -1;
    const int selected = t->sampled ? 1 : 0;
    if (!selected) return 0;
    uint64_t now = paint_clock_ns();
    // If a nonlocal VM unwind bypassed any return hook, discard its
    // incomplete frames and expose the error rather than silently attributing
    // their CPU to a different paint callback.
    if (t->depth) {
        t->depth_errors += t->depth;
        t->depth = 0;
    }
    t->sampled = 0;
    pthread_mutex_lock(&paint_lock);
    if (t->epoch == atomic_load_explicit(&paint_epoch, memory_order_acquire)) {
        paint_samples++;
        if (now >= t->start_ns) paint_cpu_ns += now - t->start_ns;
        paint_overflow += t->overflow;
        paint_overflow_ns += t->overflow_ns;
        paint_depth_errors += t->depth_errors;
        for (unsigned kind = 0; kind < PAINT_PATH_KINDS; ++kind) {
            const char *path = t->representative_path[kind];
            if (!path[0]) continue;
            for (unsigned slot = 0; slot < PAINT_PATH_VARIANTS; ++slot) {
                char *dst = paint_paths[kind][slot];
                if (!dst[0]) {
                    memcpy(dst, path, PAINT_PATH_LEN);
                    break;
                }
                if (strncmp(dst, path, PAINT_PATH_LEN) == 0) break;
            }
        }
        for (unsigned i = 0; i < PAINT_LOCAL; ++i) {
            const PaintRow *src = &t->rows[i];
            if (!src->method) continue;
            unsigned index = paint_hash(src->method, PAINT_GLOBAL - 1);
            for (unsigned j = 0; j < PAINT_GLOBAL; ++j) {
                PaintGlobal *dst = &paint_global[index];
                if (!dst->method || dst->method == src->method) {
                    if (!dst->method) {
                        dst->method = src->method;
                        memcpy(dst->signature, src->signature, sizeof(dst->signature));
                    }
                    dst->calls += src->calls;
                    dst->self_ns += src->self_ns;
                    dst->all_ns += src->all_ns;
                    break;
                }
                index = (index + 1) & (PAINT_GLOBAL - 1);
                if (j == PAINT_GLOBAL - 1) {
                    paint_overflow += src->calls; paint_overflow_ns += src->self_ns;
                }
            }
        }
    }
    pthread_mutex_unlock(&paint_lock);
    return selected;
}
void treo_vm_paint_sample_note_duration(int sampled, uint64_t ns) {
    if (sampled < 0) return;
    atomic_fetch_add_explicit(sampled ? &paint_selected_count : &paint_plain_count, 1, memory_order_relaxed);
    atomic_fetch_add_explicit(sampled ? &paint_selected_ns : &paint_plain_ns, ns, memory_order_relaxed);
}
const char *treo_vm_paint_sample_report(void) {
    pthread_mutex_lock(&paint_lock);
    int top[8];
    for (int i = 0; i < 8; ++i) top[i] = -1;
    uint64_t counted = 0;
    for (unsigned i = 0; i < PAINT_GLOBAL; ++i) {
        if (!paint_global[i].method) continue;
        counted += paint_global[i].self_ns;
        for (int k = 0; k < 8; ++k) {
            if (top[k] < 0 || paint_global[i].self_ns > paint_global[top[k]].self_ns) {
                for (int p = 7; p > k; --p) top[p] = top[p - 1];
                top[k] = (int)i; break;
            }
        }
    }
    const uint64_t selCount = atomic_load_explicit(&paint_selected_count, memory_order_relaxed);
    const uint64_t plainCount = atomic_load_explicit(&paint_plain_count, memory_order_relaxed);
    const double selMean = selCount ? (double)atomic_load_explicit(&paint_selected_ns, memory_order_relaxed) / (selCount*1000000.) : 0.;
    const double plainMean = plainCount ? (double)atomic_load_explicit(&paint_plain_ns, memory_order_relaxed) / (plainCount*1000000.) : 0.;
    int used = snprintf(paint_report, sizeof(paint_report),
        "[JarBoxVM][PaintHot] enabled=1 rate=1/32 paints=%llu sampled=%llu "
        "sampledCPU=%.2fms selfSum=%.2fms dropped=%llu droppedSelf=%.2fms depthOverflow=%llu "
        "sampled_paint_avg=%.2fms(%llu) plain_paint_avg=%.2fms(%llu) observer_ratio=%.2fx",
        (unsigned long long)atomic_load_explicit(&paint_seen, memory_order_relaxed),
        (unsigned long long)paint_samples, (double)paint_cpu_ns/1000000.,
        (double)counted/1000000., (unsigned long long)paint_overflow,
        (double)paint_overflow_ns/1000000., (unsigned long long)paint_depth_errors,
        selMean, (unsigned long long)selCount, plainMean, (unsigned long long)plainCount,
        plainMean > 0 ? selMean/plainMean : 0.);
    for (int k = 0; k < 8 && top[k] >= 0; ++k) {
        if (used < 0 || (size_t)used >= sizeof(paint_report)) break;
        const PaintGlobal *r = &paint_global[top[k]];
        used += snprintf(paint_report+used, sizeof(paint_report)-(size_t)used,
            "\n[JarBoxVM][PaintHot] #%d self=%.2fms (%.1f%% sampledCPU) inclusive=%.2fms calls=%llu %s",
            k+1, (double)r->self_ns/1000000.,
            paint_cpu_ns ? 100.0 * (double)r->self_ns / (double)paint_cpu_ns : 0.0,
            (double)r->all_ns/1000000.,
            (unsigned long long)r->calls, r->signature);
    }
    const char *const path_names[PAINT_PATH_KINDS] = {
        "ByteArrayOutputStream.write([BII)",
        "UTF_8_Writer.write([CII)",
        "InnerFile.loadFS([B,...)"};
    for (unsigned kind = 0; kind < PAINT_PATH_KINDS; ++kind) {
        for (unsigned variant = 0; variant < PAINT_PATH_VARIANTS; ++variant) {
            const char *path = paint_paths[kind][variant];
            if (!path[0] || used < 0 || (size_t)used >= sizeof(paint_report)) continue;
            used += snprintf(paint_report + used, sizeof(paint_report) - (size_t)used,
                             "\n[JarBoxVM][PaintPath] %s path%u: %s",
                             path_names[kind], variant + 1, path);
        }
    }
    pthread_mutex_unlock(&paint_lock);
    return paint_report;
}
#else
void treo_vm_paint_sample_reset(void) {}
void treo_vm_paint_sample_begin(void) {}
int treo_vm_paint_sample_end(void) { return -1; }
void treo_vm_paint_sample_note_duration(int sampled, uint64_t ns) {(void)sampled;(void)ns;}
const char *treo_vm_paint_sample_report(void) {
    return "[JarBoxVM][PaintHot] enabled=0 (same-source baseline)";
}
#endif


#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
extern _Atomic int treo_afk_mode;
extern int treo_afk_elide_graphics(Runtime *runtime, JClass *clazz, Instance *receiver, int core);
extern int treo_direct_graphics_enabled_for_runtime(Runtime *runtime);

static int treo_headless_eligible(MethodInfo *m) {
    u8 tag = __atomic_load_n(&m->treo_afk_kind, __ATOMIC_RELAXED);
    if (tag) return tag >= 2;
    tag = 1;
    JClass *clazz = m->_this_class;
    static const char *const allowed[][2] = {
        {"drawRegion", "(Ljavax/microedition/lcdui/Image;IIIIIIII)V"},
        {"drawImage", "(Ljavax/microedition/lcdui/Image;III)V"},
        {"drawString", "(Ljava/lang/String;III)V"},
        {"drawChar", "(CIII)V"},
        {"drawLine", "(IIII)V"}, {"fillRect", "(IIII)V"}, {"drawRect", "(IIII)V"},
        {"fillArc", "(IIIIII)V"}, {"drawArc", "(IIIIII)V"},
        {"fillRoundRect", "(IIIIII)V"}, {"drawRoundRect", "(IIIIII)V"},
        {"fillTriangle", "(IIIIII)V"}, {"drawRGB", "([IIIIIIIZ)V"}
    };
    if (utf8_equals_c(clazz->name, "javax/microedition/lcdui/Graphics")) {
        for (s32 n = 0; n < clazz->fieldPool.field_used; ++n) {
            FieldInfo *f = &clazz->fieldPool.field[n];
            if (!(f->access_flags & 8) || !utf8_equals_c(f->name, "TREO_HEADLESS_ELISION_ABI_V1") ||
                !utf8_equals_c(f->descriptor, "I")) continue;
            for (size_t k = 0; k < sizeof(allowed)/sizeof(allowed[0]); ++k) {
                if (utf8_equals_c(m->name, allowed[k][0]) && utf8_equals_c(m->descriptor, allowed[k][1])) {
                    // Core only skips simple sink wrappers, not allocation
                    // or array argument processing in char/triangle/RGB.
                    tag = (k == 3 || k >= 11) ? 2 : 3; break;
                }
            }
            break;
        }
    }
    __atomic_store_n(&m->treo_afk_kind, tag, __ATOMIC_RELAXED);
    return tag >= 2;
}
extern int treo_try_graphics_draw_region(Runtime *runtime, JClass *clazz);
extern int treo_jar_audit_enabled(void);
extern void treo_jar_audit_tick(int active);

// Passive probe for this exact JAR helper, called once per normal game tick.
// Read the flag on the VM thread, before executing the original method.
static void treo_jar_audit_observe(MethodInfo *m, JClass *c) {
    u8 tag = __atomic_load_n(&m->treo_jar_audit_kind, __ATOMIC_RELAXED);
    if (!tag) {
        tag = (utf8_equals_c(c->name, "NickCpuSleep") &&
               utf8_equals_c(m->name, "requestFrame") &&
               utf8_equals_c(m->descriptor, "(LClass_hef;)V")) ? 2 : 1;
        __atomic_store_n(&m->treo_jar_audit_kind, tag, __ATOMIC_RELAXED);
    }
    if (tag != 2) return;
    for (s32 n = 0; n < c->fieldPool.field_used; ++n) {
        FieldInfo *f = &c->fieldPool.field[n];
        if ((f->access_flags & 0x0008) && utf8_equals_c(f->name, "active") &&
            utf8_equals_c(f->descriptor, "Z")) {
            const s8 *flag = (const s8 *)getStaticFieldPtr(f);
            if (flag) treo_jar_audit_tick(__atomic_load_n(flag, __ATOMIC_RELAXED) != 0);
            return;
        }
    }
}
static int treo_is_bundled_draw_region(MethodInfo *method, JClass *clazz) {
    u8 tag = __atomic_load_n(&method->treo_graphics_kind, __ATOMIC_RELAXED);
    if (tag) return tag == 2;
    tag = 1;
    if (utf8_equals_c(clazz->name, "javax/microedition/lcdui/Graphics") &&
        utf8_equals_c(method->name, "drawRegion") &&
        utf8_equals_c(method->descriptor, "(Ljavax/microedition/lcdui/Image;IIIIIIII)V")) {
        for (s32 n = 0; n < clazz->fieldPool.field_used; n++) {
            FieldInfo *f = &clazz->fieldPool.field[n];
            if ((f->access_flags & 0x0008) && utf8_equals_c(f->name, "TREO_DRAW_REGION_ABI_V2") &&
                utf8_equals_c(f->descriptor, "I")) { tag = 2; break; }
        }
    }
    __atomic_store_n(&method->treo_graphics_kind, tag, __ATOMIC_RELAXED);
    return tag == 2;
}
#endif


/* ==================================opcode implementation =============================*/




void _op_notsupport(u8 *opCode, Runtime *runtime) {
    invoke_deepth(runtime);
    jvm_printf("not support instruct [%x]\n", opCode[0]);
    exit(2);
}

//----------------------------------  tool func  ------------------------------------------


#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
// Use the calling heap's profile even if a different JAR is starting.
static inline int treo_nso_init_for_runtime(const Runtime *rt) {
    return rt && rt->jvm && rt->jvm->session &&
        jarbox_treo_nso_init_target_active(&rt->jvm->session->treo_state);
}
// These tags classify the existing debugging probes, not game behavior.
// Cache only immutable class/name/descriptor properties, never a VM
// decision or a resolved receiver. No probe is removed by this fast path.
enum {
    TREO_DIAG_KNOWN = 1, TREO_DIAG_RUN_CALLER = 2,
    TREO_DIAG_NOTICE = 4, TREO_DIAG_NOTICE_CALLER = 8,
    TREO_DIAG_POPUP_TICK = 16, TREO_DIAG_POPUP_KEY = 32,
    TREO_DIAG_RUN_ENTRY = 64, TREO_DIAG_GAME_KEY = 128,
    TREO_DIAG_POPUP_CONFIG = 256, TREO_DIAG_POPUP_CONTENT = 512,
    TREO_DIAG_CU_CTOR = 1024, TREO_DIAG_MIDLET_CTOR = 2048,
    TREO_DIAG_PAINT = 4096, TREO_DIAG_SETTER = 8192
};
static u16 treo_mod_diag_roles(MethodInfo *m) {
    if (!m || !m->_this_class || !m->_this_class->name ||
        !m->name || !m->descriptor) return 0;
    u16 roles = __atomic_load_n(&m->treo_mod_diag_roles, __ATOMIC_RELAXED);
    if (roles) return roles;
    roles = TREO_DIAG_KNOWN;
    Utf8String *cl = m->_this_class->name, *name = m->name, *desc = m->descriptor;
    if (utf8_equals_c(cl, "Class_cc")) {
        if (utf8_equals_c(name, "a")) {
            if (utf8_equals_c(desc, "()V")) roles |= TREO_DIAG_POPUP_TICK;
            else if (utf8_equals_c(desc, "(I)V")) roles |= TREO_DIAG_POPUP_KEY;
        }
    } else if (utf8_equals_c(cl, "Class_cu")) {
        if (utf8_equals_c(name, "run")) {
            roles |= TREO_DIAG_RUN_CALLER;
            if (utf8_equals_c(desc, "()V")) roles |= TREO_DIAG_RUN_ENTRY;
        } else if (utf8_equals_c(name, "a") && utf8_equals_c(desc, "(I)V")) {
            roles |= TREO_DIAG_GAME_KEY;
        } else if ((utf8_equals_c(name, "a") || utf8_equals_c(name, "b") ||
                    utf8_equals_c(name, "c") || utf8_equals_c(name, "d") ||
                    utf8_equals_c(name, "e")) &&
                   utf8_equals_c(desc, "(Ljava/lang/String;)V")) {
            roles |= TREO_DIAG_POPUP_CONFIG;
            if (utf8_equals_c(name, "d")) roles |= TREO_DIAG_NOTICE;
        }
        if (utf8_equals_c(name, "<init>")) roles |= TREO_DIAG_CU_CTOR;
    } else if (utf8_equals_c(cl, "Class_em")) {
        if (utf8_equals_c(name, "a") && utf8_equals_c(desc,
            "(Ljava/lang/String;LClass_by;LClass_by;LClass_by;)V"))
            roles |= TREO_DIAG_POPUP_CONTENT;
    } else if (utf8_equals_c(cl, "Class_ek")) {
        if (utf8_equals_c(name, "paint") &&
            utf8_equals_c(desc, "(Ljavax/microedition/lcdui/Graphics;)V"))
            roles |= TREO_DIAG_PAINT;
        else if (utf8_equals_c(name, "a") && utf8_equals_c(desc, "(LClass_bv;)V"))
            roles |= TREO_DIAG_SETTER;
    } else if (utf8_equals_c(cl, "GameMidlet") && utf8_equals_c(name, "<init>")) {
        roles |= TREO_DIAG_MIDLET_CTOR;
    } else if ((utf8_equals_c(cl, "Class_fq") && utf8_equals_c(name, "d")) ||
               (utf8_equals_c(cl, "Class_gv") && utf8_equals_c(name, "g"))) {
        roles |= TREO_DIAG_NOTICE_CALLER;
    }
    __atomic_store_n(&m->treo_mod_diag_roles, roles, __ATOMIC_RELAXED);
    return roles;
}

extern void jvm_bridge_note_net_trace(const char *detail);
extern void jvm_bridge_mod_popup_tick(void);
extern void jvm_bridge_mod_loop_note_stage(int stage);
extern int jvm_bridge_mod_loop_exception_log_slot(void);
extern int jvm_bridge_mod_dispatch_probe_slot(void);
extern int jvm_bridge_mod_method_missing_slot(void);
extern int jvm_bridge_mod_protocol_note_slot(void);

// Match the duplicated version-gate bytecode by symbolic references, not
// by a list of obfuscated class names/PCs. Only used by the mod diagnostic.
// Read operands with memcpy (the converted bytecode uses native endian).
static int treo_diag_method_ref(JClass *clazz, const u8 *op,
                                const char *owner, const char *name, const char *desc) {
    u16 index;
    memcpy(&index, op + 1, sizeof(index));
    if (!clazz || index == 0 || index >= clazz->constant_item_count) return 0;
    ConstantItem *item = class_get_constant_item(clazz, index);
    if (!item || item->tag != CONSTANT_METHOD_REF) return 0;
    ConstantMethodRef *ref = (ConstantMethodRef *)item;
    return ref->clsName && ref->name && ref->descriptor &&
        utf8_equals_c(ref->clsName, owner) && utf8_equals_c(ref->name, name) &&
        utf8_equals_c(ref->descriptor, desc);
}

static int treo_diag_version_gate(Runtime *runtime, CodeAttribute *ca) {
    const uintptr_t base = ca && ca->code ? (uintptr_t)ca->code : 0;
    const uintptr_t at = (uintptr_t)runtime->pc;
    if (!base || ca->code_length < 12 || at < base || at - base < 9 ||
        at - base > (uintptr_t)(ca->code_length - 3))
        return 0;
    const u8 *pc = (const u8 *)runtime->pc;
    if ((pc[-3] != op_getstatic && pc[-3] != op_getstatic_byte) ||
        (pc[-6] != op_putstatic && pc[-6] != op_putstatic_byte) ||
        (pc[-9] != op_invokevirtual && pc[-9] != op_invokevirtual_fast) ||
        pc[-2] != pc[-5] || pc[-1] != pc[-4]) return 0;
    s16 branch;
    memcpy(&branch, pc + 1, sizeof(branch));
    s64 target = (s64)(at - base) + branch;
    if (target < 0 || target + 8 > ca->code_length) return 0;
    // Class_bz.c PC151 jumps to PC542: aconst_null; putstatic
    // Class_cu.an; aload 8; readLine; popup. Other copies omit the
    // initial popup reset. Accept either form, including quickened fields.
    const u8 *reject = ca->code + target;
    if (reject[0] == op_aconst_null &&
        (reject[1] == op_putstatic || reject[1] == op_putstatic_ref)) {
        target += 4;
        if (target + 8 > ca->code_length) return 0;
        reject = ca->code + target;
    }
    if (reject[0] != op_aload ||
        (reject[2] != op_invokevirtual && reject[2] != op_invokevirtual_fast) ||
        (reject[5] != op_invokestatic && reject[5] != op_invokestatic_fast))
        return 0;
    return treo_diag_method_ref(runtime->clazz, pc - 9,
               "java/lang/String", "equals", "(Ljava/lang/Object;)Z") &&
           treo_diag_method_ref(runtime->clazz, reject + 2,
               "java/io/BufferedReader", "readLine", "()Ljava/lang/String;") &&
           treo_diag_method_ref(runtime->clazz, reject + 5,
               "Class_cu", "d", "(Ljava/lang/String;)V");
}

static void treo_diag_popup_origin(Runtime *caller, MethodInfo *callee) {
    if (!caller || !caller->clazz || !caller->method ||
        !jvm_bridge_mod_protocol_note_slot()) return;
    const CodeAttribute *ca = caller->method->converted_code;
    const uintptr_t base = ca && ca->code ? (uintptr_t)ca->code : 0;
    const uintptr_t at = (uintptr_t)caller->pc;
    const long pc = base && at >= base && at - base < ca->code_length ?
                    (long)(at - base) : -1L;
    char event[240];
    snprintf(event, sizeof(event),
             "game_popup_origin:callee=%.32s,caller=%.64s.%.40s,pc=%ld,mono_ms=%lld",
             utf8_cstr(callee->name), utf8_cstr(caller->clazz->name),
             utf8_cstr(caller->method->name), pc, (long long)(nanoTime() / 1000000));
    jvm_bridge_note_net_trace(event);
}
#endif

s32 exception_handle(RuntimeStack *stack, Runtime *runtime) {

    Instance *ins = pop_ref(stack);
    CodeAttribute *ca = runtime->method->converted_code;

#if _JVM_DEBUG_LOG_LEVEL > 3
    JClass *clazz = runtime->clazz;
    s32 lineNum = getLineNumByIndex(runtime->method->converted_code, (s32) (runtime->pc - runtime->method->converted_code->code));
    jvm_printf("Exception   at %s.%s(%s.java:%d)\n",
               utf8_cstr(clazz->name), utf8_cstr(runtime->method->name),
               utf8_cstr(clazz->name),
               lineNum
    );
#endif
    s32 index = 0;
    ExceptionTable *et = NULL;// _find_exception_handler(runtime, ins, ca, (s32) (runtime->pc - ca->code), &index);
    s32 offset = (s32) (runtime->pc - ca->code);
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
    // NST bu.e catches the original HTTP failure (PC17..105), then
    // calls disconnect at PC143. Report the original type before cleanup.
    if (ins && ins->mb.clazz && runtime->clazz && runtime->method &&
        utf8_equals_c(runtime->clazz->name, "bu") &&
        utf8_equals_c(runtime->method->name, "e") &&
        utf8_equals_c(runtime->method->descriptor, "(Ljava/lang/String;)Ljava/lang/String;") &&
        offset >= 17 && offset < 106 &&
        jvm_bridge_mod_loop_exception_log_slot()) {
        char event[160];
        snprintf(event, sizeof(event), "nst_http_original:pc=%d,type=%.100s",
                 offset, utf8_cstr(ins->mb.clazz->name));
        jvm_bridge_note_net_trace(event);
    }
    // a.run PC409 is an invokevirtual, not necessarily the origin of
    // the NPE. Capture the deepest interpreted frame while it still exists.
    // No heap inspection, argument values or game data are recorded.
    if (ins && ins->mb.clazz && runtime->clazz && runtime->method &&
        utf8_equals_c(ins->mb.clazz->name, "java/lang/NullPointerException")) {
        Runtime *frame = runtime;
        for (unsigned depth = 0; frame && depth < 64; ++depth, frame = frame->parent) {
            if (!frame->clazz || !frame->method ||
                !utf8_equals_c(frame->clazz->name, "a") ||
                !utf8_equals_c(frame->method->name, "run") ||
                !utf8_equals_c(frame->method->descriptor, "()V")) continue;
            const CodeAttribute *caller = frame->method->converted_code;
            const uintptr_t base = caller ? (uintptr_t)caller->code : 0;
            const uintptr_t at = (uintptr_t)frame->pc;
            if (base && at >= base && at - base == 409 &&
                caller->code_length > 409 && jvm_bridge_mod_loop_exception_log_slot()) {
                char event[208];
                snprintf(event, sizeof(event),
                         "nst_login_npe:frame=%.64s.%.48s,pc=%d,depth=%u",
                         utf8_cstr(runtime->clazz->name),
                         utf8_cstr(runtime->method->name), offset, depth);
                jvm_bridge_note_net_trace(event);
            }
            break;
        }
    }
    // NST_X1's a.run catches Exception (PC37..554), sleeps a second,
    // prints it and retries. An uncaught-worker probe cannot see that failure.
    // Restrict this diagnostic to exception paths; never log credentials.
    if (ins && ins->mb.clazz && runtime->clazz && runtime->method &&
        ((utf8_equals_c(runtime->clazz->name, "a") &&
          utf8_equals_c(runtime->method->name, "run") &&
          utf8_equals_c(runtime->method->descriptor, "()V") &&
          offset >= 37 && offset < 554) ||
         (utf8_equals_c(runtime->clazz->name, "ci") &&
          utf8_equals_c(runtime->method->name, "paint") &&
          utf8_equals_c(runtime->method->descriptor, "(Ljavax/microedition/lcdui/Graphics;)V")))) {
        if (jvm_bridge_mod_loop_exception_log_slot()) {
            char event[192];
            snprintf(event, sizeof(event),
                     "nst_ui_exception:class=%s,method=%s,pc=%d,type=%.100s",
                     utf8_cstr(runtime->clazz->name),
                     utf8_cstr(runtime->method->name), offset,
                     utf8_cstr(ins->mb.clazz->name));
            jvm_bridge_note_net_trace(event);
        }
    }
    // The uploaded TrungDucTV Class_bn.run bytecode catches Exception over
    // PCs 49..497. Capture the original exception class BEFORE game code
    // swallows it and displays a generic "cannot connect" dialog.
    // No changes to Java exception control flow or stack are made.
    if (ins && ins->mb.clazz && runtime->clazz && runtime->method &&
        utf8_equals_c(runtime->clazz->name, "Class_bn") &&
        utf8_equals_c(runtime->method->name, "run") &&
        offset >= 49 && offset < 497) {
        const char *stage = offset < 66 ? "open_socket" :
                            offset < 106 ? "open_stream" : "handshake";
        char event[200];
        snprintf(event, sizeof(event),
                 "game_net_exception:stage=%s,pc=%d,type=%s",
                 stage, offset, utf8_cstr(ins->mb.clazz->name));
        jvm_bridge_note_net_trace(event);
    } else if (ins && ins->mb.clazz && runtime->clazz && runtime->method &&
               utf8_equals_c(runtime->method->name, "run") &&
               (utf8_equals_c(runtime->clazz->name, "Class_bq") ||
                utf8_equals_c(runtime->clazz->name, "Class_bj"))) {
        // Game packet-reader and packet-writer threads swallow exceptions.
        // Capture only the original exception type/PC, never packet data.
        char event[192];
        snprintf(event, sizeof(event),
                 "game_net_exception:thread=%s,pc=%d,type=%s",
                 utf8_cstr(runtime->clazz->name), offset,
                 utf8_cstr(ins->mb.clazz->name));
        jvm_bridge_note_net_trace(event);
    } else if (ins && ins->mb.clazz && runtime->clazz && runtime->method &&
               ((utf8_equals_c(runtime->clazz->name, "Class_fq") &&
                 utf8_equals_c(runtime->method->name, "d")) ||
                (utf8_equals_c(runtime->clazz->name, "Class_gv") &&
                 utf8_equals_c(runtime->method->name, "g")))) {
        // The mod's private-server prelude uses java.net.Socket directly.
        // Exception class + bytecode PC exposes the actual Java-8 API gap.
        char event[192];
        snprintf(event, sizeof(event),
                 "mod_prelude_exception:class=%s,pc=%d,type=%s",
                 utf8_cstr(runtime->clazz->name), offset,
                 utf8_cstr(ins->mb.clazz->name));
        jvm_bridge_note_net_trace(event);
    } else if (ins && ins->mb.clazz && runtime->clazz && runtime->method &&
               treo_nso_init_for_runtime(runtime) &&
               ((utf8_equals_c(runtime->clazz->name, "Class_cu") &&
                 (utf8_equals_c(runtime->method->name, "run") ||
                  utf8_equals_c(runtime->method->name, "l"))) ||
                (utf8_equals_c(runtime->clazz->name, "Class_em") &&
                 utf8_equals_c(runtime->method->name, "a")) ||
                (utf8_equals_c(runtime->clazz->name, "Class_cc") &&
                 utf8_equals_c(runtime->method->name, "a")) ||
                (utf8_equals_c(runtime->clazz->name, "Class_ek") &&
                 utf8_equals_c(runtime->method->name, "paint")))) {
        // Class_cu.run catches Exception at PC11..454 then sleeps one
        // second and repeats, hiding the first *real* Java error. This
        // snapshot is exception-only, never the game loop hot path.
        if (jvm_bridge_mod_loop_exception_log_slot()) {
            char event[192];
            snprintf(event, sizeof(event),
                     "mod_ui_exception:class=%s,method=%s,pc=%d,type=%s",
                     utf8_cstr(runtime->clazz->name),
                     utf8_cstr(runtime->method->name), offset,
                     utf8_cstr(ins->mb.clazz->name));
            jvm_bridge_note_net_trace(event);
        }
    }
#endif
    s32 i;
    ExceptionTable *e = ca->exception_table;
    for (i = 0; i < ca->exception_table_length; i++) {

        if (offset >= (e + i)->start_pc
            && offset < (e + i)->end_pc) {
            if (!(e + i)->catch_type) {
                et = e + i;
                index = i;
                break;
            }
            ConstantClassRef *ccr = class_get_constant_classref(runtime->clazz, (e + i)->catch_type);
            JClass *catchClass = classes_load_get_with_clinit(runtime->clazz->jloader, ccr->name, runtime);
            if (instance_of(ins, catchClass)) {
                et = e + i;
                index = i;
                break;
            }
        }
    }
    if (et == NULL) {
        localvar_dispose(runtime);
        push_ref(stack, ins);
        return 0;
    } else {
        push_ref(stack, ins);
#if _JVM_DEBUG_LOG_LEVEL > 3
        jvm_printf("Exception : %s\n", utf8_cstr(ins->mb.clazz->name));
#endif
        runtime->pc = (ca->code + et->handler_pc);
        jit_set_exception_jump_addr(runtime, ca, index);
        return 1;
    }

}

s32 _jarray_check_exception(Instance *arr, s32 index, Runtime *runtime) {
    if (!arr) {
        Instance *exception = exception_create(JVM_EXCEPTION_NULLPOINTER, runtime);
        push_ref(runtime->stack, (__refer) exception);
    } else if (index >= arr->arr_length || index < 0) {
        Instance *exception = exception_create(JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS, runtime);
        push_ref(runtime->stack, (__refer) exception);
    } else {
        return RUNTIME_STATUS_NORMAL;
    }
    return RUNTIME_STATUS_EXCEPTION;
}

void _outofbounds_throw_exception(RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create(JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS, runtime);
    push_ref(runtime->stack, (__refer) exception);
}

void _null_throw_exception(RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create(JVM_EXCEPTION_NULLPOINTER, runtime);
    push_ref(stack, (__refer) exception);
}

void _nosuchmethod_check_exception(c8 const *mn, RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create_str(JVM_EXCEPTION_NOSUCHMETHOD, runtime, mn);
    push_ref(stack, (__refer) exception);
}

void _nosuchfield_check_exception(c8 const *mn, RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create_str(JVM_EXCEPTION_NOSUCHFIELD, runtime, mn);
    push_ref(stack, (__refer) exception);
}

void _arrithmetic_throw_exception(RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create(JVM_EXCEPTION_ARRITHMETIC, runtime);
    push_ref(stack, (__refer) exception);
}

void _checkcast_throw_exception(RuntimeStack *stack, Runtime *runtime) {
    Instance *exception = exception_create(JVM_EXCEPTION_CLASSCAST, runtime);
    push_ref(stack, (__refer) exception);
}


static s32 filterClassName(Utf8String *clsName) {
    if (utf8_indexof_c(clsName, "com/sun") < 0
        && utf8_indexof_c(clsName, "java/") < 0
        && utf8_indexof_c(clsName, "javax/") < 0) {
        return 1;
    }
    return 0;
}

#define check_gc_pause(offset){\
    if (offset < 0) JARBOX_HOT_CHECK(runtime,method,runtime->pc);\
    if (offset < 0 && thrd_info->suspend_count) {\
        \
        runtime->stack->sp = sp;\
        check_suspend_and_pause(runtime);\
    }\
}

s32 invokedynamic_prepare(Runtime *runtime, BootstrapMethod *bootMethod, ConstantInvokeDynamic *cid) {
    // =====================================================================
    //         run bootstrap method java.lang.invoke.LambdaMetafactory
    //
    //         public static CallSite metafactory(
    //                   MethodHandles.Lookup caller,
    //                   String invokedName,
    //                   MethodType invokedType,
    //                   MethodType samMethodType,
    //                   MethodHandle implMethod,
    //                   MethodType instantiatedMethodType
    //                   )
    //          public static CallSite altMetafactory(
    //                   MethodHandles.Lookup caller,
    //                   String invokedName,
    //                   MethodType invokedType,
    //                   MethodType methodType,
    //                   MethodHandle methodImplementation,
    //                   MethodType instantiatedMethodType,
    //                   int flags,
    //                   int markerInterfaceCount,  // IF flags has MARKERS set
    //                   Class... markerInterfaces, // IF flags has MARKERS set
    //                   int bridgeCount,           // IF flags has BRIDGES set
    //                   MethodType... bridges      // IF flags has BRIDGES set
    //                 )
    //
    //          to generate Lambda Class implementation specify interface
    //          and new a callsite
    // =====================================================================
    JClass *clazz = runtime->clazz;
    RuntimeStack *stack = runtime->stack;

    //parper bootMethod parameter
    Instance *lookup = method_handles_lookup_create(runtime, clazz);
    push_ref(stack, lookup); //lookup

    Utf8String *ustr_invokeName = class_get_constant_utf8(clazz, class_get_constant_name_and_type(clazz, cid->nameAndTypeIndex)->nameIndex)->utfstr;
    Instance *jstr_invokeName = jstring_create(ustr_invokeName, runtime);
    push_ref(stack, jstr_invokeName); //invokeName

    Utf8String *ustr_invokeType = class_get_constant_utf8(clazz, class_get_constant_name_and_type(clazz, cid->nameAndTypeIndex)->typeIndex)->utfstr;
    Instance *mt_invokeType = method_type_create(runtime, clazz->jloader, ustr_invokeType);
    push_ref(stack, mt_invokeType); //invokeMethodType

    //other bootMethod parameter

    //if bootMethod->num_bootstrap_arguments <= 3 call metafactory, if >3 call altMetafactory.
    Instance *more_args = NULL;
    s32 args_cnt = bootMethod->num_bootstrap_arguments;
    static const s32 ALT_PARA = 3;
    if (args_cnt > ALT_PARA) {
        Utf8String *ustr = utf8_create_c(STR_INS_JAVA_LANG_OBJECT);
        more_args = jarray_create_by_type_name(runtime, args_cnt, ustr, clazz->jloader);
        utf8_destroy(ustr);

        push_ref(stack, more_args);
    }
    s32 i;
    for (i = 0; i < args_cnt; i++) {
        ConstantItem *item = class_get_constant_item(clazz, bootMethod->bootstrap_arguments[i]);
        switch (item->tag) {
            case CONSTANT_METHOD_TYPE: {
                ConstantMethodType *cmt = (ConstantMethodType *) item;
                Utf8String *arg = class_get_constant_utf8(clazz, cmt->descriptor_index)->utfstr;
                Instance *mt = method_type_create(runtime, clazz->jloader, arg);
                if (args_cnt <= ALT_PARA) {
                    push_ref(stack, mt);
                } else {
                    jarray_set_field(more_args, i, (s64) (intptr_t) mt);
                }
                break;
            }
            case CONSTANT_STRING_REF: {
                ConstantStringRef *csr = (ConstantStringRef *) item;
                Utf8String *arg = class_get_constant_utf8(clazz, csr->stringIndex)->utfstr;
                Instance *spec = jstring_create(arg, runtime);
                if (args_cnt <= ALT_PARA) {
                    push_ref(stack, spec);
                } else {
                    jarray_set_field(more_args, i, (s64) (intptr_t) spec);
                }
                break;
            }
            case CONSTANT_METHOD_HANDLE: {
                ConstantMethodHandle *cmh = (ConstantMethodHandle *) item;
                MethodInfo *mip = find_methodInfo_by_methodref(clazz, cmh->reference_index, runtime);
                Instance *mh = method_handle_create(runtime, mip, cmh->reference_kind);
                if (args_cnt <= ALT_PARA) {
                    push_ref(stack, mh);
                } else {
                    jarray_set_field(more_args, i, (s64) (intptr_t) mh);
                }
                break;
            }
            case CONSTANT_INTEGER: {
                ConstantInteger *ci = (ConstantInteger *) item;
                push_int(stack, ci->value);
                s32 ret = execute_method_impl(runtime->jvm->shortcut.int_valueOf, runtime);
                if (ret != RUNTIME_STATUS_NORMAL) {
                    _null_throw_exception(stack, runtime);
                    return RUNTIME_STATUS_EXCEPTION;
                }
                if (args_cnt <= ALT_PARA) {
                } else {
                    Instance *ins = pop_ref(stack);
                    jarray_set_field(more_args, i, (s64) (intptr_t) ins);
                }
                break;
            }
            default: {
                jvm_printf("invokedynamic para parse error. para type: %d", item->tag);

                if (args_cnt <= ALT_PARA) {
                    StackEntry entry;
                    entry.lvalue = 0;
                    entry.rvalue = NULL;
                    push_entry(stack, &entry);
                } else {
                    jarray_set_field(more_args, i, 0);
                }
            }
        }

    }

    //get bootmethod
    MethodInfo *boot_m = find_methodInfo_by_methodref(clazz, class_get_method_handle(clazz, bootMethod->bootstrap_method_ref)->reference_index, runtime);
    if (!boot_m) {
        ConstantMethodRef *cmr = class_get_constant_method_ref(clazz, class_get_method_handle(clazz, bootMethod->bootstrap_method_ref)->reference_index);
        _nosuchmethod_check_exception(utf8_cstr(cmr->name), stack, runtime);
        return RUNTIME_STATUS_EXCEPTION;
    } else {
        s32 ret = execute_method_impl(boot_m, runtime);
        if (ret == RUNTIME_STATUS_NORMAL) {
            MethodInfo *finder = find_methodInfo_by_name_c("org/mini/vm/LambdaUtil",
                                                           "getMethodInfoHandle",
                                                           "(Ljava/lang/invoke/CallSite;)J", NULL,
                                                           runtime);
            if (!finder) {
                _nosuchmethod_check_exception("getMethodInfoHandle", stack, runtime);
                return RUNTIME_STATUS_EXCEPTION;
            } else {
                //run finder to convert calsite.target(MethodHandle) to MethodInfo * pointer
                ret = execute_method_impl(finder, runtime);
                if (ret == RUNTIME_STATUS_NORMAL) {
                    MethodInfo *make = (MethodInfo *) (intptr_t) pop_long(stack);
                    bootMethod->make = make;
                }
            }
        } else {
            return ret;
        }
    }
    return RUNTIME_STATUS_NORMAL;
}

s32 checkcast(Runtime *runtime, Instance *ins, s32 typeIdx) {

    JClass *clazz = runtime->clazz;
    if (ins != NULL) {
        if (ins->mb.type == MEM_TYPE_INS) {
            JClass *other = getClassByConstantClassRef(clazz, typeIdx, runtime);
            if (instance_of(ins, other)) {
                return 1;
            }
        } else if (ins->mb.type == MEM_TYPE_ARR) {
            Utf8String *utf = class_get_constant_classref(clazz, typeIdx)->name;
            u8 ch = utf8_char_at(utf, 1);
            if (getDataTypeIndex(ch) == ins->mb.clazz->mb.arr_type_index) {
                return 1;
            }
        } else if (ins->mb.type == MEM_TYPE_CLASS) {
            Utf8String *utf = class_get_constant_classref(clazz, typeIdx)->name;
            if (utf8_equals_c(utf, STR_CLASS_JAVA_LANG_CLASS)) {
                return 1;
            }
        }
    } else {
        return 1;
    }
    return 0;
}

/**
 * Store the method call parameters from the stack into the method's local variables.
 * Before calling a method, the parent program pushes the function parameters onto the stack.
 * When the method is called, the parameters from the stack need to be stored in the local variables.
 * @param method  Method being called
 * @param father  Runtime of the parent
 * @param son     Runtime of the child
 */
static inline void _synchronized_lock_method(MethodInfo *method, Runtime *runtime) {
    //synchronized process
    if (!jdwp_is_ignore_sync(runtime->jvm->jdwpserver)) {
        if (method->is_static) {
            runtime->lock = (MemoryBlock *) runtime->clazz;
        } else {
            runtime->lock = (MemoryBlock *) localvar_getRefer(runtime->localvar, 0);
        }
        jthread_lock(runtime->lock, runtime);
    }
}

static inline void _synchronized_unlock_method(MethodInfo *method, Runtime *runtime) {
    //synchronized process
    if (!jdwp_is_ignore_sync(runtime->jvm->jdwpserver)) {
        jthread_unlock(runtime->lock, runtime);
        runtime->lock = NULL;
    }
}

/**
 *    only static and special can be optimize , invokevirtual and invokeinterface may called by diff instance
 * @param subm
 * @param parent_method_code
 */
static inline void _optimize_empty_method_call(MethodInfo *subm, CodeAttribute *parent_ca, u8 *parent_method_code) {
    // An empty method can still trigger <clinit> or acquire a monitor.
    // Never erase those observable side effects during first-use linking.
    if (subm->_this_class->status < CLASS_STATUS_CLINITED || subm->is_sync) return;
    CodeAttribute *ca = subm->converted_code;
#ifndef TREO_IOS_GAME_JIT
    u8 *parent_jit_code = &parent_ca->bytecode_for_jit[parent_method_code - parent_ca->code];
#endif
    if (ca && ca->code_length == 1 && *ca->code == op_return) {//empty method, do nothing
        s32 paras = subm->para_slots;//

        if (paras == 0) {
            *parent_method_code = op_nop;
            *(parent_method_code + 1) = op_nop;
            *(parent_method_code + 2) = op_nop;

#ifndef TREO_IOS_GAME_JIT
            *parent_jit_code = op_nop;
            *(parent_jit_code + 1) = op_nop;
            *(parent_jit_code + 2) = op_nop;
#endif
        } else if (paras == 1) {
            *parent_method_code = op_pop;
            *(parent_method_code + 1) = op_nop;
            *(parent_method_code + 2) = op_nop;

#ifndef TREO_IOS_GAME_JIT
            *parent_jit_code = op_pop;
            *(parent_jit_code + 1) = op_nop;
            *(parent_jit_code + 2) = op_nop;
#endif
        } else if (paras == 2) {
            *parent_method_code = op_pop2;
            *(parent_method_code + 1) = op_nop;
            *(parent_method_code + 2) = op_nop;

#ifndef TREO_IOS_GAME_JIT
            *parent_jit_code = op_pop2;
            *(parent_jit_code + 1) = op_nop;
            *(parent_jit_code + 2) = op_nop;
#endif
        }
    }
}


static inline s32 _optimize_inline_getter(JClass *clazz, s32 cfrIdx, Runtime *runtime) {

    RuntimeStack *stack = runtime->stack;
    FieldInfo *fi = class_get_constant_fieldref(clazz, cfrIdx)->fieldInfo;
    if (!fi) {
        ConstantFieldRef *cfr = class_get_constant_fieldref(clazz, cfrIdx);
        fi = find_fieldInfo_by_fieldref(clazz, cfr->item.index, runtime);
        cfr->fieldInfo = fi;
        if (!fi) {
            _nosuchfield_check_exception(utf8_cstr(cfr->name), runtime->stack, runtime);
            return RUNTIME_STATUS_EXCEPTION;
        }
    }
    Instance *fins = pop_ref(stack);
    if (!fins) {
        _null_throw_exception(stack, runtime);
        return RUNTIME_STATUS_EXCEPTION;
    }
    if (fi->_this_class->status < CLASS_STATUS_CLINITED) {
        class_clinit(fi->_this_class, runtime);
    }
    if (fi->isrefer) {
        push_ref(stack, *((__refer *) (getInstanceFieldPtr(fins, fi))));
    } else {
        // check variable type to determine s64/s32/f64/f32
        s32 data_bytes = fi->datatype_bytes;
        switch (data_bytes) {
            case 4: {
                push_int(stack, *((s32 *) (getInstanceFieldPtr(fins, fi))));
                break;
            }
            case 1: {
                push_int(stack, *((s8 *) (getInstanceFieldPtr(fins, fi))));
                break;
            }
            case 8: {
                push_long(stack, *((s64 *) (getInstanceFieldPtr(fins, fi))));
                break;
            }
            case 2: {
                if (fi->datatype_idx == DATATYPE_JCHAR) {
                    push_int(stack, *((u16 *) (getInstanceFieldPtr(fins, fi))));
                } else {
                    push_int(stack, *((s16 *) (getInstanceFieldPtr(fins, fi))));
                }
                break;
            }
            default: {
                break;
            }
        }
    }
    return RUNTIME_STATUS_NORMAL;
}

static inline s32 _optimize_inline_setter(JClass *clazz, s32 cfrIdx, Runtime *runtime) {

    RuntimeStack *stack = runtime->stack;
    FieldInfo *fi = class_get_constant_fieldref(clazz, cfrIdx)->fieldInfo;
    if (!fi) {
        ConstantFieldRef *cfr = class_get_constant_fieldref(clazz, cfrIdx);
        fi = find_fieldInfo_by_fieldref(clazz, cfr->item.index, runtime);
        cfr->fieldInfo = fi;
        if (!fi) {
            _nosuchfield_check_exception(utf8_cstr(cfr->name), runtime->stack, runtime);
            return RUNTIME_STATUS_EXCEPTION;
        }
    }

    if (fi->_this_class->status < CLASS_STATUS_CLINITED) {
        class_clinit(fi->_this_class, runtime);
    }
    if (fi->isrefer) {
        __refer v = pop_ref(stack);
        Instance *fins = pop_ref(stack);
        if (!fins) {
            _null_throw_exception(stack, runtime);
            return RUNTIME_STATUS_EXCEPTION;
        }
        *((__refer *) (getInstanceFieldPtr(fins, fi))) = v;
    } else {
        // check variable type to determine s64/s32/f64/f32
        s32 data_bytes = fi->datatype_bytes;
        switch (data_bytes) {
            case 4: {
                s32 v = pop_int(stack);
                Instance *fins = pop_ref(stack);
                if (!fins) {
                    _null_throw_exception(stack, runtime);
                    return RUNTIME_STATUS_EXCEPTION;
                }
                *((s32 *) (getInstanceFieldPtr(fins, fi))) = v;
                break;
            }
            case 1: {
                s32 v = pop_int(stack);
                Instance *fins = pop_ref(stack);
                if (!fins) {
                    _null_throw_exception(stack, runtime);
                    return RUNTIME_STATUS_EXCEPTION;
                }
                *((s8 *) (getInstanceFieldPtr(fins, fi))) = v;
                break;
            }
            case 8: {
                s64 v = pop_long(stack);
                Instance *fins = pop_ref(stack);
                if (!fins) {
                    _null_throw_exception(stack, runtime);
                    return RUNTIME_STATUS_EXCEPTION;
                }
                *((s64 *) (getInstanceFieldPtr(fins, fi))) = v;
                break;
            }
            case 2: {
                s32 v = pop_int(stack);
                Instance *fins = pop_ref(stack);
                if (!fins) {
                    _null_throw_exception(stack, runtime);
                    return RUNTIME_STATUS_EXCEPTION;
                }
                *((u16 *) (getInstanceFieldPtr(fins, fi))) = v;
                break;
            }
            default: {
                break;
            }
        }
    }
    return RUNTIME_STATUS_NORMAL;
}



#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
/*
 * Read-only first-frame diagnosis for the TrungDucTV NSO Canvas. Observe
 * the actual reference in class-owned field storage; do not fabricate it.
 * Called only by this JAR's constructor/first-paint or exact setter.
 */
extern void jvm_bridge_note_nso_init_trace(const char *detail);
static void treo_nso_inspect_delegate(Runtime *rt, const char *stage,
                                       Instance *canvas_override, Instance *arg) {
    JClass *ek = classes_get_c(rt->jvm, NULL, "Class_ek");
    if (!ek && rt->clazz && rt->clazz->jloader)
        ek = classes_get_c(rt->jvm, rt->clazz->jloader, "Class_ek");
    // Some modded MIDlets are defined by a non-boot class loader.
    // The live receiver is authoritative for setter/paint probes.
    if (!ek && canvas_override && canvas_override->mb.clazz &&
        utf8_equals_c(canvas_override->mb.clazz->name, "Class_ek"))
        ek = canvas_override->mb.clazz;
    if (!ek || ek->status < CLASS_STATUS_PREPARED) {
        char msg[96];
        snprintf(msg, sizeof(msg), "%s:Class_ek_unprepared", stage);
        jvm_bridge_note_nso_init_trace(msg);
        return;
    }
    FieldInfo *static_canvas = NULL, *delegate = NULL;
    for (int i = 0; i < ek->fieldPool.field_used; ++i) {
        FieldInfo *f = &ek->fieldPool.field[i];
        if ((f->access_flags & ACC_STATIC) &&
            utf8_equals_c(f->name, "a") &&
            utf8_equals_c(f->descriptor, "LClass_ek;"))
            static_canvas = f;
        if (!(f->access_flags & ACC_STATIC) &&
            utf8_equals_c(f->name, "b") &&
            utf8_equals_c(f->descriptor, "LClass_bv;"))
            delegate = f;
    }
    Instance *canonical = static_canvas && ek->field_static
        ? getFieldRefer(getStaticFieldPtr(static_canvas)) : NULL;
    Instance *canvas = canvas_override ? canvas_override : canonical;
    Instance *value = NULL;
    int field_ok = 0;
    if (canvas && delegate && canvas->mb.type == MEM_TYPE_INS &&
        canvas->mb.clazz == ek && delegate->offset_instance >= 0 &&
        ek->field_instance_len >= (s32)sizeof(__refer) &&
        delegate->offset_instance <= ek->field_instance_len - (s32)sizeof(__refer)) {
        field_ok = 1;
        value = getFieldRefer(getInstanceFieldPtr(canvas, delegate));
    }
    char msg[256];
    snprintf(msg, sizeof(msg),
             "%s:canvas=%p,static=%p,b=%p,arg=%p,off=%d,len=%d,valid=%d",
             stage, (void *)canvas, (void *)canonical, (void *)value,
             (void *)arg, delegate ? delegate->offset_instance : -1,
             ek->field_instance_len, field_ok);
    jvm_bridge_note_nso_init_trace(msg);
}
#endif


#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
static inline void treo_nso_trace_cu_invokespecial(Runtime *rt, int probe,
                               ConstantMethodRef *ref, MethodInfo *selected,
                               const char *phase) {
    if (probe != 2 || !ref || !ref->clsName || !ref->name ||
        !utf8_equals_c(ref->clsName, "Class_cu") ||
        !utf8_equals_c(ref->name, "<init>")) return;
    char msg[260];
    snprintf(msg, sizeof(msg),
             "%s:cp_cls=%s,actual_cls=%s,method=%s,code_len=%d,pc=%ld",
             phase, utf8_cstr(ref->clsName),
             selected && selected->_this_class ?
                 utf8_cstr(selected->_this_class->name) : "NULL",
             selected && selected->name ? utf8_cstr(selected->name) : "NULL",
             selected && selected->converted_code ?
                 (int)selected->converted_code->code_length : -1,
             rt->pc && rt->method && rt->method->converted_code ?
                 (long)(rt->pc - rt->method->converted_code->code) : -1L);
    jvm_bridge_note_nso_init_trace(msg);
}
#endif
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && !defined(TREO_VM_REF_LEAF_DISABLED) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL == 0 && !TREO_VM_PAINT_SAMPLE
// Only already-linked, same-class, nonvolatile reference fields. Do not
// resolve a field or trigger initialization on the fast path. The object
// value is never cached: read the current JVM's static slot on every call.
static inline int jarbox_try_ref_leaf(MethodInfo *method, Runtime *caller) {
    const u32 shape = method->treo_ref_leaf;
    JClass *cl = method->_this_class;
    const u16 cp = (u16)shape;
    if (!cp || cp >= cl->constant_item_count || !cl->constant_item_ptr) return 0;
    ConstantItem *item = class_get_constant_item(cl, cp);
    if (!item || item->tag != CONSTANT_FIELD_REF) return 0;
    FieldInfo *fi = ((ConstantFieldRef *)item)->fieldInfo;
    if (!fi || fi->_this_class != cl || !(fi->access_flags & ACC_STATIC) ||
        !fi->isrefer || fi->isvolatile || (fi->access_flags & ACC_VOLATILE) ||
        !cl->field_static || cl->field_static_len < (s32)sizeof(__refer) ||
        fi->offset > cl->field_static_len - (s32)sizeof(__refer)) return 0;
    c8 *address = getStaticFieldPtr(fi);
    // Packed or unusual field layouts stay on the ordinary interpreter.
    if ((uintptr_t)address % _Alignof(__refer)) return 0;
    RuntimeStack *stack = caller->stack;
    CodeAttribute *ca = method->converted_code;
    const s32 used = (s32)(stack->sp - stack->store);
    if (!ca || used < 0 || used >= stack->max_size ||
        ca->max_stack > stack->max_size - used) return 0;
    // Preserve BOTH getstatic operations of the nonnull lazy branch.
    // No intervening Java call or safepoint; no reference retained in cache.
    __refer value = __atomic_load_n((__refer *)address, __ATOMIC_RELAXED);
    if (shape & UINT32_C(0x10000)) {
        if (!value) return 0;
        value = __atomic_load_n((__refer *)address, __ATOMIC_RELAXED);
    }
    push_ref(stack, value);
    return 1;
}
#endif

#if ((defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__) || defined(JARBOX_HOST_INTRINSIC_TEST)) && defined(TREO_VM_CHAR_LEAF_EXPERIMENT) && TREO_VM_CHAR_LEAF_EXPERIMENT && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL == 0 && !TREO_VM_PAINT_SAMPLE && !defined(__JVM_DEBUG__)
#include "jarbox_char_leaf.h"
#define JARBOX_CHAR_LEAF 1
#else
#define JARBOX_CHAR_LEAF 0
#endif

#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
#include "jarbox_desktop_headless.h"
#endif
#if __JVM_OS_IOS__
/* Receiver is rooted on the running Java stack. Only sample canonical player;
 * do not dereference nested mutable references or retain heap pointers. */
static FieldInfo *jbc_field(JClass *cl,const char *name,const char *desc,int is_static) {
    if(!cl || cl->status<CLASS_STATUS_PREPARED)return NULL;
    for(int k=0;k<cl->fieldPool.field_used;k++) {
        FieldInfo *f=&cl->fieldPool.field[k];
        if(!!(f->access_flags&ACC_STATIC)==is_static && utf8_equals_c(f->name,name) &&
           utf8_equals_c(f->descriptor,desc))return f;
    }
    return NULL;
}
static void jbc_player_sample(Runtime *r,MethodInfo *method) {
    if(!r->jvm->session || r->thrd_info->is_stop ||
       (method->game_health_role&15u)!=JBH_CHARACTER || method->is_static)return;
    JarBoxTreoState *s=&r->jvm->session->treo_state;
    JarBoxGameHealth *h=&s->game_health;
    if(!h->exact_nick || h->profile!=2 || jbh_owned_role(h,method->game_health_role)!=JBH_CHARACTER)return;
    uint64_t ms=jbh_now_ns()/UINT64_C(1000000);
    if(!jbc_due(&s->combat_recorder,ms))return;
    JClass *cl=method->_this_class;
    Instance *actor=localvar_getRefer(r->localvar,0);
    if(!actor || actor->mb.type!=MEM_TYPE_INS || actor->mb.clazz!=cl || !cl->field_static)return;
    FieldInfo *canonical=jbc_field(cl,"a6","LClass_hda;",1);
    if(!canonical || getFieldRefer(getStaticFieldPtr(canonical))!=actor)return;
    if(!jbc_begin(&s->combat_recorder,ms))return;
    JarBoxCombatRow row={.ms=ms,.mode=jarbox_treo_mode_get(s)};
    FieldInfo *f;
#define JBC_READ_INT(n,member,bit) do { \
    f=jbc_field(cl,n,"I",0); \
    if(f && f->offset_instance>=0 && cl->field_instance_len>=(s32)sizeof(s32) && \
       f->offset_instance<=cl->field_instance_len-(s32)sizeof(s32)) { \
        row.member=(s32)getFieldInt(getInstanceFieldPtr(actor,f));row.valid|=bit; \
    } \
} while(0)
#define JBC_READ_REF(n,d,bit) do { \
    f=jbc_field(cl,n,d,0); \
    if(f && f->offset_instance>=0 && cl->field_instance_len>=(s32)sizeof(__refer) && \
       f->offset_instance<=cl->field_instance_len-(s32)sizeof(__refer)) { \
        row.valid|=bit;if(getFieldRefer(getInstanceFieldPtr(actor,f)))row.refs|=bit; \
    } \
} while(0)
    JBC_READ_INT("s6",s6,JBC_S6);JBC_READ_INT("o",o,JBC_O);
    JBC_READ_INT("aa",hp,JBC_HP);JBC_READ_INT("j",x,JBC_X);JBC_READ_INT("k",y,JBC_Y);
    JBC_READ_REF("fa","LClass_hsh;",JBC_FA);JBC_READ_REF("ez","LClass_hd;",JBC_EZ);
    JBC_READ_REF("cs","LClass_hze;",JBC_CS);JBC_READ_REF("cw","LClass_hda;",JBC_CW);
    JBC_READ_REF("ca","LClass_hnh;",JBC_CA);
#undef JBC_READ_INT
#undef JBC_READ_REF
#define JBC_LOAD(dst,src) row.dst=__atomic_load_n(&h->src,__ATOMIC_RELAXED)
    JBC_LOAD(world,world_ticks);JBC_LOAD(auto_calls,auto_calls);
    JBC_LOAD(ready,auto_gate_ready.count);JBC_LOAD(blocked,auto_gate_blocked.count);
    JBC_LOAD(service,combat_service_return.count);JBC_LOAD(direct_a,combat_auto_a.count);
    JBC_LOAD(direct_n,combat_auto_n.count);JBC_LOAD(q,skill_q_return.count);
    JBC_LOAD(e4_blocked,combat_e4_blocked.count);JBC_LOAD(rx,rx_ops);JBC_LOAD(tx,tx_ops);
    JBC_LOAD(terminal,rx_terminal.count);JBC_LOAD(tx_error,tx_terminal.count);
    JBC_LOAD(conn_ok,connects_ok);JBC_LOAD(conn_fail,connects_failed);
    JBC_LOAD(map_stamp,map_id.last);JBC_LOAD(loading_on,map_loading_on.last);JBC_LOAD(loading_off,map_loading_off.last);
    JBC_LOAD(fs_stamp,combat_fs.last);JBC_LOAD(bang_stamp,combat_bang.last);
#undef JBC_LOAD
    jbc_record_locked(&s->combat_recorder,row);
    /* The ring is only a live summary. Send every aggregate sample to the
     * existing flight journal queue, with the immutable owner token. */
    extern void jarbox_flight_combat_sample(uint64_t token,const char *line);
    char line[1536]={0};size_t used=0;
    jbc_row_text(line,sizeof(line),&used,"combat_sample",&row);
    if(used && line[used-1]=='\n')line[used-1]=0;
    jarbox_flight_combat_sample(r->jvm->session->token,line);
}
static inline void jbh_completed(Runtime *r,unsigned role) {
    if (!role || !r->jvm->session) return;
    JarBoxTreoState *s=&r->jvm->session->treo_state;
    jbh_note(&s->game_health,role);
    JarBoxBackgroundTrace *t=role==JBH_WORLD?&s->health_world_trace:
        role==JBH_AUTO_CALLER?&s->health_auto_trace:NULL;
    if(t && jarbox_background_enabled(t))
        jarbox_background_note_interval(t,clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW),0);
}
static inline void jbh_after_call(Runtime *r,MethodInfo *caller,int ret) {
    unsigned tag=caller->game_health_role;
    if(!(tag&15u) || !r->jvm->session || r->thrd_info->is_stop) return;
    unsigned kind=tag&15u;
    if(kind!=JBH_AUTO_CALLER && kind!=JBH_SCREEN_CALLER && kind!=JBH_CHARACTER &&
       kind!=JBH_COMBAT_AUTO_A && kind!=JBH_COMBAT_AUTO_N)return;
    CodeAttribute *ca=caller->converted_code;
    if(!ca || !ca->code)return;
    uintptr_t pc=(uintptr_t)r->pc, base=(uintptr_t)ca->code;
    if(pc<base || pc-base>=ca->code_length)return;
    JarBoxGameHealth *h=&r->jvm->session->treo_state.game_health;
    const unsigned site=(unsigned)(pc-base);
    if(h->exact_nick && ((kind==JBH_AUTO_CALLER && (site==13 || (site==550 && ret))) ||
                         (kind==JBH_CHARACTER && site==364))) {
        int boolean_result=-1;
        if(!ret && kind==JBH_AUTO_CALLER && site==13 && stack_size(r->stack)>0)
            boolean_result=r->stack->sp[-1].ivalue;
        jbh_nick_call_observe(h,tag,site,ret==RUNTIME_STATUS_NORMAL,boolean_result,
                            clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)/UINT64_C(1000000));
    }
    if(h->exact_nick && ((kind==JBH_COMBAT_AUTO_A && (site==2209 || site==2266)) ||
                        (kind==JBH_COMBAT_AUTO_N && site==2793))) {
        int result=-1;
        if(!ret && kind==JBH_COMBAT_AUTO_A && site==2209 && stack_size(r->stack)>0)
            result=r->stack->sp[-1].ivalue;
        jbh_combat_call(h,kind,site,!ret,result,jbh_now_ns()/UINT64_C(1000000));
    }
    if(!ret)jbh_completed(r,jbh_call_role(h,tag,site));
}
static inline uint64_t jbh_now_ms(void) {
    return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)/UINT64_C(1000000);
}
static inline void jbh_static_write(Runtime *r,MethodInfo *m,FieldInfo *f,int value) {
    if(!r->jvm->session || !r->jvm->session->treo_state.game_health.exact_nick)return;
    int pc=-1;CodeAttribute *ca=m->converted_code;
    if(ca && ca->code && (uintptr_t)r->pc>=(uintptr_t)ca->code &&
       (uintptr_t)r->pc-(uintptr_t)ca->code<ca->code_length)
        pc=(int)((uintptr_t)r->pc-(uintptr_t)ca->code);
    jbh_field_note(&r->jvm->session->treo_state.game_health,f->game_health_field,value,jbh_now_ms(),pc);
}
#define JBH_STATIC_WRITE(r,m,f,value) do { if((f)->game_health_field)jbh_static_write((r),(m),(f),(value)); } while(0)
#define JBH_AFTER_CALL(r,m,ret) do { if ((m)->game_health_role) jbh_after_call((r),(m),(ret)); } while(0)
#else
#define JBH_AFTER_CALL(r,m,ret) ((void)0)
#define JBH_STATIC_WRITE(r,m,f,value) ((void)0)
#endif
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
/* Wrap the original implementation to cover early returns as well as its
 * normal cleanup path. Only the desktop research build includes this. */
static s32 startup_probe_inner(MethodInfo *method, Runtime *pruntime);
s32 execute_method_impl(MethodInfo *method, Runtime *pruntime) {
    extern unsigned jarbox_lab_startup_begin(MethodInfo *,Runtime *,uint64_t *,uint64_t *);
    extern void jarbox_lab_startup_end(MethodInfo *,unsigned,uint64_t,uint64_t,int);
    uint64_t wall=0,cpu=0;
    unsigned kind=jarbox_lab_startup_begin(method,pruntime,&wall,&cpu);
    s32 result=startup_probe_inner(method,pruntime);
    if(kind)jarbox_lab_startup_end(method,kind,wall,cpu,result);
    return result;
}
static s32 startup_probe_inner(MethodInfo *method, Runtime *pruntime) {
#else
s32 execute_method_impl(MethodInfo *method, Runtime *pruntime) {
#endif
#if __JVM_OS_IOS__
    unsigned jbh_diag_role=0;int jbh_diag_arg=-1;
    if((method->game_health_role&15u)>=JBH_ROUTE && pruntime && pruntime->jvm->session &&
       !pruntime->thrd_info->is_stop) {
        JarBoxGameHealth *h=&pruntime->jvm->session->treo_state.game_health;
        if(h->exact_nick) {
            jbh_diag_role=jbh_owned_role(h,method->game_health_role);
            if((jbh_diag_role==JBH_ROUTE || jbh_diag_role==JBH_MAP_WAIT) &&
               method->is_static && method->para_slots==1 && stack_size(pruntime->stack)>0)
                jbh_diag_arg=pruntime->stack->sp[-1].ivalue;
            JarBoxHealthEvent *e=jbh_diag_role==JBH_ROUTE?&h->route_begin:
                jbh_diag_role==JBH_MAP_WAIT?&h->map_wait_begin:
                jbh_diag_role==JBH_STONE_SUBMIT?&h->stone_submit_begin:
                jbh_diag_role==JBH_STONE_REPLY?&h->stone_reply_begin:NULL;
            if(e)jbh_mark(e,jbh_now_ms(),jbh_diag_arg);
        }
    }
#endif
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    extern _Atomic int jarbox_lab_trace_enabled;
    extern int jarbox_lab_effect_enabled;
    extern void jarbox_lab_method_enter(MethodInfo *, Runtime *);
    extern void jarbox_lab_liveness_note(unsigned kind);
    extern int jarbox_lab_latency_enter(MethodInfo *, Runtime *);
    extern void jarbox_lab_latency_leave(int,int,Runtime *);
    extern void jarbox_lab_latency_array(Runtime *,Instance *,int,int,int);
    int lab_latency_event=jarbox_lab_latency_enter(method,pruntime);
    if(jarbox_lab_effect_enabled){
        unsigned role=desktop_liveness_role(method);
        if(role==2&&pruntime&&pruntime->method&&desktop_liveness_role(pruntime->method)==3)jarbox_lab_liveness_note(1);
        else if(role==4)jarbox_lab_liveness_note(2);
    }
    if (atomic_load_explicit(&jarbox_lab_trace_enabled,memory_order_relaxed)) jarbox_lab_method_enter(method, pruntime);
#endif
    JARBOX_HOT_CHECK(pruntime,method,NULL);
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    if(desktop_map_leaf(method,pruntime)||desktop_graphics_leaf(method,pruntime))return RUNTIME_STATUS_NORMAL;
#endif
#if defined(JARBOX_HOST_GLYPH_LOOP_TEST)
    if(jbg_fixture_sink_return(method,pruntime))return RUNTIME_STATUS_NORMAL;
#endif
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
    // These server/mod notices are drawn by Class_cu.d(String), from
    // Class_fq.d or Class_gv.g. A popup can be a server-supplied message
    // or a local failure fallback. The caller PC disambiguates them,
    // without observing or logging text, request bytes, host or identity.
    const int mod_diag = treo_nso_init_for_runtime(pruntime);
    const u16 caller_roles = mod_diag && pruntime->clazz && pruntime->method ?
        treo_mod_diag_roles(pruntime->method) : 0;
    if ((caller_roles & TREO_DIAG_NOTICE_CALLER) &&
        (treo_mod_diag_roles(method) & TREO_DIAG_NOTICE) &&
        jvm_bridge_mod_protocol_note_slot()) {
        CodeAttribute *caller_code = pruntime->method->converted_code;
        const long caller_pc = caller_code && caller_code->code &&
            pruntime->pc >= caller_code->code &&
            pruntime->pc < caller_code->code + caller_code->code_length ?
            (long)(pruntime->pc - caller_code->code) : -1L;
        const char *route = "other";
        if (utf8_equals_c(pruntime->clazz->name, "Class_fq")) {
            if (caller_pc == 1761) route = "server_message";
            else if (caller_pc == 1750 || caller_pc == 2583)
                route = "local_fallback";
        } else {
            if (caller_pc == 538) route = "server_message";
            else if (caller_pc == 527 || caller_pc == 600)
                route = "local_fallback";
        }
        char event[168];
        snprintf(event, sizeof(event),
                 "mod_notice_origin:caller=%s.%s,pc=%ld,route=%s",
                 utf8_cstr(pruntime->clazz->name),
                 utf8_cstr(pruntime->method->name), caller_pc, route);
        jvm_bridge_note_net_trace(event);
    }
    // Non-invasive mod-specific call-site breadcrumbs. These four
    // counters let one frozen-screen snapshot distinguish being stuck
    // inside popup update, repaint, serviceRepaints or game-thread sleep.
    // No Java state or packet is read and there is no per-frame text log.
    if (caller_roles & TREO_DIAG_RUN_CALLER) {
        int game_stage = 0;
        if (utf8_equals_c(method->name, "a") &&
            utf8_equals_c(method->descriptor, "()V") &&
            (utf8_equals_c(method->_this_class->name, "Class_em") ||
             utf8_equals_c(method->_this_class->name, "Class_cc")))
            game_stage = 1;
        else if (utf8_equals_c(method->name, "repaint") &&
                 utf8_equals_c(method->descriptor, "()V"))
            game_stage = 2;
        else if (utf8_equals_c(method->name, "serviceRepaints") &&
                 utf8_equals_c(method->descriptor, "()V"))
            game_stage = 3;
        else if (utf8_equals_c(method->name, "sleep") &&
                 utf8_equals_c(method->descriptor, "(J)V") &&
                 utf8_equals_c(method->_this_class->name, "java/lang/Thread"))
            game_stage = 4;
        if (game_stage) jvm_bridge_mod_loop_note_stage(game_stage);
    }
#endif
#if JARBOX_CHAR_LEAF
    // Preserve the ordinary Java String.charAt wrapper and its exceptions.
    // Only an already bound charAt0 native on a valid in-range slice can
    // avoid creating a native frame. No Java calls, allocation or safepoint.
    if (method->is_native && method->native_func==java_lang_String_charAt0 &&
        JARBOX_HOST_INTRINSIC_ALLOWED(pruntime,2u) && pruntime->jvm->session &&
        jarbox_treo_mode_get(&pruntime->jvm->session->treo_state)==1 &&
        !pruntime->jvm->jdwp_enable && !pruntime->thrd_info->is_stop &&
        !pruntime->thrd_info->suspend_count && !treo_game_jit_enabled_fast() &&
        jarbox_try_char_leaf(method,pruntime)) {
        if (++pruntime->thrd_info->jarbox_char_leaf_pending==64) {
            pruntime->thrd_info->jarbox_char_leaf_pending=0;
            __atomic_fetch_add(&pruntime->jvm->session->treo_state.char_leaf_calls,64,__ATOMIC_RELAXED);
        }
        return RUNTIME_STATUS_NORMAL;
    }
#endif
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
#if !defined(TREO_VM_INT_LEAF_DISABLED) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL == 0 && !TREO_VM_PAINT_SAMPLE
    // No JIT, allocation, locking or repeated descriptor matching here.
    // Only the exact static, exception-free leaf patterns classified at load.
    // All Java arguments are already evaluated; preserve normal class-init,
    // debugger, safepoint/stop, stack capacity and JIT fallback semantics.
    const u8 int_leaf = method->treo_int_leaf_kind;
    if (int_leaf && method->_this_class->status >= CLASS_STATUS_CLINITED &&
        !pruntime->jvm->jdwp_enable && !method->breakpoint &&
        !pruntime->thrd_info->is_stop && !pruntime->thrd_info->suspend_count &&
        !treo_game_jit_enabled_fast()) {
        RuntimeStack *caller = pruntime->stack;
        CodeAttribute *leaf_code = method->converted_code;
        const s32 slots = method->para_slots;
        const s32 used = (s32)(caller->sp - caller->store);
        if (leaf_code && slots >= 0 && slots <= 2 && used >= slots &&
            used <= caller->max_size &&
            leaf_code->max_stack <= caller->max_size - used) {
            StackEntry *args = caller->sp - slots;
            const s32 a = slots ? args[0].ivalue : 0;
            const s32 b = slots == 2 ? args[1].ivalue : 0;
            const s32 result = jarbox_int_leaf_eval(int_leaf, a, b);
            caller->sp = args;
            push_int(caller, result);
            // No timer or per-call global counter. Approximate cumulative
            // successful calls; up to 63 unreported per Java thread.
            if (++pruntime->thrd_info->jarbox_int_leaf_pending == 64) {
                pruntime->thrd_info->jarbox_int_leaf_pending = 0;
                if (pruntime->jvm->session)
                    __atomic_fetch_add(&pruntime->jvm->session->treo_state.int_leaf_fast_calls,
                                       64, __ATOMIC_RELAXED);
            }
            return RUNTIME_STATUS_NORMAL;
        }
    }
#endif
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && defined(TREO_VM_DECODED_INT_EXPERIMENT) && TREO_VM_DECODED_INT_EXPERIMENT && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL == 0 && !TREO_VM_PAINT_SAMPLE && !defined(__JVM_DEBUG__)
    // Only prevalidated, straight-line primitive plans. The compact scratch
    // stack is not a Java frame and contains no GC references or safepoints.
    CodeAttribute *decoded = method->converted_code;
    if (decoded && decoded->jarbox_decoded_int_plan &&
        method->_this_class->status >= CLASS_STATUS_CLINITED &&
        !pruntime->jvm->jdwp_enable && !method->breakpoint &&
        !pruntime->thrd_info->is_stop && !pruntime->thrd_info->suspend_count &&
        !treo_game_jit_enabled_fast()) {
        RuntimeStack *caller = pruntime->stack;
        const s32 slots = method->para_slots;
        const s32 used = (s32)(caller->sp - caller->store);
        if (slots >= 0 && slots <= 4 && used >= slots && used <= caller->max_size &&
            decoded->max_stack <= caller->max_size - used) {
            StackEntry *args = caller->sp - slots;
            uint32_t values[4] = {0};
            for (s32 n=0; n<slots; ++n) values[n]=(uint32_t)args[n].ivalue;
            const s32 result = jarbox_decoded_int_eval(decoded->jarbox_decoded_int_plan, values);
            caller->sp = args;
            push_int(caller, result);
            if (++pruntime->thrd_info->jarbox_decoded_int_pending == 64) {
                pruntime->thrd_info->jarbox_decoded_int_pending = 0;
                if (pruntime->jvm->session)
                    __atomic_fetch_add(&pruntime->jvm->session->decoded_int_calls, 64, __ATOMIC_RELAXED);
            }
            return RUNTIME_STATUS_NORMAL;
        }
    }
#endif
#if !defined(TREO_VM_REF_LEAF_DISABLED) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL == 0 && !TREO_VM_PAINT_SAMPLE
    if (method->treo_ref_leaf && method->_this_class->status >= CLASS_STATUS_CLINITED &&
        !pruntime->jvm->jdwp_enable && !method->breakpoint &&
        !pruntime->thrd_info->is_stop && !pruntime->thrd_info->suspend_count &&
        !treo_game_jit_enabled_fast() && jarbox_try_ref_leaf(method, pruntime)) {
        if (++pruntime->thrd_info->jarbox_ref_leaf_pending == 64) {
            pruntime->thrd_info->jarbox_ref_leaf_pending = 0;
            if (pruntime->jvm->session)
                __atomic_fetch_add(&pruntime->jvm->session->treo_state.ref_leaf_fast_calls,
                                   64, __ATOMIC_RELAXED);
        }
        return RUNTIME_STATUS_NORMAL;
    }
#endif
    // Retain game logic inside paint(). For a headless *Canvas* Graphics,
    // certain bundled draw wrappers are already a no-op. Skip only those
    // resolved void calls at the VM boundary, preserving evaluation of args.
    // Existing mode 4 behavior remains; mode 8 uses the guarded raster policy.
    // Offscreen Image graphics, setters/getters, pixel reads, synchronized,
    // native, unfamiliar ABIs and other methods always run normally.
    // The interpreter must use the invoking VM's mode. A global AFK flag
    // would suppress B's bytecode when only A is parked.
    // Deep Treo usually never enters paint at all. Avoid a session-mode
    // load and method classification on every ordinary simulation call.
    // The experimental array fast path still needs the actual mode.
    const int headless_scope = pruntime->thrd_info->jarbox_headless_scope;
    const int treo_paint_mode = (headless_scope || TREO_VM_ARRAY_LOOKUP) &&
        pruntime->jvm && pruntime->jvm->session ?
        jarbox_treo_mode_get(&pruntime->jvm->session->treo_state) : 0;
    const int core_sink = headless_scope && TREO_VM_PAINT_BRIDGE && treo_paint_mode == 1 &&
        jarbox_ninja_core_active(&pruntime->jvm->session->treo_state.ninja_core,treo_paint_mode);
    if (headless_scope && (treo_paint_mode == 4 ||
         (TREO_VM_PAINT_BRIDGE && treo_paint_mode == 8) || core_sink) &&
        method->para_slots >= 4 && method->return_slots == 0 &&
        !method->is_static && !method->is_sync && !method->is_native &&
        method->_this_class->status >= CLASS_STATUS_CLINITED &&
        !pruntime->jvm->jdwp_enable && !pruntime->thrd_info->is_stop &&
        !pruntime->thrd_info->suspend_count && method->breakpoint == NULL && treo_headless_eligible(method) &&
        (!core_sink || __atomic_load_n(&method->treo_afk_kind,__ATOMIC_RELAXED)==3)) {
        RuntimeStack *caller = pruntime->stack;
        StackEntry *args = caller->sp - method->para_slots;
        if (treo_afk_elide_graphics(pruntime, method->_this_class, args->ins,core_sink)) {
            caller->sp = args;
            return RUNTIME_STATUS_NORMAL;
        }
    }

#if TREO_VM_UTF16_FAST
    // For the pure bootstrap predicate only; args were already evaluated.
    // Respect class initialization, thread suspension, and debugger state.
    if (method->para_slots == 1 && method->return_slots == 1 &&
        method->is_static && !method->is_native && !method->is_sync &&
        method->converted_code != NULL && method->breakpoint == NULL &&
        method->_this_class->status >= CLASS_STATUS_CLINITED &&
        !pruntime->jvm->jdwp_enable && !pruntime->thrd_info->is_stop &&
        !pruntime->thrd_info->suspend_count &&
        treo_vm_is_bootstrap_high_surrogate(method)) {
        RuntimeStack *caller = pruntime->stack;
        StackEntry *arg = caller->sp - 1;
        const u16 ch = (u16)arg->ivalue;
        caller->sp = arg;
        push_int(caller, ch >= 0xD800u && ch <= 0xDBFFu);
        treo_vm_utf16_note();
        return RUNTIME_STATUS_NORMAL;
    }
#endif

#elif TREO_VM_ARRAY_LOOKUP
    // Host test only: same session policy, with fixture-only family admission.
    const int treo_paint_mode=pruntime->jvm->session ?
        jarbox_treo_mode_get(&pruntime->jvm->session->treo_state) : 0;
#endif
#if TREO_VM_ARRAY_LOOKUP

#if TREO_VM_ARRAY_LOOKUP_DIAG
    // Track candidate calls even if the fast-path safety preconditions reject
    // the method before the exact bytecode matcher is ever reached.
    if (treo_paint_mode == 8 && method->para_slots == 2 &&
        method->return_slots == 1 && method->is_static)
        treo_array_diag_note(8); // broader arity gate; before code length
    if (treo_paint_mode == 8 && method->para_slots == 2 &&
        method->return_slots == 1 && method->is_static &&
        method->converted_code && method->converted_code->code &&
        method->converted_code->code_length == 17) {
        const u8 *diagnostic_code = method->converted_code->code;
        treo_array_diag_note(0); // plausible 17-byte static (II)->int
        if (diagnostic_code[3] == op_iload_1 &&
            diagnostic_code[7] == op_imul &&
            diagnostic_code[10] == op_iaload) {
            treo_array_diag_note(1); // loose signature (preserves actual bytes)
            treo_array_diag_capture(method, diagnostic_code);
        }
        if (treo_vm_matches_array_lookup(method))
            treo_array_diag_note(2); // complete structural and handler match
    }
#endif
    // Only a fully initialized, resolved, in-bounds int[] read takes the fast
    // path. Null/OOB, uninitialized fields, debugger, suspension and other
    // rare conditions retain the original exception and Java semantics.
#if TREO_VM_ARRAY_LOOKUP_DESKTOP
    /* Desktop q3 uses desktop_map_leaf() above, which replays the array
       reference lane. Never fall through to the older shortcut here. */
    const int lookup_mode1=0;
    const int lookup_legacy=0;
#else
    const int lookup_mode1=TREO_VM_ARRAY_LOOKUP_MODE1 && treo_paint_mode==1 &&
        JARBOX_HOST_INTRINSIC_ALLOWED(pruntime,1u) &&
        jarbox_treo_nso_family_verified(&pruntime->jvm->session->treo_state);
    const int lookup_legacy=TREO_VM_ARRAY_LOOKUP_LEGACY && treo_paint_mode==8;
#endif
    if ((lookup_mode1 || lookup_legacy) &&
        method->para_slots == 2 && method->return_slots == 1 && method->is_static &&
        !method->is_native && !method->is_sync && method->breakpoint == NULL &&
        method->_this_class->status >= CLASS_STATUS_CLINITED &&
        !pruntime->jvm->jdwp_enable && !pruntime->thrd_info->is_stop &&
        !pruntime->thrd_info->suspend_count &&
#if TREO_VM_ARRAY_LOOKUP_DESKTOP
        1 && /* Desktop lab build deliberately links with JIT disabled. */
#else
        !treo_game_jit_enabled_fast() &&
#endif
        treo_vm_matches_array_lookup(method)) {
#if TREO_VM_ARRAY_LOOKUP_DIAG
        treo_array_diag_note(3); // exact candidate plus debugger/thread safety
#endif
        const u8 *code = method->converted_code->code;
        // Converted constant-pool operands are host endian, potentially unaligned.
        u16 array_cp, width_cp;
        memcpy(&array_cp,code+1,sizeof(array_cp));
        memcpy(&width_cp,code+5,sizeof(width_cp));
        JClass *owner=method->_this_class;
        ConstantItem *array_item=owner->constant_item_ptr && array_cp &&
            array_cp<owner->constant_item_count ? class_get_constant_item(owner,array_cp) : NULL;
        ConstantItem *width_item=owner->constant_item_ptr && width_cp &&
            width_cp<owner->constant_item_count ? class_get_constant_item(owner,width_cp) : NULL;
        ConstantFieldRef *array_ref=array_item && array_item->tag==CONSTANT_FIELD_REF ?
            (ConstantFieldRef *)array_item : NULL;
        ConstantFieldRef *width_ref=width_item && width_item->tag==CONSTANT_FIELD_REF ?
            (ConstantFieldRef *)width_item : NULL;
        FieldInfo *array_field = array_ref ? array_ref->fieldInfo : NULL;
        FieldInfo *width_field = width_ref ? width_ref->fieldInfo : NULL;
        if (array_field && width_field) {
#if TREO_VM_ARRAY_LOOKUP_DIAG
            treo_array_diag_note(4);
#endif
        }
        if (array_field && width_field &&
            array_field->_this_class == method->_this_class &&
            width_field->_this_class == method->_this_class &&
            (array_field->access_flags & ACC_STATIC) && (width_field->access_flags & ACC_STATIC) &&
            !(array_field->access_flags & ACC_VOLATILE) && !(width_field->access_flags & ACC_VOLATILE) &&
            array_field->isrefer && !array_field->isvolatile &&
            !width_field->isrefer && !width_field->isvolatile &&
            array_field->datatype_bytes == sizeof(__refer) && width_field->datatype_bytes == 4 &&
            owner->field_static && owner->field_static_len >= (s32)sizeof(__refer) &&
            array_field->offset <= owner->field_static_len-(s32)sizeof(__refer) &&
            width_field->offset <= owner->field_static_len-(s32)sizeof(s32) &&
            (uintptr_t)getStaticFieldPtr(array_field)%_Alignof(__refer)==0 &&
            (uintptr_t)getStaticFieldPtr(width_field)%_Alignof(s32)==0 &&
            utf8_equals_c(array_field->descriptor, "[I") &&
            utf8_equals_c(width_field->descriptor, "I")) {
#if TREO_VM_ARRAY_LOOKUP_DIAG
            treo_array_diag_note(5);
#endif
            Instance *array = *((__refer *)getStaticFieldPtr(array_field));
            if (array && (array->mb.type & MEM_TYPE_ARR) &&
                array->mb.arr_type_index==DATATYPE_INT && array->arr_body) {
#if TREO_VM_ARRAY_LOOKUP_DIAG
                treo_array_diag_note(6);
#endif
                const s32 width = *((s32 *)getStaticFieldPtr(width_field));
                RuntimeStack *caller = pruntime->stack;
                const s32 used=(s32)(caller->sp-caller->store);
                // Match the ordinary interpreter's operand capacity check.
                // Do not mutate the caller stack on any rejected condition.
                if (used>=2 && used<=caller->max_size &&
                    method->converted_code->max_stack<=caller->max_size-used) {
                    StackEntry *args = caller->sp - 2;
                    uint32_t index;
                    if (jarbox_array_index(args[0].ivalue,args[1].ivalue,width,array->arr_length,&index)) {
#if TREO_VM_ARRAY_LOOKUP_DIAG
                    treo_array_diag_note(7);
#endif
                        const s32 value = ((s32 *)array->arr_body)[index];
                        caller->sp = args;
                        push_int(caller, value);
                        if (lookup_mode1) {
                            if (++pruntime->thrd_info->jarbox_array_lookup_pending==64) {
                                pruntime->thrd_info->jarbox_array_lookup_pending=0;
                                __atomic_fetch_add(&pruntime->jvm->session->treo_state.array_lookup_mode1_calls,
                                                   64,__ATOMIC_RELAXED);
#if TREO_VM_ARRAY_LOOKUP_DESKTOP
                                /* Batch successful q3 hits into per-paint telemetry. */
                                jarbox_lab_deep_note(7,64);
#endif
                            }
                        } else treo_vm_array_lookup_note();
                        return RUNTIME_STATUS_NORMAL;
                    }
                }
            }
        }
    }
#endif

#if TREO_VM_PAINT_SAMPLE
    const int treo_paint_token = treo_vm_paint_method_enter(method);
#endif

    //shared local var for opcode
    Instance *ins;
    s32 idx;
    s32 offset;
    s32 count;
    FieldInfo *fi;
    MethodInfo *m;
    c8 *ptr;
    s32 ival1, ival2;
    f64 dval1, dval2;
    f32 fval1, fval2;
    s64 lval1, lval2;
    __refer rval1, rval2;
    ConstantMethodRef *cmr = NULL;
    ConstantFieldRef *cfr = NULL;
    JClass *other;
    StackEntry entry;
    Utf8String *ustr;
    ConstantInvokeDynamic *cid;
    BootstrapMethod *bootMethod;

    //local var for control
    MiniJVM *jvm;
    s32 ret;
    c8 const *err_msg;
    Runtime *runtime;
    JavaThreadInfo *thrd_info;
    RuntimeStack *stack;
    LocalVarItem *localvar;
    JClass *clazz;
    //register u8 *runtime->pc;
    register StackEntry *sp;

    //start
    ret = RUNTIME_STATUS_NORMAL;
    runtime = runtime_create_inl(pruntime);

    jvm = runtime->jvm;

    clazz = method->_this_class;
    runtime->clazz = clazz;
    runtime->method = method;
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
    int nso_init_probe = 0;
    Instance *nso_init_receiver = NULL;
    Instance *nso_init_argument = NULL;
    if (treo_nso_init_for_runtime(runtime)) {
        const u16 roles = treo_mod_diag_roles(method);
        if (roles & TREO_DIAG_POPUP_TICK) jvm_bridge_mod_popup_tick();
        else if (roles & TREO_DIAG_POPUP_KEY) jvm_bridge_note_net_trace("popup_key_handler:enter");
        else if (roles & TREO_DIAG_RUN_ENTRY) jvm_bridge_note_net_trace("game_loop:entered");
        else if (roles & TREO_DIAG_GAME_KEY) jvm_bridge_note_net_trace("game_key_handler:enter");
        else if (roles & TREO_DIAG_POPUP_CONFIG) {
            jvm_bridge_note_net_trace("game_popup:configured");
            treo_diag_popup_origin(pruntime, method);
        } else if (roles & TREO_DIAG_POPUP_CONTENT) jvm_bridge_note_net_trace("game_popup:content_ready");
        if (roles & TREO_DIAG_CU_CTOR) nso_init_probe = 1;
        else if (roles & TREO_DIAG_MIDLET_CTOR) nso_init_probe = 2;
        else if (roles & TREO_DIAG_PAINT) nso_init_probe = 3;
        else if (roles & TREO_DIAG_SETTER) nso_init_probe = 4;
    }
#endif
    // CLINITING is not CLINITED: a foreign Java thread must not execute
    // methods against half-initialized static fields. class_clinit takes
    // the existing recursive VM lock, so same-thread <clinit> recursion
    // returns without running the initializer a second time.
    if (clazz->status < CLASS_STATUS_CLINITED) {
        class_clinit(clazz, runtime);
    }
#if _JVM_DEBUG_LOG_LEVEL > 3
    invoke_deepth(pruntime);
    jvm_printf("%s.%s%s { //\n", utf8_cstr(method->_this_class->name),
               utf8_cstr(method->name), utf8_cstr(method->descriptor));
#endif

//    if (utf8_equals_c(method->name, "<clinit>")
//        && utf8_equals_c(clazz->name, "org/mini/g3d/core/gltf2/loader/GLTFJsonModule")
//            ) {
//        s32 debug = 1;
//    }

    stack = runtime->stack;

    if (!(method->is_native)) {
        CodeAttribute *ca = method->converted_code;
        if (ca) {


            if (stack->max_size < (stack->sp - stack->store) + ca->max_stack) {
                jvm_printf("Stack overflow :\n");
                print_runtime_stack(runtime);
                exit(1);
            }
            runtime->pc = ca->code;
#if defined(JARBOX_HOST_BINDING_TEST)
            const int binding_overlay=jbr_bmethod(method,"Class_hii","i3","(LClass_hvi;)V");
            const int binding_minimap=jbr_bmethod(method,"Class_hii","r2","(LClass_hvi;)V");
            const int binding_background=jbr_bmethod(method,"Class_hxb","j1","(LClass_hvi;)V");
            if(binding_background||binding_overlay||binding_minimap||jbr_bmethod(method,"Class_hii","k1","(LClass_hvi;)V")) {
                JarBoxTreoState *state=&jvm->session->treo_state;
                JarBoxResidualBinding b;
                Instance *wrapper=stack_size(stack)>=1?(stack->sp-1)->rvalue:NULL;
                const void *expected=jbr_bfield(clazz,NULL,"expected","I",sizeof(s32),0,1);
                s32 want=-1;if(expected)memcpy(&want,expected,sizeof(want));
                int got=jbr_binding_route(runtime,wrapper,&b,
                    binding_background?JBR_TEST_BACKGROUND_PC:binding_overlay?JBR_TEST_OVERLAY_PC:binding_minimap?JBR_TEST_MINIMAP_PC:JBR_TEST_MAP_PC,
                    (binding_background||binding_overlay)?JBR_TEST_OVERLAY_DELEGATE_PC:binding_minimap?JBR_TEST_MINIMAP_DELEGATE_PC:JBR_TEST_DELEGATE_PC,
                    JBR_TEST_PAINT_PC,JBR_TEST_OVERLAY_ROUTE_PC);
                int generic=jbr_nick_paint_binding_at(runtime,wrapper,&b,
                    (binding_background||binding_overlay)?JBR_TEST_OVERLAY_DELEGATE_PC:binding_minimap?JBR_TEST_MINIMAP_DELEGATE_PC:JBR_TEST_DELEGATE_PC,
                    JBR_TEST_PAINT_PC);
                if(want!=got||want!=generic)__atomic_fetch_add(&state->host_binding_mismatch,1,__ATOMIC_RELAXED);
                if(got)__atomic_fetch_add(&state->host_binding_good,1,__ATOMIC_RELAXED);
                else __atomic_fetch_add(&state->host_binding_bad,1,__ATOMIC_RELAXED);
            } else if(jbr_bmethod(method,"Class_hii","extra","(LClass_hvi;)V")){
                JarBoxTreoState *state=&jvm->session->treo_state;
                JarBoxResidualBinding b;
                Instance *wrapper=stack_size(stack)>=1?(stack->sp-1)->rvalue:NULL;
                const void *expected=jbr_bfield(clazz,NULL,"expected","I",sizeof(s32),0,1);
                s32 want=-1;if(expected)memcpy(&want,expected,sizeof(want));
                int got=jbr_nick_paint_binding_at(runtime,wrapper,&b,JBR_TEST_DELEGATE_PC,JBR_TEST_PAINT_PC);
                if(want!=got)__atomic_fetch_add(&state->host_binding_mismatch,1,__ATOMIC_RELAXED);
            }
#endif

#if defined(JARBOX_RESIDUAL_EXECUTOR)
#if (defined(TREO_RESIDUAL_EXPERIMENT) && TREO_RESIDUAL_EXPERIMENT && __JVM_OS_IOS__) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
            JarBoxResidualScope jbr_scope={0};
            unsigned jbr_count=0;
            const JarBoxResidualOp *jbr_compiled=jbr_live_compile(runtime,method,ca,&jbr_scope,&jbr_count);
#else
            const JarBoxResidualOp *jbr_compiled=jbr_fixture_compile(runtime,method,ca);
            const unsigned jbr_count=jbr_compiled?ca->residual_plan_count:0;
#endif
            int jbr_active=jbr_compiled!=NULL;
            unsigned jbr_index=0,jbr_pending=JBR_END,jbr_draws=0,jbr_limit=0;
            if(jbr_active) {
                localvar_init(runtime,JBR_SLOTS,method->para_slots);
                // Real VM stack storage, visible to GC. Reference lifetime may
                // extend to frame end in this prototype (not live admission).
                memset(runtime->localvar+1,0,(JBR_SLOTS-1)*sizeof(StackEntry));
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
                jarbox_lab_deep_note(11,1);
#else
                const uint64_t ordinal=__atomic_fetch_add(&jvm->session->treo_state.host_residual_calls,1,__ATOMIC_RELAXED);
#if defined(JARBOX_HOST_RESIDUAL_TEST)
                // The Java resume oracle sets limit=n%4 for EVERY call.
                // A GC admission refusal still consumes that invocation;
                // counting only compiled calls shifts all later schedules.
                const uint64_t suspended=__atomic_load_n(&jvm->session->treo_state.host_residual_suspended,__ATOMIC_RELAXED);
                jbr_limit=(unsigned)((ordinal+suspended)%4);
#else
                jbr_limit=(unsigned)(ordinal%4);
#endif
#endif
            } else
#endif
            localvar_init(runtime, ca->max_locals, method->para_slots);
#if __JVM_OS_IOS__
            if((method->game_health_role&15u)==JBH_CHARACTER)jbc_player_sample(runtime,method);
#endif
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
            if (nso_init_probe) {
                nso_init_receiver = localvar_getRefer(runtime->localvar, 0);
                if (nso_init_probe == 1)
                    treo_nso_inspect_delegate(runtime, "cu_ctor_entry", NULL, nso_init_receiver);
                else if (nso_init_probe == 3)
                    treo_nso_inspect_delegate(runtime, "paint_entry", nso_init_receiver, NULL);
                else if (nso_init_probe == 4) {
                    nso_init_argument = localvar_getRefer(runtime->localvar, 1);
                    treo_nso_inspect_delegate(runtime, "setter_bytecode_entry",
                                              nso_init_receiver, nso_init_argument);
                }
            }
#endif

            //method sync begin
            if (method->is_sync)_synchronized_lock_method(method, runtime);

            if (runtime->thrd_info->is_stop) {//if stop=1 then exit thread
                ret = RUNTIME_STATUS_ERROR;
                goto label_exit_while;
            }

#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
            if (method->is_static && method->para_slots == 1 && method->return_slots == 0 &&
                treo_jar_audit_enabled())
                treo_jar_audit_observe(method, clazz);
            if (method->para_slots == 10 && method->return_slots == 0 &&
                !method->is_static && !method->is_sync && !jvm->jdwp_enable &&
                !runtime->thrd_info->suspend_count &&
                treo_direct_graphics_enabled_for_runtime(runtime) &&
                treo_is_bundled_draw_region(method, clazz) &&
                treo_try_graphics_draw_region(runtime, clazz)) {
                localvar_dispose(runtime);
                goto treo_graphics_return;
            }
#endif
#ifdef TREO_IOS_GAME_JIT
            const int treo_enabled = !jvm->jdwp_enable && treo_game_jit_enabled_fast();
            if (treo_enabled && __atomic_load_n(&ca->jit.state, __ATOMIC_ACQUIRE) == JIT_GEN_SUCCESS) {
                treo_game_jit_record_call();
#else
            if (JIT_ENABLE && ca->jit.state == JIT_GEN_SUCCESS) {
#endif
                //jvm_printf("jit call %s.%s()\n", method->_this_class->name->data, method->name->data);
                ret = ca->jit.func(method, runtime);
                if (!ret) {
                    switch (method->return_slots) {
                        case 0: {// V
                            localvar_dispose(runtime);
                            break;
                        }
                        case 1: { // F I R
                            peek_entry(stack->sp - method->return_slots, &entry);
                            localvar_dispose(runtime);
                            push_entry(stack, &entry);
                            break;
                        }
                        case 2: {//J D return type , 2slots
                            lval1 = pop_long(stack);
                            localvar_dispose(runtime);
                            push_long(stack, lval1);
                            break;
                        }
                        default: {
                            break;
                        }
                    }
                }
            } else {
#ifdef TREO_IOS_GAME_JIT
                if (treo_enabled &&
                    __atomic_load_n(&ca->jit.state, __ATOMIC_ACQUIRE) == JIT_GEN_UNKNOW &&
                    treo_game_jit_can_compile(method)) {
                    const s32 count = __atomic_load_n(&ca->jit.interpreted_count, __ATOMIC_RELAXED);
                    if (count >= JIT_COMPILE_EXEC_COUNT ||
                        __atomic_add_fetch(&ca->jit.interpreted_count, 1, __ATOMIC_RELAXED) >= JIT_COMPILE_EXEC_COUNT) {
                        // The compiler owns a try-lock and rechecks state.
                        // Contending game threads keep interpreting, never spin.
                        construct_jit(method, runtime);
                    }
                }
#else
                if (JIT_ENABLE && ca->jit.state == JIT_GEN_UNKNOW) {
                    if (ca->jit.interpreted_count++ > JIT_COMPILE_EXEC_COUNT) {
                        spin_lock(&ca->compile_lock);
                        if (ca->jit.state == JIT_GEN_UNKNOW) {//re test
                            //jvm_printf("enter jit %s.%s()\n", utf8_cstr(method->_this_class->name), utf8_cstr(method->name));
                            construct_jit(method, runtime);
                        }
                        spin_unlock(&ca->compile_lock);
                    }
                }

#endif
                thrd_info = runtime->thrd_info;
                localvar = runtime->localvar;
                sp = runtime->stack->sp;
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                const int treo_vm_use_direct = TREO_VM_DIRECT_DISPATCH && !jvm->jdwp_enable;
                treo_vm_note_method(treo_vm_use_direct);
#if TREO_VM_ALOAD_FIELD_FUSION || TREO_VM_CONST_FUSION
                const u8 *const treo_vm_code_end = ca->code + ca->code_length;
#endif
#endif
#if JARBOX_DESKTOP_DIRECT_DISPATCH
                int desktop_direct_seen=0;
#endif

#if defined(JARBOX_BLOCK_IR_EXPERIMENT) && JARBOX_BLOCK_IR_EXPERIMENT && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 1 && !defined(__JVM_DEBUG__)
                const JbiPlan *block_ir=NULL;
#if defined(JARBOX_RESIDUAL_EXECUTOR)
                if(!jbr_active)
#endif
                    block_ir=jbi_method_plan(runtime,method,ca);
#if defined(JARBOX_DESKTOP_LAB)
                const int outside_ir=block_ir&&!jvm->desktop_block_ir_enabled&&!jarbox_lab_sink_level(0);
                // Short pure spans remain on the original interpreter outside paint.
                // Avoid any per-opcode lookup if the method has no eligible span.
                if(outside_ir&&!block_ir->logic_spans)block_ir=NULL;
                uint64_t outside_spans=0,outside_ops=0,native4_spans=0;
                const int native4_mode=block_ir&&!outside_ir&&jarbox_lab_sink_level(0)==10;
                // Method-local telemetry batch; flush at a bounded span count
                // and on interpreter exit, without changing VM stack/effects.
                unsigned desktop_ir_pending_spans=0,desktop_ir_pending_ops=0;
#endif
#if __JVM_OS_IOS__
                int block_ir_report=block_ir&&!__atomic_load_n(&jvm->block_ir_seen,__ATOMIC_RELAXED);
#endif
#endif
#if defined(JARBOX_HOST_RENDER_ISLAND_TEST)
                const JriPlan *render_island=jri_fixture_plan(runtime,method,ca);
#elif defined(JARBOX_LIVE_RENDER_ISLAND) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 1 && !defined(__JVM_DEBUG__)
                int render_eligible=0;
                const JriPlan *render_island=!jbr_active?jri_live_plan(runtime,method,ca,&render_eligible):NULL;
                JriLiveFrame render_frame={0};
#endif
#if defined(JARBOX_HOST_GLYPH_LOOP_TEST)
                unsigned glyph_kind=jbg_fixture_kind(method,ca);
                JbgShadow glyph_shadow={0};
#elif defined(JARBOX_RECONSTRUCT_EXPERIMENT) && JARBOX_RECONSTRUCT_EXPERIMENT && defined(JARBOX_LIVE_RENDER_ISLAND) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 1 && !defined(__JVM_DEBUG__)
                unsigned glyph_kind=render_eligible?jbg_live_kind(method,ca):0;
#endif
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                unsigned desktop_glyph=(ca->code_length==154||ca->code_length==254)&&jarbox_lab_sink_level(0)>=3?jbg_live_kind(method,ca):0;
#endif
                do {
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                    if(method->is_sync&&ca->code_length==49&&runtime->pc==ca->code&&
                       desktop_vector_body(runtime,sp)){sp=stack->sp;continue;}
                    if(desktop_glyph&&runtime->pc==ca->code+49){
                        unsigned kind=desktop_glyph;desktop_glyph=0;
                        stack->sp=sp;check_suspend_and_pause(runtime);sp=stack->sp;
                        if(!thrd_info->is_stop&&!thrd_info->suspend_count&&!jvm->jdwp_enable&&
                           !method->breakpoint&&sp==localvar+ca->max_locals&&
                           sp<=stack->store+stack->max_size&&stack->store+stack->max_size-sp>=22&&
                           desktop_glyph_skip(runtime,kind,sp)){
                            runtime->pc=ca->code+(kind==1?153:253);continue;
                        }
                    }
#endif
#if defined(JARBOX_RESIDUAL_EXECUTOR)
                    if(jbr_active) {
#if (defined(TREO_RESIDUAL_EXPERIMENT) && TREO_RESIDUAL_EXPERIMENT && __JVM_OS_IOS__) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
#define JBR_INVARIANT_FAIL() do { \
    jarbox_lab_residual_fault(); \
    localvar_dispose(runtime); ret=RUNTIME_STATUS_ERROR; goto label_exit_while; \
} while(0)
#else
// A broken internal invariant is not a legal deopt after effects. Quarantine
// this owner and unwind using the VM's existing error path, never abort iOS.
#define JBR_INVARIANT_FAIL() do { \
    __atomic_fetch_add(&jvm->session->treo_state.residual_faults,1,__ATOMIC_RELAXED); \
    jarbox_ninja_core_finish(&jvm->session->treo_state.ninja_core,4); \
    localvar_dispose(runtime); ret=RUNTIME_STATUS_ERROR; goto label_exit_while; \
} while(0)
#endif
#else
#define JBR_INVARIANT_FAIL() abort()
#endif
                        StackEntry *base=localvar+JBR_SLOTS;
                        if(jbr_pending!=JBR_END) {
                            const JarBoxResidualOp *o=jbr_compiled+jbr_pending;
                            if(runtime->pc!=ca->code+o->pc) {
                                // One original effect completed. If resolution
                                // quickened in place without PC advancement,
                                // keep the same operands and retry the handler.
                                if(runtime->pc!=ca->code+o->pc+o->length ||
                                   sp!=base+(o->dst!=JBR_NONE))JBR_INVARIANT_FAIL();
                                if(o->dst!=JBR_NONE)
                                    jbr_copy_slot(localvar+o->dst,base,o->dst);
                                sp=base;
                                stack->sp=sp;
                                if(jbr_effect_raw(o)==op_invokevirtual)++jbr_draws;
                                jbr_index=o->next;
                                jbr_pending=JBR_END;
                            }
                        }
                        if(jbr_pending==JBR_END) {
                            // Pure instructions run on slots; each retained
                            // effect enters the original interpreter switch
                            // at its original bytecode PC, with ordinary args.
                            for(;;) {
                                if(jbr_index>=jbr_count || sp!=base)JBR_INVARIANT_FAIL();
                                const JarBoxResidualOp *o=jbr_compiled+jbr_index;
                                runtime->pc=ca->code+o->pc;
                                stack->sp=sp;
                                if(thrd_info->suspend_count) {
                                    check_suspend_and_pause(runtime);
                                    sp=stack->sp;
                                }
                                if(thrd_info->is_stop) {
                                    localvar_dispose(runtime);
                                    ret=RUNTIME_STATUS_ERROR;
                                    goto label_exit_while;
                                }
                                int cold_region=0,scope_lost=0;
                                if(o->checkpoint) {
#if (defined(TREO_RESIDUAL_EXPERIMENT) && TREO_RESIDUAL_EXPERIMENT && __JVM_OS_IOS__) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
                                    // The initial certificate pins all region
                                    // metadata through this owner class. The
                                    // paired TLS Canvas sink persists to paint
                                    // end; a changed scope resumes at entry.
                                    scope_lost=!treo_residual_scope_valid(runtime,localvar[0].rvalue,&jbr_scope);
#else
                                    if(jbr_skip_draws&&jbr_fixture_scope(localvar[0].rvalue)==1)
                                        cold_region=!jbr_closed_region_ready(method->_this_class,ca,o->pc);
                                    scope_lost=jbr_skip_draws?(cold_region||jbr_fixture_scope(localvar[0].rvalue)!=1):jbr_draws>=jbr_limit;
#endif
                                }
                                if(jbr_resume && o->checkpoint && scope_lost) {
#if !(defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
                                    if(cold_region)__atomic_fetch_add(&jvm->session->treo_state.host_residual_cold_deopts,1,__ATOMIC_RELAXED);
#endif
                                    // Resume exactly at the original empty-stack
                                    // aload_0 PC, BEFORE any effect of this draw.
                                    // The compiler retains all original locals
                                    // at each checkpoint, even draw-only values.
                                    // No previous writes, calls or reads replay.
                                    // Local 4 uses a dedicated int slot, not the operand scratch at slot 4.
                                    if(ca->max_locals==5)localvar[4]=localvar[JBR_LOCAL4];
                                    memset(localvar+ca->max_locals,0,
                                        (JBR_SLOTS-ca->max_locals)*sizeof(StackEntry));
                                    runtime->localvar_slots=ca->max_locals;
                                    sp=localvar+ca->max_locals;
                                    stack->sp=sp;
                                    jbr_active=0;
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
                                    jarbox_lab_deep_note(13,1);
#else
                                    __atomic_fetch_add(&jvm->session->treo_state.host_residual_deopts,1,__ATOMIC_RELAXED);
#endif
                                    break;
                                }
                                if(jbr_skip_draws && o->checkpoint)
#if (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
                                    jarbox_lab_deep_note(12,1);
#else
                                    __atomic_fetch_add(&jvm->session->treo_state.host_residual_skipped,1,__ATOMIC_RELAXED);
#endif
                                if(o->kind==JBR_WIDE_EFFECT){
                                    for(unsigned k=0;k<o->a;k++){
                                        unsigned slot=jbr_wide_arg(o,k);jbr_copy_slot(sp++,localvar+slot,slot);
                                    }
                                    stack->sp=sp;jbr_pending=jbr_index;break;
                                }
                                if(o->kind==JBR_EFFECT) {
                                    if(o->a!=JBR_NONE) {
                                        jbr_copy_slot(sp,localvar+o->a,o->a);
                                        ++sp;
                                    }
                                    if(o->b!=JBR_NONE) {
                                        jbr_copy_slot(sp,localvar+o->b,o->b);
                                        ++sp;
                                    }
                                    if(o->imm==op_invokevirtual) {
                                        // Fixture-only sink ignores primitive
                                        // coordinates; original call and null
                                        // checks run at the original PC.
                                        for(unsigned k=0;k<8;k++) {
                                            memset(sp,0,sizeof(*sp));
                                            ++sp;
                                        }
                                    }
                                    stack->sp=sp;
                                    jbr_pending=jbr_index;
                                    break;
                                }
                                jbr_index=jbr_pure_step(o,localvar);
                            }
                        }
                        if(jbr_active) {
                        const JarBoxResidualOp *o=jbr_compiled+jbr_pending;
                        const unsigned actual=*runtime->pc,raw=jbr_effect_raw(o);
                        // Only known quickening variants of this effect.
                        if(actual!=raw &&
                           !(raw==op_getstatic &&
                             (actual==op_getstatic_int||actual==op_getstatic_byte||actual==op_getstatic_short||actual==op_getstatic_jchar||actual==op_getstatic_ref)) &&
                           !(raw==op_getfield &&
                             (actual==op_getfield_int||actual==op_getfield_byte||actual==op_getfield_short||actual==op_getfield_jchar||actual==op_getfield_ref)) &&
                           !(raw==op_putstatic && actual==op_putstatic_int) &&
                           !(raw==op_invokestatic && actual==op_invokestatic_fast) &&
                           !(raw==op_invokevirtual && actual==op_invokevirtual_fast))JBR_INVARIANT_FAIL();
                        }
                    }
#undef JBR_INVARIANT_FAIL
#endif
#if defined(JARBOX_HOST_GLYPH_LOOP_TEST)
                    if(glyph_shadow.end&&runtime->pc==ca->code+glyph_shadow.end){
                        unsigned mismatch=sp!=localvar+ca->max_locals;
                        unsigned crossed=glyph_shadow.gc_epoch!=
                            __atomic_load_n(&stack->glyph_gc_clear_epoch,__ATOMIC_ACQUIRE);
                        unsigned cleared=0;
                        if(!mismatch)for(unsigned k=0;k<22;++k){
                            if(sp[k].rvalue==glyph_shadow.slots[k].rvalue)continue;
                            // GC may clear unused scratch while original code
                            // runs. Only a measured STW clear and actual NULL
                            // can explain a missing stale reference. Unexpected
                            // non-null references always fail, even across GC.
                            if(crossed&&!sp[k].rvalue){++cleared;continue;}
                            mismatch=1;
                            jvm_printf("glyph shadow mismatch kind_end=%u slot=%u crossed=%u actual_null=%d expected_null=%d\n",
                                glyph_shadow.end,k,crossed,!sp[k].rvalue,!glyph_shadow.slots[k].rvalue);
                            break;
                        }
                        __atomic_fetch_add(&jvm->host_glyph_shadow,1,__ATOMIC_RELAXED);
                        if(crossed)__atomic_fetch_add(&jvm->host_glyph_gc_crossings,1,__ATOMIC_RELAXED);
                        if(cleared)__atomic_fetch_add(&jvm->host_glyph_gc_cleared,cleared,__ATOMIC_RELAXED);
                        if(mismatch)__atomic_fetch_add(&jvm->host_glyph_mismatch,1,__ATOMIC_RELAXED);
                        glyph_shadow.end=0;
                    }
#endif
#if defined(JARBOX_HOST_GLYPH_LOOP_TEST) || (defined(JARBOX_RECONSTRUCT_EXPERIMENT) && JARBOX_RECONSTRUCT_EXPERIMENT && defined(JARBOX_LIVE_RENDER_ISLAND) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 1 && !defined(__JVM_DEBUG__))
                    if(glyph_kind&&runtime->pc==ca->code+49){
                        unsigned kind=glyph_kind;glyph_kind=0; // one attempt, never recheck on backedge
                        stack->sp=sp;
                        check_suspend_and_pause(runtime);
                        sp=stack->sp;
                        if(!thrd_info->is_stop&&!thrd_info->suspend_count&&!jvm->jdwp_enable&&
                           !method->breakpoint&&sp==localvar+ca->max_locals&&
                           sp<=stack->store+stack->max_size&&stack->store+stack->max_size-sp>=22){
#if defined(JARBOX_HOST_GLYPH_LOOP_TEST)
                            JbgProof proof;
                            Instance *g=jbg_fixture_guard(runtime,kind,&proof);
                            if(g){
                                if(jvm->host_glyph_enabled){
                                    jbg_replay(sp,proof.wrapper,proof.font,proof.row,g,proof.image);
                                    runtime->pc=ca->code+(kind==1?153:253);
                                    __atomic_fetch_add(&jvm->host_glyph_loops,1,__ATOMIC_RELAXED);
                                    __atomic_fetch_add(&jvm->host_glyph_chars,proof.count,__ATOMIC_RELAXED);
                                    continue;
                                }
                                // Execute the original loop in A and compare all
                                // reference lanes, including untouched scratch.
                                memcpy(glyph_shadow.slots,sp,sizeof glyph_shadow.slots);
                                jbg_replay(glyph_shadow.slots,proof.wrapper,proof.font,proof.row,g,proof.image);
                                glyph_shadow.gc_epoch=__atomic_load_n(&stack->glyph_gc_clear_epoch,__ATOMIC_ACQUIRE);
                                glyph_shadow.end=kind==1?153:253;
                            }
#else
                            if(jbg_live_skip(runtime,kind,sp)){
                                runtime->pc=ca->code+(kind==1?153:253);
                                continue;
                            }
#endif
                        }
                    }
#endif
#if defined(JARBOX_LIVE_RENDER_ISLAND) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 1 && !defined(__JVM_DEBUG__)
                    // Render plan precedes Block IR: do not let a pure
                    // arithmetic span consume an island's entry PC.
                    if(render_island&&!thrd_info->suspend_count&&!thrd_info->is_stop){
                        const JriIsland *s=jri_find(render_island,(unsigned)(runtime->pc-ca->code));
                        if(s){
                            stack->sp=sp;
                            check_suspend_and_pause(runtime);
                            sp=stack->sp;
                            if(!thrd_info->is_stop&&!thrd_info->suspend_count&&
                               sp>=localvar+ca->max_locals&&sp<=stack->store+stack->max_size&&
                               2*s->argc+2<=stack->store+stack->max_size-sp&&
                               s->peak<=stack->store+stack->max_size-sp&&
                               sp-(localvar+ca->max_locals)+s->peak<=ca->max_stack&&
                               jri_live_skip(runtime,s,&render_frame,localvar,sp)){
                                runtime->pc=ca->code+s->end;
                                __atomic_fetch_add(&jvm->render_island_skips,1,__ATOMIC_RELAXED);
                                __atomic_fetch_add(&jvm->render_island_ops,s->steps,__ATOMIC_RELAXED);
                                continue;
                            }
                        }
                    }
#endif
#if defined(JARBOX_BLOCK_IR_EXPERIMENT) && JARBOX_BLOCK_IR_EXPERIMENT && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 1 && !defined(__JVM_DEBUG__)
                    // Never execute a tape inside a render residual frame.
                    // The original stack storage stays authoritative. All
                    // effect/branch handlers and their safepoints run normally.
                    if(block_ir&&!thrd_info->suspend_count&&!thrd_info->is_stop){
#if defined(JARBOX_DESKTOP_LAB)
                        const unsigned ir_pc=(unsigned)(runtime->pc-ca->code);
                        const JbiSpan *span=outside_ir?jbi_find_logic(block_ir,ir_pc):jbi_find(block_ir,ir_pc);
#else
                        const JbiSpan *span=jbi_find(block_ir,(unsigned)(runtime->pc-ca->code));
#endif
                        if(span){
#if defined(JARBOX_DESKTOP_LAB)
                            // Stop new outside-paint spans immediately when the tier is withdrawn.
                            if(outside_ir&&!jarbox_lab_logic_ir_enabled()) { block_ir=NULL; span=NULL; }
#endif
                        }
                        if(span){
                            ptrdiff_t depth=sp-(localvar+ca->max_locals);
                            ptrdiff_t room=(stack->store+stack->max_size)-sp;
                            if(depth>=span->need&&depth<=ca->max_stack&&room>=span->peak&&
                               ca->max_stack-depth>=span->peak){
#if defined(JARBOX_DESKTOP_LAB)
                                if(native4_mode&&span->reserved&&jarbox_lab_sink_level(0)==10&&
                                   jbi_execute_native4(block_ir,span,sp,localvar))++native4_spans;
                                else
#endif
                                    jbi_execute(block_ir,span,sp,localvar);
                                sp+=span->delta;
                                runtime->pc=ca->code+span->end;
#if __JVM_OS_IOS__
                                if(block_ir_report){
                                    block_ir_report=0;
                                    __atomic_store_n(&jvm->block_ir_seen,1,__ATOMIC_RELAXED);
                                }
#endif
#if defined(JARBOX_HOST_BLOCK_IR_TEST)
                                __atomic_fetch_add(&jvm->host_block_ir_spans,1,__ATOMIC_RELAXED);
                                __atomic_fetch_add(&jvm->host_block_ir_ops,span->count,__ATOMIC_RELAXED);
#endif
#if defined(JARBOX_DESKTOP_LAB)
                                // Avoid two shared atomic RMWs on each pure span.
                                // A bounded batch still publishes during long methods.
                                desktop_ir_pending_ops+=span->count;
                                if(++desktop_ir_pending_spans==64u){
                                    __atomic_fetch_add(&jvm->desktop_block_ir_spans,desktop_ir_pending_spans,__ATOMIC_RELAXED);
                                    __atomic_fetch_add(&jvm->desktop_block_ir_ops,desktop_ir_pending_ops,__ATOMIC_RELAXED);
                                    desktop_ir_pending_spans=desktop_ir_pending_ops=0;
                                }
                                if(outside_ir){++outside_spans;outside_ops+=span->count;}
#endif
                                continue;
                            }
                        }
                    }
#endif
#if defined(JARBOX_HOST_RENDER_ISLAND_TEST)
                    if(render_island&&!thrd_info->suspend_count&&!thrd_info->is_stop){
                        const JriIsland *s=jri_find(render_island,(unsigned)(runtime->pc-ca->code));
                        if(s){
                            // The expression is self-contained. Leave the pre-existing
                            // operand stack and every local slot untouched.
                            stack->sp=sp;
                            check_suspend_and_pause(runtime);
                            sp=stack->sp;
                            if(!thrd_info->is_stop&&!thrd_info->suspend_count&&
                               sp>=localvar+ca->max_locals&&sp<=stack->store+stack->max_size&&
                               s->peak<=stack->store+stack->max_size-sp&&
                               2*s->argc+2<=stack->store+stack->max_size-sp&&
                               sp-(localvar+ca->max_locals)+s->peak<=ca->max_stack&&
                               jri_fixture_guard(runtime,s,localvar)){
                                jri_replay_wrapper_refs(sp,s,localvar[s->receiver].rvalue,
                                                        localvar[s->receiver].rvalue,NULL);
                                runtime->pc=ca->code+s->end;
                                __atomic_fetch_add(&jvm->host_render_island_skips,1,__ATOMIC_RELAXED);
                                __atomic_fetch_add(&jvm->host_render_island_ops,s->steps,__ATOMIC_RELAXED);
                                continue;
                            }
                            __atomic_fetch_add(&jvm->host_render_island_refusals,1,__ATOMIC_RELAXED);
                        }
                    }
#endif
                    // Avoid a cross-unit function call on every interpreted
                    // bytecode when this JVM has disabled JDWP at startup.
                    if (jvm->jdwp_enable && jdwp_client_count(jvm->jdwpserver)) {
                        stack->sp = sp;

                        if (!runtime->thrd_info->no_pause) {
                            //breakpoint
                            if (method->breakpoint) {
                                jdwp_check_breakpoint(runtime);
                            }
                            //debug step
                            if (thrd_info->jdwp_step->active) {//单步状态
                                thrd_info->jdwp_step->bytecode_count++;
                                jdwp_check_debug_step(runtime);
                            }
                        }
                        sp = stack->sp;
                        check_gc_pause(-1);  //step debug required
                    }
#if _JVM_DEBUG_LOG_LEVEL > 1
                    if (jvm->collector->isworldstoped && thrd_info->top_runtime != jvm->collector->runtime) {
                        jvm_printf("[ERROR] world stopped, but thread is running: %llx\n", (s64) (intptr_t) runtime->thrd_info->jthread);
                    }
#endif   //_JVM_DEBUG_LOG_LEVEL > 1


#if _JVM_DEBUG_PROFILE
                    u8 cur_inst = *runtime->pc;
                    s64 spent = 0;
                    s64 start_at = nanoTime();
#endif

/* ======================================================opcode start=================================================*/
#ifdef __JVM_DEBUG__
                    s64 inst_pc = runtime->pc - ca->code;
#endif
#if TREO_VM_DIRECT_DISPATCH
                    // Exactly 230 handlers share the original opcode bodies.
                    // Undefined/unsupported byte values take the old error path.
                    static void *const treo_vm_targets[256] = {
                        [op_nop] = &&treo_vm_label_op_nop,
                        [op_aconst_null] = &&treo_vm_label_op_aconst_null,
                        [op_iconst_m1] = &&treo_vm_label_op_iconst_m1,
                        [op_iconst_0] = &&treo_vm_label_op_iconst_0,
                        [op_iconst_1] = &&treo_vm_label_op_iconst_1,
                        [op_iconst_2] = &&treo_vm_label_op_iconst_2,
                        [op_iconst_3] = &&treo_vm_label_op_iconst_3,
                        [op_iconst_4] = &&treo_vm_label_op_iconst_4,
                        [op_iconst_5] = &&treo_vm_label_op_iconst_5,
                        [op_lconst_0] = &&treo_vm_label_op_lconst_0,
                        [op_lconst_1] = &&treo_vm_label_op_lconst_1,
                        [op_fconst_0] = &&treo_vm_label_op_fconst_0,
                        [op_fconst_1] = &&treo_vm_label_op_fconst_1,
                        [op_fconst_2] = &&treo_vm_label_op_fconst_2,
                        [op_dconst_0] = &&treo_vm_label_op_dconst_0,
                        [op_dconst_1] = &&treo_vm_label_op_dconst_1,
                        [op_bipush] = &&treo_vm_label_op_bipush,
                        [op_sipush] = &&treo_vm_label_op_sipush,
                        [op_ldc] = &&treo_vm_label_op_ldc,
                        [op_ldc_w] = &&treo_vm_label_op_ldc_w,
                        [op_ldc2_w] = &&treo_vm_label_op_ldc2_w,
                        [op_iload] = &&treo_vm_label_op_iload,
                        [op_fload] = &&treo_vm_label_op_fload,
                        [op_aload] = &&treo_vm_label_op_aload,
                        [op_lload] = &&treo_vm_label_op_lload,
                        [op_dload] = &&treo_vm_label_op_dload,
                        [op_fload_0] = &&treo_vm_label_op_fload_0,
                        [op_iload_0] = &&treo_vm_label_op_iload_0,
                        [op_fload_1] = &&treo_vm_label_op_fload_1,
                        [op_iload_1] = &&treo_vm_label_op_iload_1,
                        [op_fload_2] = &&treo_vm_label_op_fload_2,
                        [op_iload_2] = &&treo_vm_label_op_iload_2,
                        [op_fload_3] = &&treo_vm_label_op_fload_3,
                        [op_iload_3] = &&treo_vm_label_op_iload_3,
                        [op_dload_0] = &&treo_vm_label_op_dload_0,
                        [op_lload_0] = &&treo_vm_label_op_lload_0,
                        [op_dload_1] = &&treo_vm_label_op_dload_1,
                        [op_lload_1] = &&treo_vm_label_op_lload_1,
                        [op_dload_2] = &&treo_vm_label_op_dload_2,
                        [op_lload_2] = &&treo_vm_label_op_lload_2,
                        [op_dload_3] = &&treo_vm_label_op_dload_3,
                        [op_lload_3] = &&treo_vm_label_op_lload_3,
                        [op_aload_0] = &&treo_vm_label_op_aload_0,
                        [op_aload_1] = &&treo_vm_label_op_aload_1,
                        [op_aload_2] = &&treo_vm_label_op_aload_2,
                        [op_aload_3] = &&treo_vm_label_op_aload_3,
                        [op_iaload] = &&treo_vm_label_op_iaload,
                        [op_faload] = &&treo_vm_label_op_faload,
                        [op_laload] = &&treo_vm_label_op_laload,
                        [op_daload] = &&treo_vm_label_op_daload,
                        [op_aaload] = &&treo_vm_label_op_aaload,
                        [op_baload] = &&treo_vm_label_op_baload,
                        [op_caload] = &&treo_vm_label_op_caload,
                        [op_saload] = &&treo_vm_label_op_saload,
                        [op_istore] = &&treo_vm_label_op_istore,
                        [op_fstore] = &&treo_vm_label_op_fstore,
                        [op_astore] = &&treo_vm_label_op_astore,
                        [op_lstore] = &&treo_vm_label_op_lstore,
                        [op_dstore] = &&treo_vm_label_op_dstore,
                        [op_fstore_0] = &&treo_vm_label_op_fstore_0,
                        [op_istore_0] = &&treo_vm_label_op_istore_0,
                        [op_fstore_1] = &&treo_vm_label_op_fstore_1,
                        [op_istore_1] = &&treo_vm_label_op_istore_1,
                        [op_fstore_2] = &&treo_vm_label_op_fstore_2,
                        [op_istore_2] = &&treo_vm_label_op_istore_2,
                        [op_fstore_3] = &&treo_vm_label_op_fstore_3,
                        [op_istore_3] = &&treo_vm_label_op_istore_3,
                        [op_dstore_0] = &&treo_vm_label_op_dstore_0,
                        [op_lstore_0] = &&treo_vm_label_op_lstore_0,
                        [op_dstore_1] = &&treo_vm_label_op_dstore_1,
                        [op_lstore_1] = &&treo_vm_label_op_lstore_1,
                        [op_dstore_2] = &&treo_vm_label_op_dstore_2,
                        [op_lstore_2] = &&treo_vm_label_op_lstore_2,
                        [op_dstore_3] = &&treo_vm_label_op_dstore_3,
                        [op_lstore_3] = &&treo_vm_label_op_lstore_3,
                        [op_astore_0] = &&treo_vm_label_op_astore_0,
                        [op_astore_1] = &&treo_vm_label_op_astore_1,
                        [op_astore_2] = &&treo_vm_label_op_astore_2,
                        [op_astore_3] = &&treo_vm_label_op_astore_3,
                        [op_fastore] = &&treo_vm_label_op_fastore,
                        [op_iastore] = &&treo_vm_label_op_iastore,
                        [op_dastore] = &&treo_vm_label_op_dastore,
                        [op_lastore] = &&treo_vm_label_op_lastore,
                        [op_aastore] = &&treo_vm_label_op_aastore,
                        [op_bastore] = &&treo_vm_label_op_bastore,
                        [op_castore] = &&treo_vm_label_op_castore,
                        [op_sastore] = &&treo_vm_label_op_sastore,
                        [op_pop] = &&treo_vm_label_op_pop,
                        [op_pop2] = &&treo_vm_label_op_pop2,
                        [op_dup] = &&treo_vm_label_op_dup,
                        [op_dup_x1] = &&treo_vm_label_op_dup_x1,
                        [op_dup_x2] = &&treo_vm_label_op_dup_x2,
                        [op_dup2] = &&treo_vm_label_op_dup2,
                        [op_dup2_x1] = &&treo_vm_label_op_dup2_x1,
                        [op_dup2_x2] = &&treo_vm_label_op_dup2_x2,
                        [op_swap] = &&treo_vm_label_op_swap,
                        [op_iadd] = &&treo_vm_label_op_iadd,
                        [op_ladd] = &&treo_vm_label_op_ladd,
                        [op_fadd] = &&treo_vm_label_op_fadd,
                        [op_dadd] = &&treo_vm_label_op_dadd,
                        [op_isub] = &&treo_vm_label_op_isub,
                        [op_lsub] = &&treo_vm_label_op_lsub,
                        [op_fsub] = &&treo_vm_label_op_fsub,
                        [op_dsub] = &&treo_vm_label_op_dsub,
                        [op_imul] = &&treo_vm_label_op_imul,
                        [op_lmul] = &&treo_vm_label_op_lmul,
                        [op_fmul] = &&treo_vm_label_op_fmul,
                        [op_dmul] = &&treo_vm_label_op_dmul,
                        [op_idiv] = &&treo_vm_label_op_idiv,
                        [op_ldiv] = &&treo_vm_label_op_ldiv,
                        [op_fdiv] = &&treo_vm_label_op_fdiv,
                        [op_ddiv] = &&treo_vm_label_op_ddiv,
                        [op_irem] = &&treo_vm_label_op_irem,
                        [op_lrem] = &&treo_vm_label_op_lrem,
                        [op_frem] = &&treo_vm_label_op_frem,
                        [op_drem] = &&treo_vm_label_op_drem,
                        [op_ineg] = &&treo_vm_label_op_ineg,
                        [op_lneg] = &&treo_vm_label_op_lneg,
                        [op_fneg] = &&treo_vm_label_op_fneg,
                        [op_dneg] = &&treo_vm_label_op_dneg,
                        [op_ishl] = &&treo_vm_label_op_ishl,
                        [op_lshl] = &&treo_vm_label_op_lshl,
                        [op_ishr] = &&treo_vm_label_op_ishr,
                        [op_lshr] = &&treo_vm_label_op_lshr,
                        [op_iushr] = &&treo_vm_label_op_iushr,
                        [op_lushr] = &&treo_vm_label_op_lushr,
                        [op_iand] = &&treo_vm_label_op_iand,
                        [op_land] = &&treo_vm_label_op_land,
                        [op_ior] = &&treo_vm_label_op_ior,
                        [op_lor] = &&treo_vm_label_op_lor,
                        [op_ixor] = &&treo_vm_label_op_ixor,
                        [op_lxor] = &&treo_vm_label_op_lxor,
                        [op_iinc] = &&treo_vm_label_op_iinc,
                        [op_i2l] = &&treo_vm_label_op_i2l,
                        [op_i2f] = &&treo_vm_label_op_i2f,
                        [op_i2d] = &&treo_vm_label_op_i2d,
                        [op_l2i] = &&treo_vm_label_op_l2i,
                        [op_l2f] = &&treo_vm_label_op_l2f,
                        [op_l2d] = &&treo_vm_label_op_l2d,
                        [op_f2i] = &&treo_vm_label_op_f2i,
                        [op_f2l] = &&treo_vm_label_op_f2l,
                        [op_f2d] = &&treo_vm_label_op_f2d,
                        [op_d2i] = &&treo_vm_label_op_d2i,
                        [op_d2l] = &&treo_vm_label_op_d2l,
                        [op_d2f] = &&treo_vm_label_op_d2f,
                        [op_i2b] = &&treo_vm_label_op_i2b,
                        [op_i2c] = &&treo_vm_label_op_i2c,
                        [op_i2s] = &&treo_vm_label_op_i2s,
                        [op_lcmp] = &&treo_vm_label_op_lcmp,
                        [op_fcmpl] = &&treo_vm_label_op_fcmpl,
                        [op_fcmpg] = &&treo_vm_label_op_fcmpg,
                        [op_dcmpl] = &&treo_vm_label_op_dcmpl,
                        [op_dcmpg] = &&treo_vm_label_op_dcmpg,
                        [op_ifeq] = &&treo_vm_label_op_ifeq,
                        [op_ifne] = &&treo_vm_label_op_ifne,
                        [op_iflt] = &&treo_vm_label_op_iflt,
                        [op_ifge] = &&treo_vm_label_op_ifge,
                        [op_ifgt] = &&treo_vm_label_op_ifgt,
                        [op_ifle] = &&treo_vm_label_op_ifle,
                        [op_if_icmpeq] = &&treo_vm_label_op_if_icmpeq,
                        [op_if_icmpne] = &&treo_vm_label_op_if_icmpne,
                        [op_if_icmplt] = &&treo_vm_label_op_if_icmplt,
                        [op_if_icmpge] = &&treo_vm_label_op_if_icmpge,
                        [op_if_icmpgt] = &&treo_vm_label_op_if_icmpgt,
                        [op_if_icmple] = &&treo_vm_label_op_if_icmple,
                        [op_if_acmpeq] = &&treo_vm_label_op_if_acmpeq,
                        [op_if_acmpne] = &&treo_vm_label_op_if_acmpne,
                        [op_goto] = &&treo_vm_label_op_goto,
                        [op_jsr] = &&treo_vm_label_op_jsr,
                        [op_ret] = &&treo_vm_label_op_ret,
                        [op_tableswitch] = &&treo_vm_label_op_tableswitch,
                        [op_lookupswitch] = &&treo_vm_label_op_lookupswitch,
                        [op_lreturn] = &&treo_vm_label_op_lreturn,
                        [op_dreturn] = &&treo_vm_label_op_dreturn,
                        [op_ireturn] = &&treo_vm_label_op_ireturn,
                        [op_freturn] = &&treo_vm_label_op_freturn,
                        [op_areturn] = &&treo_vm_label_op_areturn,
                        [op_return] = &&treo_vm_label_op_return,
                        [op_getstatic] = &&treo_vm_label_op_getstatic,
                        [op_putstatic] = &&treo_vm_label_op_putstatic,
                        [op_getfield] = &&treo_vm_label_op_getfield,
                        [op_putfield] = &&treo_vm_label_op_putfield,
                        [op_invokevirtual] = &&treo_vm_label_op_invokevirtual,
                        [op_invokespecial] = &&treo_vm_label_op_invokespecial,
                        [op_invokestatic] = &&treo_vm_label_op_invokestatic,
                        [op_invokeinterface] = &&treo_vm_label_op_invokeinterface,
                        [op_invokedynamic] = &&treo_vm_label_op_invokedynamic,
                        [op_new] = &&treo_vm_label_op_new,
                        [op_newarray] = &&treo_vm_label_op_newarray,
                        [op_anewarray] = &&treo_vm_label_op_anewarray,
                        [op_arraylength] = &&treo_vm_label_op_arraylength,
                        [op_athrow] = &&treo_vm_label_op_athrow,
                        [op_checkcast] = &&treo_vm_label_op_checkcast,
                        [op_instanceof] = &&treo_vm_label_op_instanceof,
                        [op_monitorenter] = &&treo_vm_label_op_monitorenter,
                        [op_monitorexit] = &&treo_vm_label_op_monitorexit,
                        [op_wide] = &&treo_vm_label_op_wide,
                        [op_multianewarray] = &&treo_vm_label_op_multianewarray,
                        [op_ifnull] = &&treo_vm_label_op_ifnull,
                        [op_ifnonnull] = &&treo_vm_label_op_ifnonnull,
                        [op_goto_w] = &&treo_vm_label_op_goto_w,
                        [op_jsr_w] = &&treo_vm_label_op_jsr_w,
                        [op_breakpoint] = &&treo_vm_label_op_breakpoint,
                        [op_getstatic_ref] = &&treo_vm_label_op_getstatic_ref,
                        [op_getstatic_long] = &&treo_vm_label_op_getstatic_long,
                        [op_getstatic_int] = &&treo_vm_label_op_getstatic_int,
                        [op_getstatic_short] = &&treo_vm_label_op_getstatic_short,
                        [op_getstatic_jchar] = &&treo_vm_label_op_getstatic_jchar,
                        [op_getstatic_byte] = &&treo_vm_label_op_getstatic_byte,
                        [op_putstatic_ref] = &&treo_vm_label_op_putstatic_ref,
                        [op_putstatic_long] = &&treo_vm_label_op_putstatic_long,
                        [op_putstatic_int] = &&treo_vm_label_op_putstatic_int,
                        [op_putstatic_short] = &&treo_vm_label_op_putstatic_short,
                        [op_putstatic_byte] = &&treo_vm_label_op_putstatic_byte,
                        [op_getfield_ref] = &&treo_vm_label_op_getfield_ref,
                        [op_getfield_long] = &&treo_vm_label_op_getfield_long,
                        [op_getfield_int] = &&treo_vm_label_op_getfield_int,
                        [op_getfield_short] = &&treo_vm_label_op_getfield_short,
                        [op_getfield_jchar] = &&treo_vm_label_op_getfield_jchar,
                        [op_getfield_byte] = &&treo_vm_label_op_getfield_byte,
                        [op_putfield_ref] = &&treo_vm_label_op_putfield_ref,
                        [op_putfield_long] = &&treo_vm_label_op_putfield_long,
                        [op_putfield_int] = &&treo_vm_label_op_putfield_int,
                        [op_putfield_short] = &&treo_vm_label_op_putfield_short,
                        [op_putfield_byte] = &&treo_vm_label_op_putfield_byte,
                        [op_invokevirtual_fast] = &&treo_vm_label_op_invokevirtual_fast,
                        [op_invokespecial_fast] = &&treo_vm_label_op_invokespecial_fast,
                        [op_invokestatic_fast] = &&treo_vm_label_op_invokestatic_fast,
                        [op_invokeinterface_fast] = &&treo_vm_label_op_invokeinterface_fast,
                        [op_invokedynamic_fast] = &&treo_vm_label_op_invokedynamic_fast,
                    };
#if JARBOX_DESKTOP_DIRECT_DISPATCH
                    // Same original handlers, no fusion. Re-read tier at dispatch
                    // so even long-running methods restore the switch after OFF.
                    if (!jvm->jdwp_enable && (jarbox_lab_dispatch_fixture ||
                        jarbox_desktop_dispatch_mode(atomic_load_explicit(&jarbox_lab_sink_requested,memory_order_relaxed)))) {
#else
                    if (treo_vm_use_direct) {
#endif
                        void *target = treo_vm_targets[(u8)*runtime->pc];
                        if (target) {
#if JARBOX_DESKTOP_DIRECT_DISPATCH
                            if(!desktop_direct_seen){desktop_direct_seen=1;desktop_direct_note();}
#endif
                            goto *target;
                        }
                        goto treo_vm_label_default;
                    }
#endif
                    switch (*runtime->pc) {

                        case op_nop: TREO_VM_HANDLER(op_nop) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("nop\n");
#endif
                            runtime->pc++;

                            break;
                        }

                        case op_aconst_null: TREO_VM_HANDLER(op_aconst_null) {
                            (sp++)->rvalue = NULL;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("aconst_null: push %d into stack\n", 0);
#endif
                            runtime->pc++;

                            break;
                        }

                        case op_iconst_m1: TREO_VM_HANDLER(op_iconst_m1) {
                            (sp++)->ivalue = -1;
                            runtime->pc++;
                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }


                        case op_iconst_0: TREO_VM_HANDLER(op_iconst_0) {
                            (sp++)->ivalue = 0;
                            runtime->pc++;
                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }


                        case op_iconst_1: TREO_VM_HANDLER(op_iconst_1) {
                            (sp++)->ivalue = 1;
                            runtime->pc++;
                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }


                        case op_iconst_2: TREO_VM_HANDLER(op_iconst_2) {
                            (sp++)->ivalue = 2;
                            runtime->pc++;
                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }


                        case op_iconst_3: TREO_VM_HANDLER(op_iconst_3) {
                            (sp++)->ivalue = 3;
                            runtime->pc++;
                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }


                        case op_iconst_4: TREO_VM_HANDLER(op_iconst_4) {
                            (sp++)->ivalue = 4;
                            runtime->pc++;
                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }


                        case op_iconst_5: TREO_VM_HANDLER(op_iconst_5) {
                            (sp++)->ivalue = 5;
                            runtime->pc++;
                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }


                        case op_lconst_0: TREO_VM_HANDLER(op_lconst_0) {
                            (sp++)->lvalue = 0;
                            sp++;
                            runtime->pc++;
                            break;
                        }


                        case op_lconst_1: TREO_VM_HANDLER(op_lconst_1) {
                            (sp++)->lvalue = 1;
                            sp++;
                            runtime->pc++;
                            break;
                        }


                        case op_fconst_0: TREO_VM_HANDLER(op_fconst_0) {
                            (sp++)->fvalue = 0;
                            runtime->pc++;
                            break;
                        }


                        case op_fconst_1: TREO_VM_HANDLER(op_fconst_1) {
                            (sp++)->fvalue = 1;
                            runtime->pc++;
                            break;
                        }


                        case op_fconst_2: TREO_VM_HANDLER(op_fconst_2) {
                            (sp++)->fvalue = 2;
                            runtime->pc++;
                            break;
                        }


                        case op_dconst_0: TREO_VM_HANDLER(op_dconst_0) {
                            (sp++)->dvalue = 0;
                            sp++;
                            runtime->pc++;
                            break;
                        }


                        case op_dconst_1: TREO_VM_HANDLER(op_dconst_1) {
                            (sp++)->dvalue = 1;
                            sp++;
                            runtime->pc++;
                            break;
                        }


                        case op_bipush: TREO_VM_HANDLER(op_bipush) {

                            (sp++)->ivalue = (s8) runtime->pc[1];
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("bipush a byte %d onto the stack \n", (sp - 1)->ivalue);
#endif
                            runtime->pc += 2;

                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }


                        case op_sipush: TREO_VM_HANDLER(op_sipush) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("sipush value %d\n", *((s16 *) (runtime->pc + 1)));
#endif
                            (sp++)->ivalue = *((s16 *) (runtime->pc + 1));
                            runtime->pc += 3;

                            TREO_VM_FUSE_INT_CONSTANT();
                            break;
                        }

                        case op_ldc: TREO_VM_HANDLER(op_ldc)
                        case op_ldc_w: TREO_VM_HANDLER(op_ldc_w) {
                            if (*runtime->pc == op_ldc) {
                                idx = runtime->pc[1];
                                runtime->pc += 2;
                            } else {
                                idx = *((u16 *) (runtime->pc + 1));
                                runtime->pc += 3;
                            }
                            ConstantItem *item = class_get_constant_item(clazz, idx);
                            switch (item->tag) {
                                case CONSTANT_INTEGER:
                                case CONSTANT_FLOAT: {
                                    ival1 = class_get_constant_integer(clazz, idx);
                                    (sp++)->ivalue = ival1;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                    invoke_deepth(runtime);
                                    jvm_printf("ldc: [%x] \n", ival1);
#endif
                                    break;
                                }
                                case CONSTANT_STRING_REF: {
                                    ConstantUTF8 *cutf = class_get_constant_utf8(clazz, class_get_constant_stringref(clazz, idx)->stringIndex);
                                    (sp++)->rvalue = cutf->jstr;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                    invoke_deepth(runtime);
                                    jvm_printf("ldc: [%llx] =\"%s\"\n", (s64) (intptr_t) cutf->jstr, utf8_cstr(cutf->utfstr));
#endif
                                    break;
                                }
                                case CONSTANT_CLASS: {
                                    stack->sp = sp;
                                    other = classes_load_get_with_clinit(clazz->jloader, class_get_constant_classref(clazz, idx)->name, runtime);
                                    if (!other->ins_class) {
                                        other->ins_class = insOfJavaLangClass_create_get(runtime, other);
                                    }
                                    sp = stack->sp;
                                    (sp++)->rvalue = other->ins_class;
                                    break;
                                }
                                default: {
                                    jvm_printf("ldc: something not implemention \n");
                                }
                            }
                            break;
                        }


                        case op_ldc2_w: TREO_VM_HANDLER(op_ldc2_w) {

                            lval1 = class_get_constant_long(clazz, *((u16 *) (runtime->pc + 1)));//long or double
                            (sp++)->lvalue = lval1;
                            sp++;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ldc2_w: push a constant(%d) [%llx] onto the stack \n", *((u16 *) (runtime->pc + 1)), (sp - 2)->lvalue);
#endif
                            runtime->pc += 3;

                            break;
                        }


                        case op_iload: TREO_VM_HANDLER(op_iload)
                        case op_fload: TREO_VM_HANDLER(op_fload) {
                            (sp++)->ivalue = localvar[(u8) runtime->pc[1]].ivalue;
                            runtime->pc += 2;
                            break;
                        }

                        case op_aload: TREO_VM_HANDLER(op_aload) {
                            (sp++)->rvalue = localvar[(u8) runtime->pc[1]].rvalue;
                            runtime->pc += 2;
                            break;
                        }


                        case op_lload: TREO_VM_HANDLER(op_lload)
                        case op_dload: TREO_VM_HANDLER(op_dload) {
                            (sp++)->lvalue = localvar[(u8) runtime->pc[1]].lvalue;
                            sp++;
                            runtime->pc += 2;
                            break;
                        }

                        case op_fload_0: TREO_VM_HANDLER(op_fload_0)
                        case op_iload_0: TREO_VM_HANDLER(op_iload_0) {
                            (sp++)->ivalue = localvar[0].ivalue;
                            runtime->pc++;
                            break;
                        }

                        case op_fload_1: TREO_VM_HANDLER(op_fload_1)
                        case op_iload_1: TREO_VM_HANDLER(op_iload_1) {
                            (sp++)->ivalue = localvar[1].ivalue;
                            runtime->pc++;
                            break;
                        }

                        case op_fload_2: TREO_VM_HANDLER(op_fload_2)
                        case op_iload_2: TREO_VM_HANDLER(op_iload_2) {
                            (sp++)->ivalue = localvar[2].ivalue;
                            runtime->pc++;
                            break;
                        }

                        case op_fload_3: TREO_VM_HANDLER(op_fload_3)
                        case op_iload_3: TREO_VM_HANDLER(op_iload_3) {
                            (sp++)->ivalue = localvar[3].ivalue;
                            runtime->pc++;
                            break;
                        }

                        case op_dload_0: TREO_VM_HANDLER(op_dload_0)
                        case op_lload_0: TREO_VM_HANDLER(op_lload_0) {
                            (sp++)->lvalue = localvar[0].lvalue;
                            (sp++);
                            runtime->pc++;
                            break;
                        }

                        case op_dload_1: TREO_VM_HANDLER(op_dload_1)
                        case op_lload_1: TREO_VM_HANDLER(op_lload_1) {
                            (sp++)->lvalue = localvar[1].lvalue;
                            (sp++);
                            runtime->pc++;
                            break;
                        }

                        case op_dload_2: TREO_VM_HANDLER(op_dload_2)
                        case op_lload_2: TREO_VM_HANDLER(op_lload_2) {
                            (sp++)->lvalue = localvar[2].lvalue;
                            (sp++);
                            runtime->pc++;
                            break;
                        }

                        case op_dload_3: TREO_VM_HANDLER(op_dload_3)
                        case op_lload_3: TREO_VM_HANDLER(op_lload_3) {
                            (sp++)->lvalue = localvar[3].lvalue;
                            (sp++);
                            runtime->pc++;
                            break;
                        }

                        case op_aload_0: TREO_VM_HANDLER(op_aload_0) {
                            (sp++)->rvalue = localvar[0].rvalue;
                            runtime->pc++;
                            TREO_VM_FUSE_ALOAD_FIELD();
                            break;
                        }


                        case op_aload_1: TREO_VM_HANDLER(op_aload_1) {
                            (sp++)->rvalue = localvar[1].rvalue;
                            runtime->pc++;
                            TREO_VM_FUSE_ALOAD_FIELD();
                            break;
                        }


                        case op_aload_2: TREO_VM_HANDLER(op_aload_2) {
                            (sp++)->rvalue = localvar[2].rvalue;
                            runtime->pc++;
                            TREO_VM_FUSE_ALOAD_FIELD();
                            break;
                        }


                        case op_aload_3: TREO_VM_HANDLER(op_aload_3) {
                            (sp++)->rvalue = localvar[3].rvalue;
                            runtime->pc++;
                            TREO_VM_FUSE_ALOAD_FIELD();
                            break;
                        }


                        case op_iaload: TREO_VM_HANDLER(op_iaload)
                        case op_faload: TREO_VM_HANDLER(op_faload) {
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                ival1 = *((s32 *) (ins->arr_body) + idx);
                                (sp++)->ivalue = ival1;
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                                if(lab_latency_event>>10==25)
                                    jarbox_lab_latency_array(runtime,ins,idx,ival1,4);
#endif


#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("if_aload push arr[%llx].(%d)=%x:%d:%lf into stack\n", (u64) (intptr_t) ins, idx, ival1, ival1, *(f32 *) &ival1);
#endif
                                runtime->pc++;
                            }
                            break;
                        }


                        case op_laload: TREO_VM_HANDLER(op_laload)
                        case op_daload: TREO_VM_HANDLER(op_daload) {
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                lval1 = *(((s64 *) ins->arr_body) + idx);
                                (sp++)->lvalue = lval1;
                                (sp++);
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("ld_aload push arr[%llx].(%d)=%llx:%lld:%lf into stack\n", (u64) (intptr_t) ins, idx, lval1, lval1, *(f64 *) &lval1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_aaload: TREO_VM_HANDLER(op_aaload) {
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                rval1 = *(((__refer *) ins->arr_body) + idx);
                                (sp++)->rvalue = rval1;
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                                jarbox_lab_latency_array(runtime,ins,idx,0,3);
#endif

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("aaload push arr[%llx].(%d)=%llx:%lld into stack\n", (u64) (intptr_t) ins, idx, (s64) (intptr_t) rval1, (s64) (intptr_t) rval1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_baload: TREO_VM_HANDLER(op_baload) {
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                ival1 = *(((s8 *) ins->arr_body) + idx);
                                (sp++)->ivalue = ival1;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iaload push arr[%llx].(%d)=%x:%d:%lf into stack\n", (u64) (intptr_t) ins, idx, ival1, ival1, *(f32 *) &ival1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_caload: TREO_VM_HANDLER(op_caload) {
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                ival1 = *(((u16 *) ins->arr_body) + idx);
                                (sp++)->ivalue = ival1;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iaload push arr[%llx].(%d)=%x:%d:%lf into stack\n", (u64) (intptr_t) ins, idx, ival1, ival1, *(f32 *) &ival1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_saload: TREO_VM_HANDLER(op_saload) {
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                ival1 = *(((s16 *) ins->arr_body) + idx);
                                (sp++)->ivalue = ival1;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iaload push arr[%llx].(%d)=%x:%d:%lf into stack\n", (u64) (intptr_t) ins, idx, ival1, ival1, *(f32 *) &ival1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_istore: TREO_VM_HANDLER(op_istore)
                        case op_fstore: TREO_VM_HANDLER(op_fstore) {
                            localvar[(u8) runtime->pc[1]].ivalue = (--sp)->ivalue;
                            runtime->pc += 2;
                            break;
                        }

                        case op_astore: TREO_VM_HANDLER(op_astore) {
                            localvar[(u8) runtime->pc[1]].rvalue = (--sp)->rvalue;
                            runtime->pc += 2;
                            break;
                        }


                        case op_lstore: TREO_VM_HANDLER(op_lstore)
                        case op_dstore: TREO_VM_HANDLER(op_dstore) {
                            --sp;
                            --sp;
                            localvar[(u8) runtime->pc[1]].lvalue = (sp)->lvalue;
                            runtime->pc += 2;

                            break;
                        }

                        case op_fstore_0: TREO_VM_HANDLER(op_fstore_0)
                        case op_istore_0: TREO_VM_HANDLER(op_istore_0) {
                            localvar[0].ivalue = (--sp)->ivalue;
                            runtime->pc++;
                            break;
                        }

                        case op_fstore_1: TREO_VM_HANDLER(op_fstore_1)
                        case op_istore_1: TREO_VM_HANDLER(op_istore_1) {
                            localvar[1].ivalue = (--sp)->ivalue;
                            runtime->pc++;
                            break;
                        }

                        case op_fstore_2: TREO_VM_HANDLER(op_fstore_2)
                        case op_istore_2: TREO_VM_HANDLER(op_istore_2) {
                            localvar[2].ivalue = (--sp)->ivalue;
                            runtime->pc++;
                            break;
                        }

                        case op_fstore_3: TREO_VM_HANDLER(op_fstore_3)
                        case op_istore_3: TREO_VM_HANDLER(op_istore_3) {
                            localvar[3].ivalue = (--sp)->ivalue;
                            runtime->pc++;
                            break;
                        }

                        case op_dstore_0: TREO_VM_HANDLER(op_dstore_0)
                        case op_lstore_0: TREO_VM_HANDLER(op_lstore_0) {
                            --sp;
                            localvar[0].lvalue = (--sp)->lvalue;
                            runtime->pc++;
                            break;
                        }

                        case op_dstore_1: TREO_VM_HANDLER(op_dstore_1)
                        case op_lstore_1: TREO_VM_HANDLER(op_lstore_1) {
                            --sp;
                            localvar[1].lvalue = (--sp)->lvalue;
                            runtime->pc++;
                            break;
                        }

                        case op_dstore_2: TREO_VM_HANDLER(op_dstore_2)
                        case op_lstore_2: TREO_VM_HANDLER(op_lstore_2) {
                            --sp;
                            localvar[2].lvalue = (--sp)->lvalue;
                            runtime->pc++;
                            break;
                        }

                        case op_dstore_3: TREO_VM_HANDLER(op_dstore_3)
                        case op_lstore_3: TREO_VM_HANDLER(op_lstore_3) {
                            --sp;
                            localvar[3].lvalue = (--sp)->lvalue;
                            runtime->pc++;
                            break;
                        }

                        case op_astore_0: TREO_VM_HANDLER(op_astore_0) {
                            localvar[0].rvalue = (--sp)->rvalue;
                            runtime->pc++;
                            break;
                        }


                        case op_astore_1: TREO_VM_HANDLER(op_astore_1) {
                            localvar[1].rvalue = (--sp)->rvalue;
                            runtime->pc++;
                            break;
                        }


                        case op_astore_2: TREO_VM_HANDLER(op_astore_2) {
                            localvar[2].rvalue = (--sp)->rvalue;
                            runtime->pc++;
                            break;
                        }


                        case op_astore_3: TREO_VM_HANDLER(op_astore_3) {
                            localvar[3].rvalue = (--sp)->rvalue;
                            runtime->pc++;
                            break;
                        }


                        case op_fastore: TREO_VM_HANDLER(op_fastore)
                        case op_iastore: TREO_VM_HANDLER(op_iastore) {
                            ival1 = (--sp)->ivalue;
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                *(((s32 *) ins->arr_body) + idx) = ival1;
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                                jarbox_lab_latency_array(runtime,ins,idx,ival1,2);
#endif

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iastore: save array[%llx].(%d)=%d)\n", (s64) (intptr_t) ins, idx, ival1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_dastore: TREO_VM_HANDLER(op_dastore)
                        case op_lastore: TREO_VM_HANDLER(op_lastore) {
                            --sp;
                            lval1 = (--sp)->lvalue;
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                *(((s64 *) ins->arr_body) + idx) = lval1;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iastore: save array[%llx].(%d)=%lld)\n", (s64) (intptr_t) ins, idx, lval1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_aastore: TREO_VM_HANDLER(op_aastore) {
                            rval1 = (--sp)->rvalue;
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                                jarbox_lab_latency_array(runtime,ins,idx,0,1);
#endif
                                *(((__refer *) ins->arr_body) + idx) = rval1;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iastore: save array[%llx].(%d)=%llx)\n", (s64) (intptr_t) ins, idx, (s64) (intptr_t) rval1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_bastore: TREO_VM_HANDLER(op_bastore) {
                            ival1 = (--sp)->ivalue;
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                *(((s8 *) ins->arr_body) + idx) = (s8) ival1;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iastore: save array[%llx].(%d)=%d)\n", (s64) (intptr_t) ins, idx, ival1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_castore: TREO_VM_HANDLER(op_castore) {
                            ival1 = (--sp)->ivalue;
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                *(((u16 *) ins->arr_body) + idx) = (u16) ival1;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iastore: save array[%llx].(%d)=%d)\n", (s64) (intptr_t) ins, idx, ival1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_sastore: TREO_VM_HANDLER(op_sastore) {
                            ival1 = (--sp)->ivalue;
                            idx = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else if (idx < 0 || idx >= ins->arr_length) {
                                goto label_outofbounds_throw;
                            } else {
                                *(((s16 *) ins->arr_body) + idx) = (s16) ival1;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("iastore: save array[%llx].(%d)=%d)\n", (s64) (intptr_t) ins, idx, ival1);
#endif

                                runtime->pc++;
                            }
                            break;
                        }


                        case op_pop: TREO_VM_HANDLER(op_pop) {
                            --sp;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("pop\n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_pop2: TREO_VM_HANDLER(op_pop2) {
                            --sp;
                            --sp;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("pop2\n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dup: TREO_VM_HANDLER(op_dup) {
                            *(sp - 0) = *(sp - 1);
                            sp++;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dup\n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dup_x1: TREO_VM_HANDLER(op_dup_x1) {
                            *(sp - 0) = *(sp - 1);
                            *(sp - 1) = *(sp - 2);
                            *(sp - 2) = *(sp - 0);
                            sp++;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dup_x1\n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dup_x2: TREO_VM_HANDLER(op_dup_x2) {
                            *(sp - 0) = *(sp - 1);
                            *(sp - 1) = *(sp - 2);
                            *(sp - 2) = *(sp - 3);
                            *(sp - 3) = *(sp - 0);
                            sp++;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dup_x2 \n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dup2: TREO_VM_HANDLER(op_dup2) {
                            *(sp - 0) = *(sp - 2);
                            *(sp + 1) = *(sp - 1);
                            sp++;
                            sp++;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dup2\n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dup2_x1: TREO_VM_HANDLER(op_dup2_x1) {
                            sp++;
                            sp++;
                            *(sp - 1) = *(sp - 3);
                            *(sp - 2) = *(sp - 4);
                            *(sp - 3) = *(sp - 5);
                            *(sp - 5) = *(sp - 2);
                            *(sp - 4) = *(sp - 1);


#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dup2_x1\n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dup2_x2: TREO_VM_HANDLER(op_dup2_x2) {
                            sp++;
                            sp++;
                            *(sp - 1) = *(sp - 3);
                            *(sp - 2) = *(sp - 4);
                            *(sp - 3) = *(sp - 5);
                            *(sp - 4) = *(sp - 6);
                            *(sp - 6) = *(sp - 2);
                            *(sp - 5) = *(sp - 1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dup2_x2\n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_swap: TREO_VM_HANDLER(op_swap) {

                            *(sp - 0) = *(sp - 2);
                            *(sp - 2) = *(sp - 1);
                            *(sp - 1) = *(sp - 0);


#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("swap\n");
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_iadd: TREO_VM_HANDLER(op_iadd) {

                            --sp;
                            (sp - 1)->ivalue = jarbox_java_iadd((sp - 1)->ivalue, (sp - 0)->ivalue);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("iadd:  %d\n", (sp - 1)->ivalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_ladd: TREO_VM_HANDLER(op_ladd) {
                            --sp;
                            --sp;
                            (sp - 2)->lvalue = jarbox_java_ladd((sp - 2)->lvalue, (sp - 0)->lvalue);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ladd:  %lld\n", (sp - 2)->lvalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_fadd: TREO_VM_HANDLER(op_fadd) {
                            --sp;
                            (sp - 1)->fvalue += (sp - 0)->fvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("fadd:  %f\n", (sp - 1)->fvalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dadd: TREO_VM_HANDLER(op_dadd) {
                            --sp;
                            --sp;
                            (sp - 2)->dvalue += (sp - 0)->dvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dadd:  %lf\n", (sp - 2)->dvalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_isub: TREO_VM_HANDLER(op_isub) {
                            --sp;
                            (sp - 1)->ivalue = jarbox_java_isub((sp - 1)->ivalue, (sp - 0)->ivalue);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("isub :  %d\n", (sp - 1)->ivalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_lsub: TREO_VM_HANDLER(op_lsub) {
                            --sp;
                            --sp;
                            (sp - 2)->lvalue = jarbox_java_lsub((sp - 2)->lvalue, (sp - 0)->lvalue);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lsub:  %lld\n", (sp - 2)->lvalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_fsub: TREO_VM_HANDLER(op_fsub) {
                            --sp;
                            (sp - 1)->fvalue -= (sp - 0)->fvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("fsub:  %f\n", (sp - 1)->fvalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dsub: TREO_VM_HANDLER(op_dsub) {
                            --sp;
                            --sp;
                            (sp - 2)->dvalue -= (sp - 0)->dvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dsub:  %lf\n", (sp - 2)->dvalue);
#endif

                            runtime->pc++;

                            break;
                        }


                        case op_imul: TREO_VM_HANDLER(op_imul) {

                            --sp;
                            (sp - 1)->ivalue = jarbox_java_imul((sp - 1)->ivalue, (sp - 0)->ivalue);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("imul:  %d\n", (sp - 1)->ivalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_lmul: TREO_VM_HANDLER(op_lmul) {
                            --sp;
                            --sp;
                            (sp - 2)->lvalue = jarbox_java_lmul((sp - 2)->lvalue, (sp - 0)->lvalue);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lmul:  %lld\n", (sp - 2)->lvalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_fmul: TREO_VM_HANDLER(op_fmul) {
                            --sp;
                            (sp - 1)->fvalue *= (sp - 0)->fvalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("fmul:  %f\n", (sp - 1)->fvalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_dmul: TREO_VM_HANDLER(op_dmul) {
                            --sp;
                            --sp;
                            (sp - 2)->dvalue *= (sp - 0)->dvalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dmul:  %lf\n", (sp - 2)->dvalue);
#endif
                            runtime->pc++;

                            break;
                        }


                        case op_idiv: TREO_VM_HANDLER(op_idiv) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("idiv:  %d\n", (sp - 1)->ivalue);
#endif
                            if (!(sp - 1)->ivalue) {
                                goto label_arrithmetic_throw;
                            } else {
                                --sp;
                                (sp - 1)->ivalue = jarbox_java_idiv((sp - 1)->ivalue, (sp - 0)->ivalue);
                                runtime->pc++;
                            }

                            break;
                        }


                        case op_ldiv: TREO_VM_HANDLER(op_ldiv) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ldiv:  %lld\n", (sp - 2)->lvalue);
#endif
                            if (!(sp - 2)->lvalue) {
                                goto label_arrithmetic_throw;
                            } else {
                                --sp;
                                --sp;
                                (sp - 2)->lvalue = jarbox_java_ldiv((sp - 2)->lvalue, (sp - 0)->lvalue);
                                runtime->pc++;
                            }

                            break;
                        }


                        case op_fdiv: TREO_VM_HANDLER(op_fdiv) {
                            // there isn't runtime exception throw
                            // https://github.com/digitalgust/miniJVM/issues/30
                            --sp;
                            (sp - 1)->fvalue /= (sp - 0)->fvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("fdiv:  %f\n", (sp - 1)->fvalue);
#endif
                            runtime->pc++;
                            break;
                        }

                        case op_ddiv: TREO_VM_HANDLER(op_ddiv) {
                            // there isn't runtime exception throw
                            // https://github.com/digitalgust/miniJVM/issues/30
                            --sp;
                            --sp;
                            (sp - 2)->dvalue /= (sp - 0)->dvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ddiv:  %lf\n", (sp - 2)->dvalue);
#endif
                            runtime->pc++;
                            break;
                        }


                        case op_irem: TREO_VM_HANDLER(op_irem) {
                            if (!(sp - 1)->ivalue) {
                                goto label_arrithmetic_throw;
                            } else {
                                --sp;
                                (sp - 1)->ivalue = jarbox_java_irem((sp - 1)->ivalue, (sp - 0)->ivalue);
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("irem:  %d\n", (sp - 1)->ivalue);
#endif
                                runtime->pc++;
                            }
                            break;
                        }


                        case op_lrem: TREO_VM_HANDLER(op_lrem) {
                            if (!(sp - 2)->lvalue) {
                                goto label_arrithmetic_throw;
                            } else {
                                --sp;
                                --sp;
                                (sp - 2)->lvalue = jarbox_java_lrem((sp - 2)->lvalue, (sp - 0)->lvalue);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("lrem:  %lld\n", (sp - 2)->lvalue);
#endif
                                runtime->pc++;
                            }
                            break;
                        }


                        case op_frem: TREO_VM_HANDLER(op_frem) {
                            // there isn't runtime exception throw
                            // https://github.com/digitalgust/miniJVM/issues/30
                            --sp;
                            fval1 = (sp - 0)->fvalue;
                            fval2 = (sp - 1)->fvalue;
                            f32 v = fval2 - ((s32) (fval2 / fval1) * fval1);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("frem:  %f\n", (sp - 1)->fvalue);
#endif
                            (sp - 1)->fvalue = v;
                            runtime->pc++;
                            break;
                        }


                        case op_drem: TREO_VM_HANDLER(op_drem) {
                            // there isn't runtime exception throw
                            // https://github.com/digitalgust/miniJVM/issues/30
                            --sp;
                            --sp;
                            dval1 = (sp - 0)->dvalue;
                            dval2 = (sp - 2)->dvalue;
                            f64 v = dval2 - ((s64) (dval2 / dval1) * dval1);;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("drem:  %lf\n", (sp - 2)->dvalue);
#endif
                            (sp - 2)->dvalue = v;
                            runtime->pc++;
                            break;
                        }


                        case op_ineg: TREO_VM_HANDLER(op_ineg) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ineg:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->ivalue = jarbox_java_isub(0, (sp - 1)->ivalue);
                            runtime->pc++;

                            break;
                        }


                        case op_lneg: TREO_VM_HANDLER(op_lneg) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lneg:  %lld\n", (sp - 2)->lvalue);
#endif
                            (sp - 2)->lvalue = jarbox_java_lsub(0, (sp - 2)->lvalue);
                            runtime->pc++;

                            break;
                        }


                        case op_fneg: TREO_VM_HANDLER(op_fneg) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("fneg:  %f\n", (sp - 1)->fvalue);
#endif
                            (sp - 1)->fvalue = -(sp - 1)->fvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_dneg: TREO_VM_HANDLER(op_dneg) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("dneg:  %lf\n", (sp - 2)->dvalue);
#endif
                            (sp - 2)->dvalue = -(sp - 2)->dvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_ishl: TREO_VM_HANDLER(op_ishl) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ishl: %x << %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue = jarbox_java_ishl((sp - 1)->ivalue, (sp - 0)->ivalue);
                            runtime->pc++;

                            break;
                        }


                        case op_lshl: TREO_VM_HANDLER(op_lshl) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lshl: %llx << %x  \n", (sp - 3)->lvalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 2)->lvalue = jarbox_java_lshl((sp - 2)->lvalue, (sp - 0)->ivalue);
                            runtime->pc++;

                            break;
                        }


                        case op_ishr: TREO_VM_HANDLER(op_ishr) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ishr: %x >> %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue = jarbox_java_ishr((sp - 1)->ivalue, (sp - 0)->ivalue);
                            runtime->pc++;

                            break;
                        }


                        case op_lshr: TREO_VM_HANDLER(op_lshr) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lshr: %llx >> %x  \n", (sp - 3)->lvalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 2)->lvalue = jarbox_java_lshr((sp - 2)->lvalue, (sp - 0)->ivalue);
                            runtime->pc++;

                            break;
                        }


                        case op_iushr: TREO_VM_HANDLER(op_iushr) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("iushr: %x >>> %x  \n", (sp - 2)->uivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->uivalue >>= ((u32)(sp - 0)->ivalue & 31u);
                            runtime->pc++;

                            break;
                        }


                        case op_lushr: TREO_VM_HANDLER(op_lushr) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lushr: %llx >>> %x   \n", (sp - 3)->ulvalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 2)->ulvalue >>= ((u32)(sp - 0)->ivalue & 63u);
                            runtime->pc++;

                            break;
                        }


                        case op_iand: TREO_VM_HANDLER(op_iand) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("iand: %x & %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue &= (sp - 0)->ivalue;
                            runtime->pc++;

                            break;
                        }


                        case op_land: TREO_VM_HANDLER(op_land) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("land: %llx  &  %llx  \n", (sp - 4)->lvalue, (sp - 2)->lvalue);
#endif
                            --sp;
                            --sp;
                            (sp - 2)->lvalue &= (sp - 0)->lvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_ior: TREO_VM_HANDLER(op_ior) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ior: %x & %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue |= (sp - 0)->ivalue;
                            runtime->pc++;

                            break;
                        }


                        case op_lor: TREO_VM_HANDLER(op_lor) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lor: %llx  |  %llx   \n", (sp - 4)->lvalue, (sp - 2)->lvalue);
#endif
                            --sp;
                            --sp;
                            (sp - 2)->lvalue |= (sp - 0)->lvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_ixor: TREO_VM_HANDLER(op_ixor) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ixor: %x ^ %x  \n", (sp - 2)->ivalue, (sp - 1)->ivalue);
#endif
                            --sp;
                            (sp - 1)->ivalue ^= (sp - 0)->ivalue;
                            runtime->pc++;

                            break;
                        }


                        case op_lxor: TREO_VM_HANDLER(op_lxor) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lxor: %llx  ^  %llx  \n", (sp - 4)->lvalue, (sp - 2)->lvalue);
#endif
                            --sp;
                            --sp;
                            (sp - 2)->lvalue ^= (sp - 0)->lvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_iinc: TREO_VM_HANDLER(op_iinc) {
                            localvar[(u8) runtime->pc[1]].ivalue = jarbox_java_iadd(localvar[(u8) runtime->pc[1]].ivalue, (s8) runtime->pc[2]);
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("iinc: localvar(%d) = %d , inc %d\n", (u8) runtime->pc[1], runtime->localvar[(u8) runtime->pc[1]].ivalue, (s8) runtime->pc[2]);
#endif

                            break;
                        }


                        case op_i2l: TREO_VM_HANDLER(op_i2l) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("i2l:  %d\n", (sp - 1)->ivalue);
#endif
                            ++sp;
                            (sp - 2)->lvalue = (s64) (sp - 2)->ivalue;
                            runtime->pc++;

                            break;
                        }


                        case op_i2f: TREO_VM_HANDLER(op_i2f) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("i2f:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->fvalue = (f32) (sp - 1)->ivalue;
                            runtime->pc++;

                            break;
                        }


                        case op_i2d: TREO_VM_HANDLER(op_i2d) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("i2d:  %d\n", (sp - 1)->ivalue);
#endif
                            ++sp;
                            (sp - 2)->dvalue = (f64) (sp - 2)->ivalue;
                            runtime->pc++;

                            break;
                        }


                        case op_l2i: TREO_VM_HANDLER(op_l2i) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("l2i:  %lld\n", (sp - 2)->lvalue);
#endif
                            --sp;
                            (sp - 1)->ivalue = (s32) (sp - 1)->lvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_l2f: TREO_VM_HANDLER(op_l2f) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("l2f:  %lld\n", (sp - 2)->lvalue);
#endif
                            --sp;
                            (sp - 1)->fvalue = (f32) (sp - 1)->lvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_l2d: TREO_VM_HANDLER(op_l2d) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("l2d:  %lld\n", (sp - 2)->lvalue);
#endif
                            (sp - 2)->dvalue = (f64) (sp - 2)->lvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_f2i: TREO_VM_HANDLER(op_f2i) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("f2i: %f\n", (sp - 1)->fvalue);
#endif
                            (sp - 1)->ivalue = (s32) (sp - 1)->fvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_f2l: TREO_VM_HANDLER(op_f2l) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("f2l: %f\n", (sp - 1)->fvalue);
#endif
                            ++sp;
                            (sp - 2)->lvalue = (s64) (sp - 2)->fvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_f2d: TREO_VM_HANDLER(op_f2d) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("f2d: %f\n", (sp - 1)->fvalue);
#endif
                            ++sp;
                            (sp - 2)->dvalue = (f64) (sp - 2)->fvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_d2i: TREO_VM_HANDLER(op_d2i) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("d2i: %lf\n", (sp - 2)->dvalue);
#endif
                            --sp;
                            (sp - 1)->ivalue = (s32) (sp - 1)->dvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_d2l: TREO_VM_HANDLER(op_d2l) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("d2l: %lf\n", (sp - 2)->dvalue);
#endif
                            (sp - 2)->lvalue = (s64) (sp - 2)->dvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_d2f: TREO_VM_HANDLER(op_d2f) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("d2f: %lf\n", (sp - 2)->dvalue);
#endif
                            --sp;
                            (sp - 1)->fvalue = (f32) (sp - 1)->dvalue;
                            runtime->pc++;

                            break;
                        }


                        case op_i2b: TREO_VM_HANDLER(op_i2b) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("i2b:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->ivalue = (s8) (sp - 1)->ivalue;
                            runtime->pc++;

                            break;
                        }


                        case op_i2c: TREO_VM_HANDLER(op_i2c) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("i2c:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->ivalue = (u16) (sp - 1)->ivalue;
                            runtime->pc++;

                            break;
                        }

                        case op_i2s: TREO_VM_HANDLER(op_i2s) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("i2s:  %d\n", (sp - 1)->ivalue);
#endif
                            (sp - 1)->ivalue = (s16) (sp - 1)->ivalue;
                            runtime->pc++;

                            break;
                        }


                        case op_lcmp: TREO_VM_HANDLER(op_lcmp) {
                            --sp;
                            lval1 = (--sp)->lvalue;
                            --sp;
                            lval2 = (--sp)->lvalue;
                            s32 result = lval2 == lval1 ? 0 : (lval2 > lval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("lcmp: %llx cmp %llx = %d\n", lval2, lval1, result);
#endif
                            (sp++)->ivalue = result;

                            runtime->pc++;

                            break;
                        }


                        case op_fcmpl: TREO_VM_HANDLER(op_fcmpl) {
                            fval1 = (--sp)->fvalue;
                            fval2 = (--sp)->fvalue;
                            if ((sp + 0)->uivalue == 0x7fc00000 || (sp + 1)->uivalue == 0x7fc00000) {
                                (sp++)->ivalue = -1;
                            } else {
                                s32 result = fval2 == fval1 ? 0 : (fval2 > fval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("fcmpl: %f < %f = %d\n", fval2, fval1, result);
#endif
                                (sp++)->ivalue = result;
                            }
                            runtime->pc++;

                            break;
                        }


                        case op_fcmpg: TREO_VM_HANDLER(op_fcmpg) {
                            fval1 = (--sp)->fvalue;
                            fval2 = (--sp)->fvalue;
                            if ((sp + 0)->uivalue == 0x7fc00000 || (sp + 1)->uivalue == 0x7fc00000) {
                                (sp++)->ivalue = 1;
                            } else {
                                s32 result = fval2 == fval1 ? 0 : (fval2 > fval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("fcmpg: %f > %f = %d\n", fval2, fval1, result);
#endif
                                (sp++)->ivalue = result;
                            }
                            runtime->pc++;

                            break;
                        }


                        case op_dcmpl: TREO_VM_HANDLER(op_dcmpl) {
                            --sp;
                            dval1 = (--sp)->dvalue;
                            --sp;
                            dval2 = (--sp)->dvalue;
                            if ((sp + 0)->ulvalue == 0x7ff8000000000000L || (sp + 2)->ulvalue == 0x7ff8000000000000L) {
                                (sp++)->ivalue = -1;
                            } else {
                                s32 result = dval2 == dval1 ? 0 : (dval2 > dval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("dcmpl: %lf < %lf = %d\n", lval2, dval1, result);
#endif
                                (sp++)->ivalue = result;
                            }
                            runtime->pc++;

                            break;
                        }


                        case op_dcmpg: TREO_VM_HANDLER(op_dcmpg) {
                            --sp;
                            dval1 = (--sp)->dvalue;
                            --sp;
                            dval2 = (--sp)->dvalue;
                            if ((sp + 0)->ulvalue == 0x7ff8000000000000L || (sp + 2)->ulvalue == 0x7ff8000000000000L) {
                                (sp++)->ivalue = 1;
                            } else {
                                s32 result = dval2 == dval1 ? 0 : (dval2 > dval1 ? 1 : -1);

#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("dcmpg: %lf > %lf = %d\n", lval2, dval1, result);
#endif
                                (sp++)->ivalue = result;
                            }
                            runtime->pc++;

                            break;
                        }


                        case op_ifeq: TREO_VM_HANDLER(op_ifeq) {
                            ival1 = (--sp)->ivalue;
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                            // Detect any equivalent duplicated version check,
                            // including obfuscated copies not in the old PC list.
                            if (treo_nso_init_for_runtime(runtime) &&
                                treo_diag_version_gate(runtime, ca) &&
                                jvm_bridge_mod_protocol_note_slot()) {
                                char event[180];
                                snprintf(event, sizeof(event),
                                         "mod_version_status:source=%.64s.%.40s,pc=%ld,accepted=%d",
                                         utf8_cstr(clazz->name), utf8_cstr(method->name),
                                         (long)(runtime->pc - ca->code), ival1 != 0);
                                jvm_bridge_note_net_trace(event);
                            }
#endif
                            if (ival1 == 0) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ifeq: %d != 0  then jump \n", ival1);
#endif


                            break;
                        }


                        case op_ifne: TREO_VM_HANDLER(op_ifne) {
                            ival1 = (--sp)->ivalue;
                            if (ival1 != 0) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ifne: %d != 0  then jump\n", ival1);
#endif


                            break;
                        }


                        case op_iflt: TREO_VM_HANDLER(op_iflt) {
                            ival1 = (--sp)->ivalue;
                            if (ival1 < 0) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("iflt: %d < 0  then jump  \n", ival1);
#endif


                            break;
                        }


                        case op_ifge: TREO_VM_HANDLER(op_ifge) {
                            ival1 = (--sp)->ivalue;
                            if (ival1 >= 0) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ifge: %d >= 0  then jump \n", ival1);
#endif


                            break;
                        }


                        case op_ifgt: TREO_VM_HANDLER(op_ifgt) {
                            ival1 = (--sp)->ivalue;
                            if (ival1 > 0) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ifgt: %d > 0  then jump \n", ival1);
#endif


                            break;
                        }


                        case op_ifle: TREO_VM_HANDLER(op_ifle) {
                            ival1 = (--sp)->ivalue;
                            if (ival1 <= 0) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ifle: %d <= 0  then jump \n", ival1);
#endif


                            break;
                        }


                        case op_if_icmpeq: TREO_VM_HANDLER(op_if_icmpeq) {
                            ival2 = (--sp)->ivalue;
                            ival1 = (--sp)->ivalue;
                            if (ival1 == ival2) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_icmpeq: %lld == %lld \n", (s64) (intptr_t) ival1, (s64) (intptr_t) ival2);
#endif

                            break;
                        }


                        case op_if_icmpne: TREO_VM_HANDLER(op_if_icmpne) {
                            ival2 = (--sp)->ivalue;
                            ival1 = (--sp)->ivalue;
                            if (ival1 != ival2) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_icmpne: %lld != %lld \n", (s64) (intptr_t) ival1, (s64) (intptr_t) ival2);
#endif

                            break;
                        }


                        case op_if_icmplt: TREO_VM_HANDLER(op_if_icmplt) {
                            ival2 = (--sp)->ivalue;
                            ival1 = (--sp)->ivalue;
                            if (ival1 < ival2) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_icmplt: %lld < %lld \n", (s64) (intptr_t) ival1, (s64) (intptr_t) ival2);
#endif

                            break;
                        }


                        case op_if_icmpge: TREO_VM_HANDLER(op_if_icmpge) {
                            ival2 = (--sp)->ivalue;
                            ival1 = (--sp)->ivalue;
                            if (ival1 >= ival2) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_icmpge: %lld >= %lld \n", (s64) (intptr_t) ival1, (s64) (intptr_t) ival2);
#endif

                            break;
                        }


                        case op_if_icmpgt: TREO_VM_HANDLER(op_if_icmpgt) {
                            ival2 = (--sp)->ivalue;
                            ival1 = (--sp)->ivalue;
                            if (ival1 > ival2) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_icmpgt: %lld > %lld \n", (s64) (intptr_t) ival1, (s64) (intptr_t) ival2);
#endif

                            break;
                        }


                        case op_if_icmple: TREO_VM_HANDLER(op_if_icmple) {
                            ival2 = (--sp)->ivalue;
                            ival1 = (--sp)->ivalue;
                            if (ival1 <= ival2) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_icmple: %lld <= %lld \n", (s64) (intptr_t) ival1, (s64) (intptr_t) ival2);
#endif

                            break;
                        }


                        case op_if_acmpeq: TREO_VM_HANDLER(op_if_acmpeq) {
                            rval2 = (--sp)->rvalue;
                            rval1 = (--sp)->rvalue;
                            if (rval1 == rval2) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_acmpeq: %lld == %lld \n", (s64) (intptr_t) rval1, (s64) (intptr_t) rval2);
#endif

                            break;
                        }


                        case op_if_acmpne: TREO_VM_HANDLER(op_if_acmpne) {
                            rval2 = (--sp)->rvalue;
                            rval1 = (--sp)->rvalue;
                            if (rval1 != rval2) {
                                offset = *((s16 *) (runtime->pc + 1));
                                runtime->pc += offset;
                                check_gc_pause(offset);
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_acmpne: %lld != %lld \n", (s64) (intptr_t) rval1, (s64) (intptr_t) rval2);
#endif

                            break;
                        }


                        case op_goto: TREO_VM_HANDLER(op_goto) {

                            offset = *((s16 *) (runtime->pc + 1));
                            runtime->pc += offset;
                            check_gc_pause(offset);

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("goto: %d\n", offset);
#endif
                            break;
                        }


                        case op_jsr: TREO_VM_HANDLER(op_jsr) {
                            offset = *((s16 *) (runtime->pc + 1));
                            (sp++)->rvalue = (runtime->pc + 3);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("jsr: %d\n", offset);
#endif
                            runtime->pc += offset;
                            break;
                        }


                        case op_ret: TREO_VM_HANDLER(op_ret) {
                            __returnaddress addr = (__refer) (intptr_t) localvar[(u8) runtime->pc[1]].rvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ret: %x\n", (s64) (intptr_t) addr);
#endif
                            runtime->pc = (u8 *) addr;
                            break;
                        }


                        case op_tableswitch: TREO_VM_HANDLER(op_tableswitch) {
                            idx = (s32) (4 - ((((u64) (intptr_t) runtime->pc) - (u64) (intptr_t) (ca->code)) % 4));//4 byte对齐

                            s32 default_offset = *((s32 *) (runtime->pc + idx));
                            idx += 4;
                            s32 low = *((s32 *) (runtime->pc + idx));
                            idx += 4;
                            s32 high = *((s32 *) (runtime->pc + idx));
                            idx += 4;

                            ival1 = (--sp)->ivalue;// pop an int from the stack
                            offset = 0;
                            if (ival1 < low || ival1 > high) {  // if its less than <low> or greater than <high>,
                                offset = default_offset;        // branch to default
                            } else {                            // otherwise
                                idx += (ival1 - low) * 4;

                                offset = *((s32 *) (runtime->pc + idx)); // branch to entry in table
                            }

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("tableswitch: val=%d, offset=%d\n", ival1, offset);
#endif
                            runtime->pc += offset;


                            break;
                        }


                        case op_lookupswitch: TREO_VM_HANDLER(op_lookupswitch) {
                            idx = (s32) (4 - ((((u64) (intptr_t) runtime->pc) - (u64) (intptr_t) (ca->code)) % 4));//4 byte对齐

                            s32 default_offset = *((s32 *) (runtime->pc + idx));
                            idx += 4;
                            s32 n = *((s32 *) (runtime->pc + idx));
                            idx += 4;
                            s32 i, key;

                            ival1 = (--sp)->ivalue;// pop an int from the stack
                            offset = default_offset;
                            for (i = 0; i < n; i++) {

                                key = *((s32 *) (runtime->pc + idx));
                                idx += 4;
                                if (key == ival1) {
                                    offset = *((s32 *) (runtime->pc + idx));
                                    break;
                                } else {
                                    idx += 4;
                                }
                            }

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("tableswitch: val=%d, offset=%d\n", ival1, offset);
#endif
                            runtime->pc += offset;

                            break;
                        }


                        case op_lreturn: TREO_VM_HANDLER(op_lreturn)
                        case op_dreturn: TREO_VM_HANDLER(op_dreturn) {
#if _JVM_DEBUG_LOG_LEVEL > 5

                            peek_entry(stack->sp - 1, &entry);
                            invoke_deepth(runtime);
                            jvm_printf("ld_return=%lld/[%llx]\n", entry_2_long(&entry), entry_2_long(&entry));
#endif
                            --sp;
                            lval1 = (--sp)->lvalue;
                            stack->sp = sp;
                            localvar_dispose(runtime);
                            push_long(stack, lval1);
                            goto label_exit_while;
                            break;
                        }


                        case op_ireturn: TREO_VM_HANDLER(op_ireturn)
                        case op_freturn: TREO_VM_HANDLER(op_freturn) {
                            ival1 = (--sp)->ivalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("if_return=%d/%f\n", ival1, *(f32 *) &ival1);
#endif
                            stack->sp = sp;
                            localvar_dispose(runtime);
                            push_int(stack, ival1);
                            goto label_exit_while;
                            break;
                        }
                        case op_areturn: TREO_VM_HANDLER(op_areturn) {
                            rval1 = (--sp)->rvalue;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("a_return=[%llx]\n", (s64) (intptr_t) rval1);
#endif
                            stack->sp = sp;
                            localvar_dispose(runtime);
                            push_ref(stack, rval1);
                            goto label_exit_while;
                            break;
                        }


                        case op_return: TREO_VM_HANDLER(op_return) {
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("return: \n");
#endif
                            stack->sp = sp;
                            localvar_dispose(runtime);
                            goto label_exit_while;
                            break;
                        }


                        case op_getstatic: TREO_VM_HANDLER(op_getstatic) {
                            stack->sp = sp;
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            if (!fi) {
                                cfr = class_get_constant_fieldref(clazz, idx);
                                stack->sp = sp;
                                fi = find_fieldInfo_by_fieldref(clazz, cfr->item.index, runtime);
                                sp = stack->sp;
                                cfr->fieldInfo = fi;
                                if (!fi) {
                                    err_msg = utf8_cstr(cfr->name);
                                    goto label_nosuchfield_throw;
                                }
                            }
                            if (fi->_this_class->status < CLASS_STATUS_CLINITED) {
                                stack->sp = sp;
                                class_clinit(fi->_this_class, runtime);
                                sp = stack->sp;
                            }
                            if (fi->isrefer) {
                                *runtime->pc = op_getstatic_ref;
                            } else {
                                // check variable type to determine s64/s32/f64/f32
                                switch (fi->datatype_bytes) {
                                    case 4: {
                                        *runtime->pc = op_getstatic_int;
                                        break;
                                    }
                                    case 1: {
                                        *runtime->pc = op_getstatic_byte;
                                        break;
                                    }
                                    case 8: {
                                        *runtime->pc = op_getstatic_long;
                                        break;
                                    }
                                    case 2: {
                                        if (fi->datatype_idx == DATATYPE_JCHAR) {
                                            *runtime->pc = op_getstatic_jchar;
                                        } else {
                                            *runtime->pc = op_getstatic_short;
                                        }
                                        break;
                                    }
                                    default: {
                                        break;
                                    }
                                }
                            }
                            break;
                        }


                        case op_putstatic: TREO_VM_HANDLER(op_putstatic) {

                            idx = *((u16 *) (runtime->pc + 1));

                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            if (!fi) {
                                cfr = class_get_constant_fieldref(clazz, idx);
                                stack->sp = sp;
                                fi = find_fieldInfo_by_fieldref(clazz, cfr->item.index, runtime);
                                sp = stack->sp;

                                cfr->fieldInfo = fi;
                                if (!fi) {
                                    err_msg = utf8_cstr(cfr->name);
                                    goto label_nosuchfield_throw;
                                }
                            }
                            if (fi->_this_class->status < CLASS_STATUS_CLINITED) {
                                stack->sp = sp;
                                class_clinit(fi->_this_class, runtime);
                                sp = stack->sp;
                            }
                            if (fi->isrefer) {// garbage collection mark
                                *runtime->pc = op_putstatic_ref;
                            } else {
                                // check variable type to determain long/s32/f64/f32
                                // non-reference type
                                switch (fi->datatype_bytes) {
                                    case 4: {
                                        *runtime->pc = op_putstatic_int;
                                        break;
                                    }
                                    case 1: {
                                        *runtime->pc = op_putstatic_byte;
                                        break;
                                    }
                                    case 8: {
                                        *runtime->pc = op_putstatic_long;
                                        break;
                                    }
                                    case 2: {
                                        *runtime->pc = op_putstatic_short;
                                        break;
                                    }
                                    default: {
                                        break;
                                    }
                                }
                            }
                            break;
                        }


                        case op_getfield: TREO_VM_HANDLER(op_getfield) {
                            s8 byte_changed = 0;
                            spin_lock(&jvm->lock_cloader);
                            {
                                if (*(runtime->pc) == op_getfield) {
                                    idx = *((u16 *) (runtime->pc + 1));
                                } else {
                                    byte_changed = 1;
                                }
                            }
                            spin_unlock(&jvm->lock_cloader);

                            if (!byte_changed) {
                                fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                                if (!fi) {
                                    cfr = class_get_constant_fieldref(clazz, idx);
                                    stack->sp = sp;
                                    fi = find_fieldInfo_by_fieldref(clazz, cfr->item.index, runtime);
                                    sp = stack->sp;
                                    cfr->fieldInfo = fi;
                                    if (!fi) {
                                        err_msg = utf8_cstr(cfr->name);
                                        goto label_nosuchfield_throw;
                                    }
                                }
                                if (fi->_this_class->status < CLASS_STATUS_CLINITED) {
                                    stack->sp = sp;
                                    class_clinit(fi->_this_class, runtime);
                                    sp = stack->sp;
                                }
                                spin_lock(&jvm->lock_cloader);
                                {
                                    if (fi->isrefer) {
                                        *runtime->pc = op_getfield_ref;
                                    } else {
                                        // check variable type to determine s64/s32/f64/f32
                                        switch (fi->datatype_bytes) {
                                            case 4: {
                                                *runtime->pc = op_getfield_int;
                                                break;
                                            }
                                            case 1: {
                                                *runtime->pc = op_getfield_byte;
                                                break;
                                            }
                                            case 8: {
                                                *runtime->pc = op_getfield_long;
                                                break;
                                            }
                                            case 2: {
                                                if (fi->datatype_idx == DATATYPE_JCHAR) {
                                                    *runtime->pc = op_getfield_jchar;
                                                } else {
                                                    *runtime->pc = op_getfield_short;
                                                }
                                                break;
                                            }
                                            default: {
                                                break;
                                            }
                                        }
                                    }
                                    *((u16 *) (runtime->pc + 1)) = fi->offset_instance;
                                }
                                spin_unlock(&jvm->lock_cloader);
                            } else {
                                //jvm_printf("getfield byte code changed by other thread.\n");
                            }
                            break;
                        }


                        case op_putfield: TREO_VM_HANDLER(op_putfield) {
                            //there were a multithread error , one enter the ins but changed by another
                            s8 byte_changed = 0;

                            spin_lock(&jvm->lock_cloader);
                            {
                                if (*(runtime->pc) == op_putfield) {
                                    idx = *((u16 *) (runtime->pc + 1));
                                } else {
                                    byte_changed = 1;
                                }
                            }
                            spin_unlock(&jvm->lock_cloader);

                            if (!byte_changed) {
                                fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                                if (!fi) {
                                    cfr = class_get_constant_fieldref(clazz, idx);

                                    stack->sp = sp;
                                    fi = find_fieldInfo_by_fieldref(clazz, cfr->item.index, runtime);
                                    sp = stack->sp;
                                    cfr->fieldInfo = fi;
                                    if (!fi) {
                                        err_msg = utf8_cstr(cfr->name);
                                        goto label_nosuchfield_throw;
                                    }
                                }
                                if (fi->_this_class->status < CLASS_STATUS_CLINITED) {
                                    stack->sp = sp;
                                    class_clinit(fi->_this_class, runtime);
                                    sp = stack->sp;
                                }
                                spin_lock(&jvm->lock_cloader);
                                {
                                    if (fi->isrefer) {// garbage collection flag
                                        *runtime->pc = op_putfield_ref;
                                    } else {
                                        // non-reference type
                                        switch (fi->datatype_bytes) {
                                            case 4: {
                                                *runtime->pc = op_putfield_int;
                                                break;
                                            }
                                            case 1: {
                                                *runtime->pc = op_putfield_byte;
                                                break;
                                            }
                                            case 8: {
                                                *runtime->pc = op_putfield_long;
                                                break;
                                            }
                                            case 2: {
                                                *runtime->pc = op_putfield_short;
                                                break;
                                            }
                                            default: {
                                                break;
                                            }
                                        }
                                    }
                                    *((u16 *) (runtime->pc + 1)) = fi->offset_instance;
                                }
                                spin_unlock(&jvm->lock_cloader);
                            } else {
                                //jvm_printf("putfield byte code changed by other thread.\n");
                            }
                            break;
                        }


                        case op_invokevirtual: TREO_VM_HANDLER(op_invokevirtual) {

                            cmr = class_get_constant_method_ref(clazz, *((u16 *) (runtime->pc + 1)));

                            ins = (sp - 1 - cmr->para_slots)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                m = jarbox_virtual_lookup(jvm, cmr, ins);
                                int retained = m != NULL;
                                if (!m) {
                                    stack->sp = sp;
                                    m = find_instance_methodInfo_by_name(ins, cmr->name, cmr->descriptor, runtime);
                                    sp = stack->sp;
                                    retained = jarbox_virtual_publish(jvm, cmr, ins, m);
                                }

#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                                // The original JAR's Class_cu.run PC306 invokes
                                // Class_gr.a()V. Both Class_gr and Class_dw
                                // declare this method, so record the *actual*
                                // receiver and resolved owner before concluding
                                // the missing-method error comes from this call.
                                // Emit at most twice, never per frame.
                                if (treo_nso_init_for_runtime(runtime) &&
                                    (s32)(runtime->pc - ca->code) == 306 &&
                                    (treo_mod_diag_roles(method) & TREO_DIAG_RUN_CALLER) &&
                                    jvm_bridge_mod_dispatch_probe_slot()) {
                                    char event[272];
                                    snprintf(event, sizeof(event),
                                             "mod_pc306_dispatch:recv=%s,ref=%s.%s%s,resolved=%d,owner=%s",
                                             ins->mb.clazz ? utf8_cstr(ins->mb.clazz->name) : "?",
                                             cmr->clsName ? utf8_cstr(cmr->clsName) : "?",
                                             cmr->name ? utf8_cstr(cmr->name) : "?",
                                             cmr->descriptor ? utf8_cstr(cmr->descriptor) : "?",
                                             m != NULL,
                                             m && m->_this_class ? utf8_cstr(m->_this_class->name) : "?");
                                    jvm_bridge_note_net_trace(event);
                                }
#endif
                                if (!m) {
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                                    if (treo_nso_init_for_runtime(runtime) &&
                                        jvm_bridge_mod_method_missing_slot()) {
                                        char event[312];
                                        snprintf(event, sizeof(event),
                                                 "mod_virtual_missing:caller=%s.%s,pc=%ld,recv=%s,ref=%s.%s%s,prelinked=%d",
                                                 utf8_cstr(clazz->name), utf8_cstr(method->name),
                                                 (long)(runtime->pc - ca->code),
                                                 ins->mb.clazz ? utf8_cstr(ins->mb.clazz->name) : "?",
                                                 cmr->clsName ? utf8_cstr(cmr->clsName) : "?",
                                                 cmr->name ? utf8_cstr(cmr->name) : "?",
                                                 cmr->descriptor ? utf8_cstr(cmr->descriptor) : "?",
                                                 cmr->methodInfo != NULL);
                                        jvm_bridge_note_net_trace(event);
                                    }
                                    if (nso_init_probe == 2) {
                                        // The bytecode owner method exists in
                                        // the user's JAR, yet dynamic lookup
                                        // failed. Record the ACTUAL receiver
                                        // class and prelinked method to tell
                                        // stack/receiver corruption apart from
                                        // a genuine method resolver defect.
                                        JClass *recv_cl = ins->mb.clazz;
                                        MethodInfo *prelinked = cmr->methodInfo;
                                        char detail[320];
                                        snprintf(detail, sizeof(detail),
                                                 "midlet_virtual_miss:recv=%s,ref=%s.%s%s,slots=%d,prelinked=%d,pre_owner=%s,recv_methods=%d,recv_status=%d",
                                                 recv_cl ? utf8_cstr(recv_cl->name) : "?",
                                                 cmr->clsName ? utf8_cstr(cmr->clsName) : "?",
                                                 cmr->name ? utf8_cstr(cmr->name) : "?",
                                                 cmr->descriptor ? utf8_cstr(cmr->descriptor) : "?",
                                                 cmr->para_slots, prelinked != NULL,
                                                 prelinked && prelinked->_this_class ?
                                                     utf8_cstr(prelinked->_this_class->name) : "?",
                                                 recv_cl ? recv_cl->methodPool.method_used : -1,
                                                 recv_cl ? recv_cl->status : -1);
                                        jvm_bridge_note_nso_init_trace(detail);
                                    }
#endif
                                    err_msg = utf8_cstr(cmr->name);
                                    goto label_nosuchmethod_throw;
                                } else {
                                    s8 match = 0;
                                    if (m->is_getter) {//optimize getter eg:  int getSize(){return size;}
                                        ptr = (c8 *) m->converted_code->bytecode_for_jit;//must use original bytecode
                                        match = 1;
                                        //do getter here
                                        idx = *((u16 *) (ptr + 2));//field desc index
                                        other = m->_this_class;
                                        stack->sp = sp;
                                        ret = _optimize_inline_getter(other, idx, runtime);
                                        sp = stack->sp;
                                        if (ret) {
                                            goto label_exception_handle;
                                        }
                                        //jvm_printf("methodcall getter %s.%s  %d  in    %s.%s\n", utf8_cstr(m->_this_class->name), utf8_cstr(m->name), m->_this_class->status, utf8_cstr(clazz->name), utf8_cstr(method->name));
                                        runtime->pc += 3;
                                    } else if (m->is_setter) {//optimize setter eg: void setSize(int size){this.size=size;}
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                                        const int nso_setter = nso_init_probe == 1 &&
                                            utf8_equals_c(m->_this_class->name, "Class_ek") &&
                                            utf8_equals_c(m->name, "a") &&
                                            utf8_equals_c(m->descriptor, "(LClass_bv;)V");
                                        Instance *nso_setter_canvas = nso_setter ? ins : NULL;
                                        Instance *nso_setter_arg = nso_setter ? (sp - 1)->rvalue : NULL;
                                        if (nso_setter)
                                            treo_nso_inspect_delegate(runtime, "setter_before",
                                                                      nso_setter_canvas, nso_setter_arg);
#endif
                                        ptr = (c8 *) m->converted_code->bytecode_for_jit;//must use original bytecode
                                        match = 1;
                                        //do setter here
                                        idx = *((u16 *) (ptr + 3));//field desc index
                                        other = m->_this_class;
                                        stack->sp = sp;
                                        ret = _optimize_inline_setter(other, idx, runtime);
                                        sp = stack->sp;
                                        if (ret) {
                                            goto label_exception_handle;
                                        }
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                                        if (nso_setter)
                                            treo_nso_inspect_delegate(runtime, "setter_after",
                                                                      nso_setter_canvas, nso_setter_arg);
#endif
                                        //jvm_printf("methodcall setter %s.%s  %d  in    %s.%s\n", utf8_cstr(m->_this_class->name), utf8_cstr(m->name), m->_this_class->status, utf8_cstr(clazz->name), utf8_cstr(method->name));
                                        runtime->pc += 3;
                                    }
                                    if (!match) {
                                        if (retained) {
                                            *runtime->pc = op_invokevirtual_fast;
                                        } else {
                                            // Full/ineligible/OOM: execute once instead of
                                            // endlessly alternating slow and fast opcodes.
                                            stack->sp = sp;
                                            ret = execute_method_impl(m, runtime);
                                    JBH_AFTER_CALL(runtime,method,ret);
                                            sp = stack->sp;
                                            if (ret) goto label_exception_handle;
                                            runtime->pc += 3;
                                        }
                                    }
                                }
                            }

                            break;
                        }


                        case op_invokespecial: TREO_VM_HANDLER(op_invokespecial) {
                            cmr = class_get_constant_method_ref(clazz, *((u16 *) (runtime->pc + 1)));
                            m = cmr->methodInfo;
                            if (!m) {
                                // Preserve the live operand stack while the
                                // resolver may invoke a Java ClassLoader.
                                stack->sp = sp;
                                m = find_methodInfo_by_methodref(clazz, cmr->item.index, runtime);
                                sp = stack->sp;
                                cmr->methodInfo = m;
                            }
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                            treo_nso_trace_cu_invokespecial(runtime, nso_init_probe,
                                                             cmr, m, "special_resolve");
#endif
                            if (!m) {
                                err_msg = utf8_cstr(cmr->name);
                                goto label_nosuchmethod_throw;
                            } else {
                                *runtime->pc = op_invokespecial_fast;
                                _optimize_empty_method_call(m, ca, runtime->pc);//if method is empty ,bytecode would replaced 'nop' and 'pop' para
                            }
                            break;
                        }


                        case op_invokestatic: TREO_VM_HANDLER(op_invokestatic) {
                            cmr = class_get_constant_method_ref(clazz, *((u16 *) (runtime->pc + 1)));
                            m = cmr->methodInfo;
                            if (!m) {
                                // Preserve the live operand stack while the
                                // resolver may invoke a Java ClassLoader.
                                stack->sp = sp;
                                m = find_methodInfo_by_methodref(clazz, cmr->item.index, runtime);
                                sp = stack->sp;
                                cmr->methodInfo = m;
                            }

                            if (!m) {
                                err_msg = utf8_cstr(cmr->name);
                                goto label_nosuchmethod_throw;
                            } else {
                                *runtime->pc = op_invokestatic_fast;
                                _optimize_empty_method_call(m, ca, runtime->pc);
                            }
                            break;
                        }


                        case op_invokeinterface: TREO_VM_HANDLER(op_invokeinterface) {

                            //s32 paraCount = (u8) runtime->pc[3];
                            cmr = class_get_constant_method_ref(clazz, *((u16 *) (runtime->pc + 1)));
                            ins = (sp - 1 - cmr->para_slots)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                m = jarbox_virtual_lookup(jvm, cmr, ins);
                                int retained = m != NULL;
                                if (!m) {
                                    stack->sp = sp;
                                    m = find_instance_methodInfo_by_name(ins, cmr->name, cmr->descriptor, runtime);
                                    sp = stack->sp;
                                    retained = jarbox_virtual_publish(jvm, cmr, ins, m);
                                }
                                if (!m) {
                                    err_msg = utf8_cstr(cmr->name);
                                    goto label_nosuchmethod_throw;
                                } else if (retained) {
                                    *runtime->pc = op_invokeinterface_fast;
                                } else {
                                    stack->sp = sp;
                                    ret = execute_method_impl(m, runtime);
                                    JBH_AFTER_CALL(runtime,method,ret);
                                    sp = stack->sp;
                                    if (ret) goto label_exception_handle;
                                    runtime->pc += 5;
                                }
                            }
                            break;
                        }


                        case op_invokedynamic: TREO_VM_HANDLER(op_invokedynamic) {
                            //get bootMethod struct
                            cid = class_get_invoke_dynamic(clazz, *((u16 *) (runtime->pc + 1)));
                            bootMethod = &clazz->bootstrapMethodAttr->bootstrap_methods[cid->bootstrap_method_attr_index];//Boot

                            if (bootMethod->make == NULL) {
                                stack->sp = sp;
                                ret = invokedynamic_prepare(runtime, bootMethod, cid);
                                sp = stack->sp;
                                if (ret) {
                                    goto label_exception_handle;
                                }
                            }
                            m = bootMethod->make;

                            if (!m) {
                                cmr = NULL; // invokedynamic has no ConstantMethodRef here
                                err_msg = "Lambda generated method";
                                goto label_nosuchmethod_throw;
                            } else {
                                *runtime->pc = op_invokedynamic_fast;
                            }
                            break;
                        }


                        case op_new: TREO_VM_HANDLER(op_new) {
                            idx = *((u16 *) (runtime->pc + 1));

                            stack->sp = sp;
                            other = getClassByConstantClassRef(clazz, idx, runtime);
                            ins = NULL;
                            if (other) {
                                ins = instance_create(runtime, other);
                            }
                            sp = stack->sp;
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                            if (nso_init_probe == 2 && other &&
                                utf8_equals_c(other->name, "Class_cu")) {
                                char msg[140];
                                snprintf(msg, sizeof(msg),
                                         "new_cu:instance=%p,clazz=%p", (void *)ins,
                                         (void *)other);
                                jvm_bridge_note_nso_init_trace(msg);
                            }
#endif
                            (sp++)->rvalue = ins;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("new %s [%llx]\n", utf8_cstr(other->name), (s64) (intptr_t) ins);
#endif
                            runtime->pc += 3;
                            break;
                        }


                        case op_newarray: TREO_VM_HANDLER(op_newarray) {
                            idx = runtime->pc[1];

                            count = (--sp)->ivalue;

                            stack->sp = sp;
                            ins = jarray_create_by_type_index(runtime, count, idx);
                            sp = stack->sp;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("(a)newarray  [%llx] type:%c , count:%d  \n", (s64) (intptr_t) ins, getDataTypeTag(idx), count);
#endif
                            (sp++)->rvalue = ins;
                            runtime->pc += 2;
                            break;
                        }


                        case op_anewarray: TREO_VM_HANDLER(op_anewarray) {
                            idx = *((u16 *) (runtime->pc + 1));

                            count = (--sp)->ivalue;
                            other = pairlist_get(clazz->arr_class_type, (__refer) (intptr_t) idx);

                            stack->sp = sp;
                            if (!other) {//cache to speed
                                other = array_class_get_by_name(runtime, runtime->clazz->jloader, class_get_utf8_string(clazz, idx));
                                spin_lock(&jvm->lock_cloader);
                                {
                                    pairlist_put(clazz->arr_class_type, (__refer) (intptr_t) idx, other);
                                }
                                spin_unlock(&jvm->lock_cloader);
                            }
                            ins = jarray_create_by_class(runtime, count, other);
                            sp = stack->sp;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("(a)newarray  [%llx] type:%d , count:%d  \n", (s64) (intptr_t) ins, other->arr_class_type, count);
#endif
                            (sp++)->rvalue = ins;
                            runtime->pc += 3;
                            break;
                        }


                        case op_arraylength: TREO_VM_HANDLER(op_arraylength) {
                            ins = (--sp)->rvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("arraylength  [%llx].arr_body[%llx] len:%d  \n", (s64) (intptr_t) ins, (s64) (intptr_t) ins->arr_body, ins->arr_length);
#endif
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                (sp++)->ivalue = ins->arr_length;
                                runtime->pc++;
                            }
                            break;
                        }


                        case op_athrow: TREO_VM_HANDLER(op_athrow) {

#if _JVM_DEBUG_LOG_LEVEL > 5
                            ins = (Instance *) pop_ref(stack);
                            push_ref(stack, (__refer) ins);
                            invoke_deepth(runtime);
                            jvm_printf("athrow  [%llx].exception throws  \n", (s64) (intptr_t) ins);
#endif
                            stack->sp = sp;
                            goto label_exception_handle;
                            break;
                        }


                        case op_checkcast: TREO_VM_HANDLER(op_checkcast) {
                            idx = *((u16 *) (runtime->pc + 1));

                            ins = (--sp)->rvalue;

                            stack->sp = sp;
                            if (!checkcast(runtime, ins, idx)) {
                                goto label_checkcast_throw;
                            } else {
                                sp = stack->sp;
                                (sp++)->rvalue = ins;
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("checkcast  %s instancof %s  \n", utf8_cstr(ins->mb.clazz->name), utf8_cstr(class_get_constant_classref(clazz, idx)->name));
#endif

                            break;
                        }


                        case op_instanceof: TREO_VM_HANDLER(op_instanceof) {
                            ins = (--sp)->rvalue;
                            idx = *((u16 *) (runtime->pc + 1));

                            s8 checkok = 0;
                            if (!ins) {
                            } else if (ins->mb.type & (MEM_TYPE_INS | MEM_TYPE_ARR)) {
                                stack->sp = sp;
                                if (instance_of(ins, getClassByConstantClassRef(clazz, idx, runtime))) {
                                    checkok = 1;
                                }
                                sp = stack->sp;
                            }
                            (sp++)->ivalue = checkok;

#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("instanceof  [%llx] instancof %s  \n", (s64) (intptr_t) ins, utf8_cstr(class_get_constant_classref(clazz, idx)->name));
#endif
                            runtime->pc += 3;
                            break;
                        }


                        case op_monitorenter: TREO_VM_HANDLER(op_monitorenter) {
                            ins = (--sp)->rvalue;
                            stack->sp = sp;
                            if (!ins)goto label_null_throw;
                            jthread_lock(&ins->mb, runtime);
                            sp = stack->sp;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("monitorenter  [%llx] %s  \n", (s64) (intptr_t) ins, ins ? utf8_cstr(ins->mb.clazz->name) : "null");
#endif
                            runtime->pc++;
                            break;
                        }


                        case op_monitorexit: TREO_VM_HANDLER(op_monitorexit) {
                            ins = (--sp)->rvalue;
                            stack->sp = sp;
                            if (!ins)goto label_null_throw;
                            int ret = jthread_unlock(&ins->mb, runtime);
                            if (ret < 0) {
                                s32 debug = 1;
                            }
                            sp = stack->sp;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("monitorexit  [%llx] %s  \n", (s64) (intptr_t) ins, ins ? utf8_cstr(ins->mb.clazz->name) : "null");
#endif
                            runtime->pc++;
                            break;
                        }


                        case op_wide: TREO_VM_HANDLER(op_wide) {
#if _JVM_DEBUG_LOG_LEVEL > 5

                            invoke_deepth(runtime);
                            jvm_printf("wide  \n");
#endif
                            runtime->pc++;
                            switch (*runtime->pc) {
                                case op_iload:
                                case op_fload: {
                                    (sp++)->ivalue = localvar[*((u16 *) (runtime->pc + 1))].ivalue;
                                    runtime->pc += 3;
                                    break;
                                }
                                case op_aload: {
                                    (sp++)->rvalue = localvar[*((u16 *) (runtime->pc + 1))].rvalue;
                                    runtime->pc += 3;
                                    break;
                                }
                                case op_lload:
                                case op_dload: {
                                    (sp++)->lvalue = localvar[*((u16 *) (runtime->pc + 1))].lvalue;
                                    sp++;
                                    runtime->pc += 3;
                                    break;
                                }
                                case op_istore:
                                case op_fstore: {
                                    localvar[*((u16 *) (runtime->pc + 1))].ivalue = (--sp)->ivalue;
                                    runtime->pc += 3;
                                    break;
                                }
                                case op_astore: {
                                    localvar[*((u16 *) (runtime->pc + 1))].rvalue = (--sp)->rvalue;
                                    runtime->pc += 3;
                                    break;
                                }
                                case op_lstore:
                                case op_dstore: {
                                    --sp;
                                    localvar[*((u16 *) (runtime->pc + 1))].lvalue = (--sp)->lvalue;
                                    runtime->pc += 3;
                                    break;
                                }
                                case op_ret: {
                                    __refer addr = (__refer) (intptr_t) localvar[*((u16 *) (runtime->pc + 1))].lvalue;

#if _JVM_DEBUG_LOG_LEVEL > 5
                                    invoke_deepth(runtime);
                                    jvm_printf("wide ret: %x\n", (s64) (intptr_t) addr);
#endif
                                    runtime->pc = (u8 *) addr;
                                    break;
                                }
                                case op_iinc    : {

                                    localvar[*((u16 *) (runtime->pc + 1))].ivalue = jarbox_java_iadd(localvar[*((u16 *) (runtime->pc + 1))].ivalue, *((s16 *) (runtime->pc + 3)));
#if _JVM_DEBUG_LOG_LEVEL > 5
                                    invoke_deepth(runtime);
                                    jvm_printf("wide iinc: localvar(%d) = %d , inc %d\n", *((u16 *) (runtime->pc + 1)), runtime->localvar[*((u16 *) (runtime->pc + 1))].ivalue, *((u16 *) (runtime->pc + 3)));
#endif
                                    runtime->pc += 5;
                                    break;
                                }
                                default:
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                                    goto label_unsupported_opcode_throw;
#else
                                    _op_notsupport(runtime->pc, runtime);
#endif
                            }
                            break;
                        }


                        case op_multianewarray: TREO_VM_HANDLER(op_multianewarray) {
                            //data type index

                            ustr = class_get_utf8_string(clazz, *((u16 *) (runtime->pc + 1)));
                            //array dim
                            count = (u8) runtime->pc[3];
#ifdef __JVM_OS_VS__
                            s32 dim[32];
#else
                            s32 dim[count];
#endif
                            for (idx = 0; idx < count; idx++)
                                dim[idx] = (--sp)->ivalue;

                            stack->sp = sp;
                            ins = jarray_multi_create(runtime, dim, count, ustr, 0);
                            sp = stack->sp;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("multianewarray  [%llx] type:%s , count:%d  \n", (s64) (intptr_t) ins, utf8_cstr(ustr), count);
#endif
                            (sp++)->rvalue = ins;
                            runtime->pc += 4;
                            break;
                        }


                        case op_ifnull: TREO_VM_HANDLER(op_ifnull) {
                            ins = (--sp)->rvalue;
                            if (!ins) {

                                runtime->pc += *((s16 *) (runtime->pc + 1));
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ifnonnull: %d/%llx != 0  then jump %d \n", (s32) (intptr_t) ins, (s64) (intptr_t) ins);
#endif


                            break;
                        }


                        case op_ifnonnull: TREO_VM_HANDLER(op_ifnonnull) {
                            ins = (--sp)->rvalue;
                            if (ins) {
                                runtime->pc += *((s16 *) (runtime->pc + 1));
                            } else {
                                runtime->pc += 3;
                            }
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("ifnonnull: %d/%llx != 0  then \n", (s32) (intptr_t) ins, (s64) (intptr_t) ins);
#endif
                            break;
                        }


                        case op_goto_w: TREO_VM_HANDLER(op_goto_w) {
                            offset = *((s32 *) (runtime->pc + 1));
                            runtime->pc += offset;
                            check_gc_pause(offset);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("goto: %d\n", offset);
#endif
                            break;
                        }


                        case op_jsr_w: TREO_VM_HANDLER(op_jsr_w) {

                            offset = *((s32 *) (runtime->pc + 1));
                            (sp++)->rvalue = (runtime->pc + 3);
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("jsr_w: %d\n", offset);
#endif
                            runtime->pc += offset;
                            break;
                        }


                        case op_breakpoint: TREO_VM_HANDLER(op_breakpoint) {
#if _JVM_DEBUG_LOG_LEVEL > 5

                            invoke_deepth(runtime);
                            jvm_printf("breakpoint \n");
#endif
                            break;
                        }


                        case op_getstatic_ref: TREO_VM_HANDLER(op_getstatic_ref) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);

                            (sp++)->rvalue = *((__refer *) ptr);
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: ref  %d = %s.%s \n", "getstatic", (s64) (intptr_t) getFieldRefer(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_long: TREO_VM_HANDLER(op_getstatic_long) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            (sp++)->lvalue = *((s64 *) ptr);
                            sp++;
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: long  %d = %s.%s \n", "getstatic", getFieldLong(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_int: TREO_VM_HANDLER(op_getstatic_int) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            (sp++)->ivalue = *((s32 *) ptr);
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: int  %d = %s.%s \n", "getstatic", (s32) getFieldInt(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_short: TREO_VM_HANDLER(op_getstatic_short) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            (sp++)->ivalue = *((s16 *) ptr);
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: short  %d = %s.%s \n", "getstatic", (s32) getFieldShort(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_jchar: TREO_VM_HANDLER(op_getstatic_jchar) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            (sp++)->ivalue = *((u16 *) ptr);
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: char  %d = %s.%s \n", "getstatic", (s32) (u16) getFieldChar(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_getstatic_byte: TREO_VM_HANDLER(op_getstatic_byte) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            (sp++)->ivalue = *((s8 *) ptr);
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: byte  %d = %s.%s \n", "getstatic", (s32) getFieldByte(ptr), utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }


                        case op_putstatic_ref: TREO_VM_HANDLER(op_putstatic_ref) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            *((__refer *) ptr) = (--sp)->rvalue;
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: ref  %s.%s = %llx \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), (s64) (intptr_t) getFieldRefer(ptr));
#endif
                            break;
                        }


                        case op_putstatic_long: TREO_VM_HANDLER(op_putstatic_long) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            --sp;
                            *((s64 *) ptr) = (--sp)->lvalue;
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: long  %s.%s = %lld \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), getFieldLong(ptr));
#endif
                            break;
                        }

                        case op_putstatic_int: TREO_VM_HANDLER(op_putstatic_int) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            *((s32 *) ptr) = (--sp)->ivalue;
                            JBH_STATIC_WRITE(runtime,method,fi,sp->ivalue);
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: int  %s.%s = %d \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), (s32) getFieldInt(ptr));
#endif
                            break;
                        }

                        case op_putstatic_short: TREO_VM_HANDLER(op_putstatic_short) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            *((s16 *) ptr) = (s16) (--sp)->ivalue;
                            JBH_STATIC_WRITE(runtime,method,fi,sp->ivalue);
#if defined(JARBOX_DESKTOP_LAB)
                            extern void jarbox_lab_world_write(FieldInfo *,int,unsigned);
                            jarbox_lab_world_write(fi,0,(unsigned)sp->ivalue);
#endif
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: short  %s.%s = %d \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), (s32) getFieldShort(ptr));
#endif
                            break;
                        }

                        case op_putstatic_byte: TREO_VM_HANDLER(op_putstatic_byte) {
                            idx = *((u16 *) (runtime->pc + 1));
                            fi = class_get_constant_fieldref(clazz, idx)->fieldInfo;
                            ptr = getStaticFieldPtr(fi);
                            *((s8 *) ptr) = (s8) (--sp)->ivalue;
                            JBH_STATIC_WRITE(runtime,method,fi,sp->ivalue);
#if defined(JARBOX_DESKTOP_LAB)
                            extern void jarbox_lab_world_write(FieldInfo *,int,unsigned);
                            jarbox_lab_world_write(fi,1,(unsigned)sp->ivalue);
#endif
                            runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                            invoke_deepth(runtime);
                            jvm_printf("%s: byte  %s.%s = %d \n", "putstatic", utf8_cstr(clazz->name), utf8_cstr(fi->name), (s32) getFieldByte(ptr));
#endif
                            break;
                        }


                        case op_getfield_ref: TREO_VM_HANDLER(op_getfield_ref) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);

                                (sp++)->rvalue = *((__refer *) ptr);
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: ref %llx = %s. \n", "getfield", getFieldRefer(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_long: TREO_VM_HANDLER(op_getfield_long) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);

                                (sp++)->lvalue = *((s64 *) ptr);
                                sp++;
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: long %lld = %s. \n", "getfield", getFieldLong(ptr), utf8_cstr(ins->mb.clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_int: TREO_VM_HANDLER(op_getfield_int) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);

                                (sp++)->ivalue = *((s32 *) ptr);
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                                extern void jarbox_lab_int_field(Runtime *, Instance *, int, int, int);
                                if (jarbox_lab_effect_enabled) jarbox_lab_int_field(runtime,ins,offset,sp[-1].ivalue,0);
#endif
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: int %d = %s  \n", "getfield", (s32) getFieldInt(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_short: TREO_VM_HANDLER(op_getfield_short) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);

                                (sp++)->ivalue = *((s16 *) ptr);
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: short %d = %s \n", "getfield", (s32) getFieldShort(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_jchar: TREO_VM_HANDLER(op_getfield_jchar) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);

                                (sp++)->ivalue = *((u16 *) ptr);
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: char %d = %s \n", "getfield", (s32) (u16) getFieldChar(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_getfield_byte: TREO_VM_HANDLER(op_getfield_byte) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);

                                (sp++)->ivalue = *((s8 *) ptr);
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: byte %d = %s \n", "getfield", (s32) getFieldByte(ptr), utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_putfield_ref: TREO_VM_HANDLER(op_putfield_ref) {
                            offset = *((u16 *) (runtime->pc + 1));
                            rval1 = (--sp)->rvalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                // check variable type to determain long/s32/f64/f32
                                ptr = &(ins->obj_fields[offset]);
                                *((__refer *) ptr) = rval1;
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: ref %s\n", "putfield", utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_putfield_long: TREO_VM_HANDLER(op_putfield_long) {
                            offset = *((u16 *) (runtime->pc + 1));
                            --sp;
                            lval1 = (--sp)->lvalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);
                                *((s64 *) ptr) = lval1;
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: long %s\n", "putfield", utf8_cstr(clazz->name));
#endif
                            }
                            break;
                        }


                        case op_putfield_int: TREO_VM_HANDLER(op_putfield_int) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ival1 = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);
                                *((s32 *) ptr) = ival1;
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                                extern void jarbox_lab_int_field(Runtime *, Instance *, int, int, int);
                                if (jarbox_lab_effect_enabled) jarbox_lab_int_field(runtime,ins,offset,ival1,1);
                                /* Only the two audited HP dispatch commands can reach this observer.
                                   lab_latency_event is the entry token of this Java invocation. */
                                if (lab_latency_event == ((5<<10)|255) || lab_latency_event == ((5<<10)|307)) {
                                    extern void jarbox_lab_latency_hp_write(Runtime *, Instance *, int, int);
                                    jarbox_lab_latency_hp_write(runtime,ins,offset,ival1);
                                }
#endif
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: int %s.= %d\n", "putfield", utf8_cstr(clazz->name), ival1);
#endif
                            }
                            break;
                        }


                        case op_putfield_short: TREO_VM_HANDLER(op_putfield_short) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ival1 = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);
                                *((s16 *) ptr) = (s16) ival1;
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: short %s. = %d\n", "putfield", utf8_cstr(clazz->name), ival1);
#endif
                            }
                            break;
                        }


                        case op_putfield_byte: TREO_VM_HANDLER(op_putfield_byte) {
                            offset = *((u16 *) (runtime->pc + 1));
                            ival1 = (--sp)->ivalue;
                            ins = (--sp)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                ptr = &(ins->obj_fields[offset]);
                                *((s8 *) ptr) = (s8) ival1;
                                runtime->pc += 3;
#if _JVM_DEBUG_LOG_LEVEL > 5
                                invoke_deepth(runtime);
                                jvm_printf("%s: byte %s. = %d\n", "putfield", utf8_cstr(clazz->name), ival1);
#endif
                            }
                            break;
                        }


                        case op_invokevirtual_fast: TREO_VM_HANDLER(op_invokevirtual_fast) {

                            cmr = class_get_constant_method_ref(clazz, *((u16 *) (runtime->pc + 1)));
                            ins = (sp - 1 - cmr->para_slots)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                m = jarbox_virtual_lookup(jvm, cmr, ins);
#if _JVM_DEBUG_PROFILE
                                spent = nanoTime() - start_at;
#endif
                                if (!m) {
#if JARBOX_VM_INLINE_DISPATCH
                                    // Resolve a new receiver without rewriting shared code.
                                    // A full cache is not an error and must not re-dispatch.
                                    stack->sp = sp;
                                    m = find_instance_methodInfo_by_name(ins, cmr->name, cmr->descriptor, runtime);
                                    sp = stack->sp;
                                    if (!m) {
                                        err_msg = utf8_cstr(cmr->name);
                                        goto label_nosuchmethod_throw;
                                    }
                                    jarbox_virtual_publish(jvm, cmr, ins, m);
#else
                                    *runtime->pc = op_invokevirtual;
                                    break;
#endif
                                }
#if defined(JARBOX_LIVE_RENDER_ISLAND) && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 1 && !defined(__JVM_DEBUG__)
                                // All original argument effects are complete and m is
                                // the actual resolved target. Do not bypass a cold call.
                                if(render_eligible&&jri_live_variant(cmr)>=0){
                                    stack->sp=sp;
                                    check_suspend_and_pause(runtime);
                                    sp=stack->sp;
                                    if(!thrd_info->is_stop&&!thrd_info->suspend_count){
                                        unsigned argc=jri_live_call_skip(runtime,cmr,m,&render_frame,sp,localvar+ca->max_locals);
                                        if(argc){
                                            sp-=argc;runtime->pc+=3;
                                            __atomic_fetch_add(&jvm->render_wrapper_skips,1,__ATOMIC_RELAXED);
                                            break;
                                        }
                                    }
                                }
#endif
#if defined(JARBOX_HOST_RENDER_ISLAND_TEST)
                                if(jvm->host_render_island_enabled&&
                                   utf8_equals_c(method->_this_class->name,"RenderIslandMain")&&
                                   utf8_equals_c(method->name,"complex")){
                                    stack->sp=sp;
                                    check_suspend_and_pause(runtime);
                                    sp=stack->sp;
                                    if(!thrd_info->is_stop&&!thrd_info->suspend_count){
                                        unsigned argc=jri_fixture_call_skip(runtime,cmr,m,sp,localvar+ca->max_locals);
                                        if(argc){
                                            sp-=argc;runtime->pc+=3;
                                            __atomic_fetch_add(&jvm->host_render_wrapper_skips,1,__ATOMIC_RELAXED);
                                            break;
                                        }
                                    }
                                }
#endif
                                stack->sp = sp;
                                ret = execute_method_impl(m, runtime);
                                    JBH_AFTER_CALL(runtime,method,ret);
                                sp = stack->sp;
                                if (ret) goto label_exception_handle;
                                runtime->pc += 3;
                            }

                            break;
                        }


                        case op_invokespecial_fast: TREO_VM_HANDLER(op_invokespecial_fast) {
                            cmr = class_get_constant_method_ref(clazz, *((u16 *) (runtime->pc + 1)));
                            m = cmr->methodInfo;
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                            treo_nso_trace_cu_invokespecial(runtime, nso_init_probe,
                                                             cmr, m, "special_execute");
#endif
#if _JVM_DEBUG_PROFILE
                            spent = nanoTime() - start_at;
#endif
                            stack->sp = sp;
                            ret = execute_method_impl(m, runtime);
                                    JBH_AFTER_CALL(runtime,method,ret);
                            sp = stack->sp;
                            if (ret) {
                                goto label_exception_handle;
                            }
                            runtime->pc += 3;
                            break;
                        }


                        case op_invokestatic_fast: TREO_VM_HANDLER(op_invokestatic_fast) {
                            cmr = class_get_constant_method_ref(clazz, *((u16 *) (runtime->pc + 1)));
                            m = cmr->methodInfo;
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                            // The mod's Class_cu constructor calls System.gc()
                            // AFTER assigning Class_ek.b. Distinguish GC from
                            // later initialization without altering GC policy.
                            const int nso_constructor_gc = nso_init_probe == 1 &&
                                m && utf8_equals_c(m->_this_class->name, "java/lang/System") &&
                                utf8_equals_c(m->name, "gc") &&
                                utf8_equals_c(m->descriptor, "()V");
                            if (nso_constructor_gc)
                                treo_nso_inspect_delegate(runtime, "before_gc", NULL, NULL);
#endif
#if _JVM_DEBUG_PROFILE
                            spent = nanoTime() - start_at;
#endif
                            stack->sp = sp;
                            ret = execute_method_impl(m, runtime);
                                    JBH_AFTER_CALL(runtime,method,ret);
                            sp = stack->sp;
                            if (ret) {
                                goto label_exception_handle;
                            }
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                            if (nso_constructor_gc)
                                treo_nso_inspect_delegate(runtime, "after_gc", NULL, NULL);
#endif
                            runtime->pc += 3;
                            break;
                        }


                        case op_invokeinterface_fast: TREO_VM_HANDLER(op_invokeinterface_fast) {
                            //此cmr所描述的方法，对于不同的实例，有不同的method
                            cmr = class_get_constant_method_ref(clazz, *((u16 *) (runtime->pc + 1)));

                            ins = (sp - 1 - cmr->para_slots)->rvalue;
                            if (!ins) {
                                goto label_null_throw;
                            } else {
                                m = jarbox_virtual_lookup(jvm, cmr, ins);
#if _JVM_DEBUG_PROFILE
                                spent = nanoTime() - start_at;
#endif
                                if (!m) {
#if JARBOX_VM_INLINE_DISPATCH
                                    // Resolve a new receiver without rewriting shared code.
                                    // A full cache is not an error and must not re-dispatch.
                                    stack->sp = sp;
                                    m = find_instance_methodInfo_by_name(ins, cmr->name, cmr->descriptor, runtime);
                                    sp = stack->sp;
                                    if (!m) {
                                        err_msg = utf8_cstr(cmr->name);
                                        goto label_nosuchmethod_throw;
                                    }
                                    jarbox_virtual_publish(jvm, cmr, ins, m);
#else
                                    *runtime->pc = op_invokeinterface;
                                    break;
#endif
                                }
                                stack->sp = sp;
                                ret = execute_method_impl(m, runtime);
                                    JBH_AFTER_CALL(runtime,method,ret);
                                sp = stack->sp;
                                if (ret) goto label_exception_handle;
                                runtime->pc += 5;
                            }
                            break;
                        }


                        case op_invokedynamic_fast: TREO_VM_HANDLER(op_invokedynamic_fast) {
                            //get bootMethod struct
                            cid = class_get_invoke_dynamic(clazz, *((u16 *) (runtime->pc + 1)));
                            bootMethod = &clazz->bootstrapMethodAttr->bootstrap_methods[cid->bootstrap_method_attr_index];//Boot
                            m = bootMethod->make;

#if _JVM_DEBUG_PROFILE
                            spent = nanoTime() - start_at;
#endif
                            // run make to generate instance of Lambda Class
                            stack->sp = sp;
                            ret = execute_method_impl(m, runtime);
                                    JBH_AFTER_CALL(runtime,method,ret);
                            sp = stack->sp;
                            if (ret) {
                                goto label_exception_handle;
                            }

                            runtime->pc += 5;
                            break;
                        }

                        default: TREO_VM_HANDLER(default)
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                            goto label_unsupported_opcode_throw;
#else
                            _op_notsupport(runtime->pc, runtime);
#endif
                    }

                    /* ================================== runtime->pc end =============================*/

#if _JVM_DEBUG_PROFILE
                    //time
                    if (!spent) spent = nanoTime() - start_at;
                    profile_put(cur_inst, spent, 1);
#endif
                    continue;
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                    label_unsupported_opcode_throw:
                    {
                        // The upstream default opcode path calls exit(2),
                        // killing the entire host app. Report a Java
                        // VerifyError through the normal JVM unwinder.
                        stack->sp = sp;
                        const uintptr_t base = ca && ca->code ?
                            (uintptr_t)ca->code : 0;
                        const uintptr_t at = (uintptr_t)runtime->pc;
                        const long pc_offset = base && at >= base &&
                            at - base < ca->code_length ? (long)(at - base) : -1L;
                        char diagnostic[208];
                        snprintf(diagnostic, sizeof(diagnostic),
                                 "vm_unsupported_opcode:class=%s,method=%s,pc=%ld,opcode=%u",
                                 clazz ? utf8_cstr(clazz->name) : "?",
                                 method ? utf8_cstr(method->name) : "?",
                                 pc_offset,
                                 runtime->pc ? (unsigned)(u8)*runtime->pc : 0u);
                        jvm_bridge_note_net_trace(diagnostic);
                        push_ref(stack, (__refer)exception_create_str(
                            JVM_ERROR_VERIFY, runtime, diagnostic));
                        goto label_exception_handle;
                    }
#endif
                    label_outofbounds_throw:
                    {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_ARRAYINDEXOUTOFBOUNDS, runtime));
                        goto label_exception_handle;
                    }

                    label_null_throw:
                    {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_NULLPOINTER, runtime));
                        goto label_exception_handle;
                    }

                    label_nosuchmethod_throw:
                    {
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                        if (jvm_bridge_mod_method_missing_slot()) {
                            const uintptr_t start = ca && ca->code ? (uintptr_t)ca->code : 0;
                            const uintptr_t at = (uintptr_t)runtime->pc;
                            const long offset = start && at >= start &&
                                at - start < ca->code_length ? (long)(at - start) : -1L;
                            char event[304];
                            snprintf(event, sizeof(event),
                                     "%s:caller=%s.%s,pc=%ld,op=%u,ref=%s.%s%s",
                                     treo_nso_init_for_runtime(runtime) ? "mod_method_throw" : "vm_missing_method",
                                     clazz ? utf8_cstr(clazz->name) : "?",
                                     method ? utf8_cstr(method->name) : "?",
                                     offset, offset >= 0 ? (unsigned)(u8)*runtime->pc : 0u,
                                     cmr && cmr->clsName ? utf8_cstr(cmr->clsName) : "?",
                                     cmr && cmr->name ? utf8_cstr(cmr->name) : "?",
                                     cmr && cmr->descriptor ? utf8_cstr(cmr->descriptor) : "?");
                            jvm_bridge_note_net_trace(event);
                        }
                        if (nso_init_probe == 2) {
                            // The original "NoSuchMethodException: a" omitted
                            // the owner and descriptor. Capture the unresolved
                            // bytecode method reference, not a guess about
                            // java.lang.reflect.Class.getDeclaredMethod().
                            // This runs only during this JAR's MIDlet startup.
                            const uintptr_t start = ca && ca->code ? (uintptr_t)ca->code : 0;
                            const uintptr_t pos = (uintptr_t)runtime->pc;
                            const long offset = start && pos >= start &&
                                pos - start < ca->code_length ? (long)(pos - start) : -1L;
                            char detail[256];
                            snprintf(detail, sizeof(detail),
                                     "midlet_missing_method:pc=%ld,op=%u,ref=%s.%s%s",
                                     offset, offset >= 0 ? (unsigned)(u8)*runtime->pc : 0u,
                                     cmr && cmr->clsName ? utf8_cstr(cmr->clsName) : "?",
                                     cmr && cmr->name ? utf8_cstr(cmr->name) : "?",
                                     cmr && cmr->descriptor ? utf8_cstr(cmr->descriptor) : "?");
                            jvm_bridge_note_nso_init_trace(detail);
                        }
#endif
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create_str(JVM_EXCEPTION_NOSUCHMETHOD, runtime, err_msg));
                        goto label_exception_handle;
                    }

                    label_nosuchfield_throw:
                    {
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
                        if (cfr && jvm_bridge_mod_method_missing_slot()) {
                            char event[256];
                            snprintf(event, sizeof(event),
                                     "vm_missing_field:caller=%.48s.%.32s,pc=%ld,ref=%.64s.%.40s%.48s",
                                     utf8_cstr(clazz->name), utf8_cstr(method->name),
                                     (long)(runtime->pc - ca->code),
                                     utf8_cstr(cfr->clsName), utf8_cstr(cfr->name),
                                     utf8_cstr(cfr->descriptor));
                            jvm_bridge_note_net_trace(event);
                        }
#endif
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create_str(JVM_EXCEPTION_NOSUCHFIELD, runtime, err_msg));
                        goto label_exception_handle;
                    }

                    label_arrithmetic_throw:
                    {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_ARRITHMETIC, runtime));
                        goto label_exception_handle;
                    }

                    label_checkcast_throw:
                    {
                        stack->sp = sp;
                        push_ref(stack, (__refer) exception_create(JVM_EXCEPTION_CLASSCAST, runtime));
                        goto label_exception_handle;
                    }

                    label_exception_handle:
                    if (ret == RUNTIME_STATUS_ERROR) {
                        goto label_exit_while;
                    }
                    // there is exception handle, but not error handle

                    ret = RUNTIME_STATUS_EXCEPTION;
                    if (exception_handle(runtime->stack, runtime)) {
                        ret = RUNTIME_STATUS_NORMAL;

                        runtime_clear_stacktrack(runtime);
                    } else {
                        arraylist_push_back(runtime->thrd_info->stacktrack, method);
                        arraylist_push_back(runtime->thrd_info->lineNo, (__refer) (intptr_t) getLineNumByIndex(ca, (s32) (runtime->pc - ca->code)));
                        break;
                    }
                    sp = stack->sp;
#if _JVM_DEBUG_PROFILE
                    //time
                    if (!spent) spent = nanoTime() - start_at;
                    profile_put(cur_inst, spent, 1);
#endif
                    continue;

                    label_exit_while:
#if _JVM_DEBUG_PROFILE
                    //time
                    if (!spent) spent = nanoTime() - start_at;
                    profile_put(cur_inst, spent, 1);
#endif
                    break;

                } while (1);//end while
#if defined(JARBOX_DESKTOP_LAB) && defined(JARBOX_BLOCK_IR_EXPERIMENT) && JARBOX_BLOCK_IR_EXPERIMENT && !_JVM_DEBUG_PROFILE && _JVM_DEBUG_LOG_LEVEL <= 1 && !defined(__JVM_DEBUG__)
                if(desktop_ir_pending_spans){
                    __atomic_fetch_add(&jvm->desktop_block_ir_spans,desktop_ir_pending_spans,__ATOMIC_RELAXED);
                    __atomic_fetch_add(&jvm->desktop_block_ir_ops,desktop_ir_pending_ops,__ATOMIC_RELAXED);
                }
                if(outside_spans)jarbox_lab_logic_ir_note(outside_spans,outside_ops);
                if(native4_spans){extern void jarbox_lab_native4_note(uint64_t);jarbox_lab_native4_note(native4_spans);}
#endif
            }

#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
            treo_graphics_return: ;
#endif
            //sync end
            if (method->is_sync)_synchronized_unlock_method(method, runtime);

        } else {
            jvm_printf("method code attribute is null.");
        }
    } else {// native method
        localvar_init(runtime, method->para_slots, method->para_slots);
        // cache native method calls
        if (!method->native_func) { // find and cache the native method
            java_native_method *native = find_native_method(jvm, utf8_cstr(clazz->name), utf8_cstr(method->name), utf8_cstr(method->descriptor));
            if (!native) {
                _nosuchmethod_check_exception(utf8_cstr(method->name), stack, runtime);
                ret = RUNTIME_STATUS_EXCEPTION;
            } else {
                method->native_func = native->func_pointer;
            }
        }

        if (runtime->thrd_info->is_stop) {//if stop=1 then exit thread
            ret = RUNTIME_STATUS_ERROR;
        } else if (method->native_func) {
            if (method->is_sync)_synchronized_lock_method(method, runtime);
#if defined(TREO_NATIVE_PAINT_DIAG) && TREO_NATIVE_PAINT_DIAG && __JVM_OS_IOS__
            const int native_paint_token=treo_native_paint_enter(runtime,method);
#endif
            ret = method->native_func(runtime, clazz);
#if defined(TREO_NATIVE_PAINT_DIAG) && TREO_NATIVE_PAINT_DIAG && __JVM_OS_IOS__
            treo_native_paint_exit(native_paint_token);
#endif
            if (method->is_sync)_synchronized_unlock_method(method, runtime);
            if (ret) {
                ins = pop_ref(stack);
                localvar_dispose(runtime);
                push_ref(stack, ins);
            } else {
                switch (method->return_slots) {
                    case 0: {// V
                        localvar_dispose(runtime);
                        break;
                    }
                    case 1: { // F I R
                        peek_entry(stack->sp - method->return_slots, &entry);
                        localvar_dispose(runtime);
                        push_entry(stack, &entry);
                        break;
                    }
                    case 2: {//J D return type , 2slots
                        lval1 = pop_long(stack);
                        localvar_dispose(runtime);
                        push_long(stack, lval1);
                        break;
                    }
                    default: {
                        break;
                    }
                }
            }
        }
    }


#if _JVM_DEBUG_LOG_LEVEL > 3
    if (ret != RUNTIME_STATUS_EXCEPTION) {
        if (stack->sp != runtime->localvar + method->return_slots) {
            invoke_deepth(runtime);
            jvm_printf("Thread.stop = %d | Stack size  %s.%s%s in:%d out:%d  \n", runtime->thrd_info->is_stop, utf8_cstr(clazz->name), utf8_cstr(method->name), utf8_cstr(method->descriptor), (runtime->localvar - runtime->stack->store), stack_size(stack));
            if (!runtime->thrd_info->is_stop)exit(1);//if is_stop , the stack will confuse
        }
    }
#endif
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__
    if (nso_init_probe == 1 || nso_init_probe == 2) {
        // A Java constructor may exit via an exception, not just RETURN.
        // The previous NSOInit 'ctor_exit' label could not distinguish
        // these paths and falsely suggested full initialization succeeded.
        // Retain status and actual bytecode PC to locate the FIRST failure.
        const CodeAttribute *method_code = method->converted_code;
        const uintptr_t base = method_code ? (uintptr_t)method_code->code : 0;
        const uintptr_t pc = (uintptr_t)runtime->pc;
        const long bytecode_pc = base && pc >= base &&
            pc - base <= method_code->code_length ? (long)(pc - base) : -1L;
        char init_status[128];
        snprintf(init_status, sizeof(init_status),
                 "%s:status=%d,pc=%ld,code_len=%d",
                 nso_init_probe == 2 ? "midlet_ctor_result" : "cu_ctor_result",
                 ret, bytecode_pc, method_code ? (int)method_code->code_length : -1);
        jvm_bridge_note_nso_init_trace(init_status);
        if (nso_init_probe == 2 && ret == RUNTIME_STATUS_EXCEPTION &&
            bytecode_pc >= 0 && bytecode_pc < method_code->code_length) {
            // If the exception was created by a nested native/Java helper
            // rather than by the direct resolver above, still report the
            // exact caller opcode at the unwind site.
            char failed_opcode[96];
            snprintf(failed_opcode, sizeof(failed_opcode),
                     "midlet_failed_opcode:pc=%ld,op=%u",
                     bytecode_pc, (unsigned)(u8)*runtime->pc);
            jvm_bridge_note_nso_init_trace(failed_opcode);
        }
    }
    if (nso_init_probe == 1)
        treo_nso_inspect_delegate(runtime, "cu_ctor_exit", NULL, nso_init_receiver);
    else if (nso_init_probe == 2)
        treo_nso_inspect_delegate(runtime, "midlet_ctor_exit", NULL, nso_init_receiver);
    else if (nso_init_probe == 4)
        treo_nso_inspect_delegate(runtime, "setter_bytecode_exit",
                                  nso_init_receiver, nso_init_argument);
#endif
#if __JVM_OS_IOS__
    if(jbh_diag_role && !runtime->thrd_info->is_stop && jvm->session) {
        JarBoxGameHealth *h=&jvm->session->treo_state.game_health;
        const int normal=ret==RUNTIME_STATUS_NORMAL;
        const int result=normal && method->return_slots==1 && stack_size(stack)>0 ? stack->sp[-1].ivalue : -1;
        JarBoxHealthEvent *e=NULL;int data=result;
        switch(jbh_diag_role) {
            case JBH_ROUTE:e=normal?(result==1?&h->route_ok:&h->route_fail):&h->route_exception;data=jbh_diag_arg;break;
            case JBH_MAP_WAIT:e=&h->map_wait_end;data=normal?jbh_diag_arg:-1;break;
            case JBH_STONE_SUBMIT:e=&h->stone_submit_end;break;
            case JBH_STONE_REPLY:e=normal?(result==1?&h->stone_reply_ok:&h->stone_reply_fail):&h->stone_reply_exception;break;
            case JBH_COMBAT_SERVICE:e=normal?&h->combat_service_return:&h->combat_service_exception;break;
        }
        if(e)jbh_mark(e,jbh_now_ms(),data);
    }
    if (ret==RUNTIME_STATUS_NORMAL && method->game_health_role && !runtime->thrd_info->is_stop && jvm->session) {
        unsigned role=jbh_owned_role(&jvm->session->treo_state.game_health,method->game_health_role);
        if(role==JBH_WORLD || role==JBH_CHARACTER || role==JBH_QUEUE) jbh_completed(runtime,role);
    }
#endif
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    if(lab_latency_event)jarbox_lab_latency_leave(lab_latency_event,ret,runtime);
#endif
    runtime_destroy_inl(runtime);
    pruntime->son = NULL;  //must clear , required for getLastSon()

#if _JVM_DEBUG_LOG_LEVEL > 3
    invoke_deepth(pruntime);
    jvm_printf("} // %s.%s%s\n", utf8_cstr(method->_this_class->name),
               utf8_cstr(method->name), utf8_cstr(method->descriptor));
#endif

#if TREO_VM_PAINT_SAMPLE
    treo_vm_paint_method_exit(method, treo_paint_token);
#endif
    return ret;
}

