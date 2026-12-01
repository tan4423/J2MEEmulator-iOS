//
// Created by gust on 2017/9/25.
//

#include "stdlib.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
#include <time.h>
#endif
#include "../utils/bytebuf.h"
#include "../utils/miniz_wrapper.h"
#include "jvm.h"
#include "jvm_util.h"
#include "garbage.h"
#include "jit.h"
#include "jarbox_int_leaf.h"
#include "jarbox_decoded_int.h"
#include "jarbox_ref_leaf.h"
#if defined(JARBOX_BLOCK_IR_EXPERIMENT) && JARBOX_BLOCK_IR_EXPERIMENT
#include "jarbox_block_ir_shared.h"
static JbiPool jarbox_block_pool=JBI_POOL_INIT;
void *jarbox_block_ir_acquire(CodeAttribute *ca,int *hit) {
    if(ca->exception_table_length>JBI_MAX_HANDLERS)return NULL;
    JbiHandler handlers[JBI_MAX_HANDLERS];
    for(unsigned i=0;i<ca->exception_table_length;++i){
        ExceptionTable *h=ca->exception_table+i;
        handlers[i]=(JbiHandler){h->start_pc,h->end_pc,h->handler_pc};
    }
    JbiSharedEntry *lease=NULL;
    JbiPlan *plan=jbi_pool_acquire(&jarbox_block_pool,ca->bytecode_for_jit,ca->code_length,
        ca->max_locals,ca->max_stack,handlers,ca->exception_table_length,0,&lease,hit);
    ca->block_ir_lease=lease;
    return plan;
}
void jarbox_block_ir_release(CodeAttribute *ca,void *plan) {
    jbi_pool_release(&jarbox_block_pool,(JbiPlan *)plan,(JbiSharedEntry *)ca->block_ir_lease);
    ca->block_ir_lease=NULL;
}
#endif
#if defined(__APPLE__) || defined(__linux__)
#include "jarbox_prepared_code_cache.h"
// Each parse accumulates locally; concurrent JVMs never share counters.
// The previous scope is restored even if the parser reports an error.
typedef struct {
    uint64_t candidates, hits, hit_bytes;
} JarBoxPreparedProfile;
static _Thread_local JarBoxPreparedProfile *jarbox_prepared_profile;
#endif

void jarbox_prepared_code_cache_trim(void) {
#if defined(__APPLE__) || defined(__linux__)
    jarbox_prepared_trim();
#endif
}

void _annotations_destroy(RuntimeVisibleAnnotationsAttr *annotations);

/* Preserve legacy byte semantics: modified UTF-8 encodes NUL as C0 80,
 * while the old loop drops literal zero bytes. Batch only complete,
 * zero-free input. Malformed/truncated input and failed growth use the
 * original loop. Each class still owns a separate mutable Utf8String. */
static void jarbox_parse_cp_utf8(ByteBuf *buf, Utf8String *dst, s32 size) {
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    static _Thread_local int legacy = -1;
    if (legacy < 0) {
        const char *mode = getenv("JARBOX_LAB_CP_UTF8_LEGACY");
        legacy = mode && !strcmp(mode, "1");
    }
    if (!legacy)
#endif
    if (dst && dst->length == 0 && size > 0 &&
        bytebuf_hasmore(buf, (u32)size) &&
        !memchr(buf->buf + buf->rp, 0, (size_t)size)) {
        utf8_append_data(dst, buf->buf + buf->rp, size);
        if (dst->length == size) {
            buf->rp += (u32)size;
            return;
        }
    }
    for (s32 i = 0; i < size; ++i) {
        u8 ch = (u8)bytebuf_read(buf);
        utf8_append_part_c(dst, &ch, 0, 1);
    }
}

/* parse UTF-8 String */
void *_parseCPString(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantUTF8 *ptr = jvm_calloc(sizeof(ConstantUTF8));

    ptr->item.tag = CONSTANT_UTF8;
    ptr->item.index = index;

    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (c8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (c8) bytebuf_read(buf);//short_tmp[1];
    ptr->string_size = s2c.s;

    ptr->utfstr = utf8_create();
    jarbox_parse_cp_utf8(buf, ptr->utfstr, ptr->string_size);
    arraylist_push_back(_this->constantPool.utf8CP, ptr);
    return ptr;
}

/* parse Integer */
void *_parseCPInteger(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantInteger *ptr = jvm_calloc(sizeof(ConstantInteger));

    ptr->item.tag = CONSTANT_INTEGER;
    ptr->item.index = index;

    //fread(tmp, 4, 1, fp);
    Int2Float i2c;
    i2c.c3 = (u8) bytebuf_read(buf);//tmp[0];
    i2c.c2 = (u8) bytebuf_read(buf);//tmp[1];
    i2c.c1 = (u8) bytebuf_read(buf);//tmp[2];
    i2c.c0 = (u8) bytebuf_read(buf);//tmp[3];
    ptr->value = i2c.i;

    return ptr;
}

/* parse Float */
void *_parseCPFloat(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantFloat *ptr = jvm_calloc(sizeof(ConstantFloat));

    ptr->item.tag = CONSTANT_FLOAT;
    ptr->item.index = index;

    //fread(tmp, 4, 1, fp);
    Int2Float i2c;
    i2c.c3 = (u8) bytebuf_read(buf);//tmp[0];
    i2c.c2 = (u8) bytebuf_read(buf);//tmp[1];
    i2c.c1 = (u8) bytebuf_read(buf);//tmp[2];
    i2c.c0 = (u8) bytebuf_read(buf);//tmp[3];

    ptr->value = i2c.f;

    return ptr;
}

/* parse LONG */
void *_parseCPLong(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantLong *ptr = jvm_calloc(sizeof(ConstantLong));

    ptr->item.tag = CONSTANT_LONG;
    ptr->item.index = index;

    //fread(tmp, 8, 1, fp);
    Long2Double l2d;
    l2d.c7 = (u8) bytebuf_read(buf);//tmp[0];
    l2d.c6 = (u8) bytebuf_read(buf);//tmp[1];
    l2d.c5 = (u8) bytebuf_read(buf);//tmp[2];
    l2d.c4 = (u8) bytebuf_read(buf);//tmp[3];
    l2d.c3 = (u8) bytebuf_read(buf);//tmp[4];
    l2d.c2 = (u8) bytebuf_read(buf);//tmp[5];
    l2d.c1 = (u8) bytebuf_read(buf);//tmp[6];
    l2d.c0 = (u8) bytebuf_read(buf);//tmp[7];
    ptr->value = l2d.l;

    return ptr;
}

/* parse Double */
void *_parseCPDouble(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantDouble *ptr = jvm_calloc(sizeof(ConstantDouble));

    ptr->item.tag = CONSTANT_DOUBLE;
    ptr->item.index = index;

    //fread(tmp, 8, 1, fp);
    Long2Double l2d;
    l2d.c7 = (u8) bytebuf_read(buf);//tmp[0];
    l2d.c6 = (u8) bytebuf_read(buf);//tmp[1];
    l2d.c5 = (u8) bytebuf_read(buf);//tmp[2];
    l2d.c4 = (u8) bytebuf_read(buf);//tmp[3];
    l2d.c3 = (u8) bytebuf_read(buf);//tmp[4];
    l2d.c2 = (u8) bytebuf_read(buf);//tmp[5];
    l2d.c1 = (u8) bytebuf_read(buf);//tmp[6];
    l2d.c0 = (u8) bytebuf_read(buf);//tmp[7];
    ptr->value = l2d.d;

    return ptr;
}

/* parse Constant Pool Class */
void *_parseCPClass(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantClassRef *ptr = jvm_calloc(sizeof(ConstantClassRef));

    ptr->item.tag = CONSTANT_CLASS;
    ptr->item.index = index;

    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->stringIndex = s2c.s;

    arraylist_push_back(_this->constantPool.classRef, ptr);
    return ptr;
}

/* parse Constant Pool String Ref */
void *_parseCPStringRef(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantStringRef *ptr = jvm_calloc(sizeof(ConstantStringRef));

    ptr->item.tag = CONSTANT_STRING_REF;
    ptr->item.index = index;

    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->stringIndex = s2c.s;

    arraylist_push_back(_this->constantPool.stringRef, ptr);
    return ptr;
}

/* parse Constant Pool Field */
void *_parseCPField(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantFieldRef *ptr = jvm_calloc(sizeof(ConstantFieldRef));

    ptr->item.tag = CONSTANT_FIELD_REF;
    ptr->item.index = index;

    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->classIndex = s2c.s;

    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->nameAndTypeIndex = s2c.s;

    arraylist_push_back(_this->constantPool.fieldRef, ptr);
    return ptr;
}

/* parse Constant Pool Method */
void *_parseCPMethod(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantMethodRef *ptr = jvm_calloc(sizeof(ConstantMethodRef));
    ptr->para_slots = -1;

    ptr->item.tag = CONSTANT_METHOD_REF;
    ptr->item.index = index;

    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->classIndex = s2c.s;

    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->nameAndTypeIndex = s2c.s;

    arraylist_push_back(_this->constantPool.methodRef, ptr);
    return ptr;
}

void *_parseCPInterfaceMethod(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantInterfaceMethodRef *ptr = jvm_calloc(sizeof(ConstantInterfaceMethodRef));

    ptr->item.tag = CONSTANT_INTERFACE_METHOD_REF;
    ptr->item.index = index;

    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->classIndex = s2c.s;

    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->nameAndTypeIndex = s2c.s;

    arraylist_push_back(_this->constantPool.interfaceMethodRef, ptr);
    return ptr;
}

void *_parseCPNameAndType(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantNameAndType *ptr = jvm_calloc(sizeof(ConstantNameAndType));

    ptr->item.tag = CONSTANT_NAME_AND_TYPE;
    ptr->item.index = index;

    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->nameIndex = s2c.s;

    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->typeIndex = s2c.s;

    return ptr;
}


void *_parseCPMethodType(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantMethodType *ptr = jvm_calloc(sizeof(ConstantNameAndType));

    ptr->item.tag = CONSTANT_METHOD_TYPE;
    ptr->item.index = index;

    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->descriptor_index = s2c.s;


    return ptr;
}


void *_parseCPMethodHandle(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantMethodHandle *ptr = jvm_calloc(sizeof(ConstantNameAndType));

    ptr->item.tag = CONSTANT_METHOD_HANDLE;
    ptr->item.index = index;

    ptr->reference_kind = (u8) bytebuf_read(buf);

    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->reference_index = s2c.s;

    return ptr;
}


void *_parseCPInvokeDynamic(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantInvokeDynamic *ptr = jvm_calloc(sizeof(ConstantNameAndType));

    ptr->item.tag = CONSTANT_INVOKE_DYNAMIC;
    ptr->item.index = index;

    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->bootstrap_method_attr_index = s2c.s;

    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->nameAndTypeIndex = s2c.s;

    return ptr;
}

s32 _class_constant_pool_destroy(JClass *clazz) {
    s32 i;
    for (i = 0; i < clazz->constant_item_count; i++) {
        ConstantItem *cptr = clazz->constant_item_ptr[i];
        if (cptr) {
            switch (cptr->tag) {
                case CONSTANT_UTF8: {
                    ConstantUTF8 *ptr = (ConstantUTF8 *) cptr;
                    if (ptr->utfstr) {
                        utf8_destroy(ptr->utfstr);
                        ptr->utfstr = NULL;
                    }
                    break;
                }
                case CONSTANT_METHOD_REF:
                case CONSTANT_INTERFACE_METHOD_REF: {
                    ConstantMethodRef *ptr = (ConstantMethodRef *) cptr;
                    if (ptr->virtual_methods) {
                        pairlist_destroy(ptr->virtual_methods);
                        ptr->virtual_methods = NULL;
                    }
                    break;
                }
            }
        }
        jvm_free(cptr);
    }

    return 0;
}

s32 _parseAttr(FieldInfo *ptr, ByteBuf *buf) {
    s32 i;
    AttributeInfo *tmp = 0;

#if 0
    jvm_printf("fieldRef attributes_count = %d\n", arr_body->attributes_count);
#endif
    for (i = 0; i < ptr->attributes_count; i++) {
        tmp = &(ptr->attributes[i]);
        //fread(short_tmp, 2, 1, fp);
        Short2Char s2c;
        s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
        s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
        tmp->attribute_name_index = s2c.s;

        //fread(integer_tmp, 4, 1, fp);
        Int2Float i2c;
        i2c.c3 = (u8) bytebuf_read(buf);//integer_tmp[0];
        i2c.c2 = (u8) bytebuf_read(buf);//integer_tmp[1];
        i2c.c1 = (u8) bytebuf_read(buf);//integer_tmp[2];
        i2c.c0 = (u8) bytebuf_read(buf);//integer_tmp[3];
        tmp->attribute_length = i2c.i;

        if (tmp->attribute_length > 0) {
            tmp->info = (u8 *) jvm_calloc(sizeof(u8) * tmp->attribute_length);
            //fread(tmp->info, tmp->attribute_length, 1, fp);
            bytebuf_read_batch(buf, (c8 *) tmp->info, tmp->attribute_length);
        } else {
            tmp->info = NULL;
        }
    }
    return 0;
}

/* parse Field Pool */
s32 _parseFP(JClass *_this, ByteBuf *buf) {

    FieldInfo *ptr = &(_this->fieldPool.field[_this->fieldPool.field_used]);

    /* access flag */
    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->access_flags = s2c.s;

    /* name index */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->name_index = s2c.s;


    /* descriptor index */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->descriptor_index = s2c.s;

    /* attributes count */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->attributes_count = s2c.s;

    if (ptr->attributes_count > 0) {
        ptr->attributes = (AttributeInfo *) jvm_calloc(sizeof(AttributeInfo) * ptr->attributes_count);
    } else {
        ptr->attributes = NULL;
    }
    /* parse attributes */
    _parseAttr(ptr, buf);
    _this->fieldPool.field_used++;
    return 0;
}


s32 _parse_field_pool(JClass *_this, ByteBuf *buf, s32 count) {
    s32 size = sizeof(FieldInfo) * count;
    _this->fieldPool.field = jvm_calloc(size);

    s32 i;
    for (i = 0; i < count; i++)
        _parseFP(_this, buf);
    return 0;
}


s32 _class_field_info_destroy(JClass *clazz) {
    s32 i, j;
    for (i = 0; i < clazz->fieldPool.field_used; i++) {
        FieldInfo *fi = &clazz->fieldPool.field[i];
        for (j = 0; j < fi->attributes_count; j++) {
            AttributeInfo *attr = &fi->attributes[j];
            jvm_free(attr->info);
            attr->info = NULL;
        }
        if (fi->attributes)jvm_free(fi->attributes);
        fi->attributes = NULL;
        // Clean up field annotations
        _annotations_destroy(fi->annotationsAttr);
        fi->annotationsAttr = NULL;
    }
    if (clazz->fieldPool.field)jvm_free(clazz->fieldPool.field);
    clazz->fieldPool.field = NULL;
    return 0;
}


/* parse Interface Pool Class */
s32 _parseIPClass(JClass *_this, ByteBuf *buf, s32 index) {

    ConstantClassRef *ptr = &_this->interfacePool.clasz[_this->interfacePool.clasz_used];

    ptr->item.tag = CONSTANT_CLASS;
    ptr->item.index = index;

    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->stringIndex = s2c.s;

    _this->interfacePool.clasz_used++;
    return 0;
}


s32 _parse_interface_pool(JClass *_this, ByteBuf *buf, s32 count) {

    s32 size = sizeof(ConstantClassRef) * count;
    _this->interfacePool.clasz = jvm_calloc(size);
    s32 i;
    for (i = 0; i < count; i++)
        _parseIPClass(_this, buf, i);
    return 0;
}

s32 _class_interface_pool_destroy(JClass *clazz) {
    if (clazz->interfacePool.clasz)jvm_free(clazz->interfacePool.clasz);
    clazz->interfacePool.clasz = NULL;
    return 0;
}


//=================================     load         ======================================


s32 _parseMethodAttr(MethodInfo *ptr, ByteBuf *buf) {
    s32 i;
    AttributeInfo *tmp = 0;

    for (i = 0; i < ptr->attributes_count; i++) {
        tmp = &ptr->attributes[i];
        //fread(short_tmp, 2, 1, fp);
        Short2Char s2c;
        s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
        s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
        tmp->attribute_name_index = s2c.s;
        //fread(integer_tmp, 4, 1, fp);
        Int2Float i2c;
        i2c.c3 = (u8) bytebuf_read(buf);//integer_tmp[0];
        i2c.c2 = (u8) bytebuf_read(buf);//integer_tmp[1];
        i2c.c1 = (u8) bytebuf_read(buf);//integer_tmp[2];
        i2c.c0 = (u8) bytebuf_read(buf);//integer_tmp[3];
        tmp->attribute_length = i2c.i;

        tmp->info = (u8 *) jvm_calloc(sizeof(u8) * tmp->attribute_length);
        //fread(tmp->info, tmp->attribute_length, 1, fp);
        bytebuf_read_batch(buf, (c8 *) tmp->info, tmp->attribute_length);
    }
    return 0;
}


/* parse Method Pool */
s32 _parseMP(JClass *_this, ByteBuf *buf) {

    MethodInfo *ptr = &(_this->methodPool.method[_this->methodPool.method_used]);

    // Initialize exceptions_index_in_attributes to -1 (no exceptions table)
    ptr->exceptions_index_in_attributes = -1;

    /* access flag */
    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->access_flags = s2c.s;
    ptr->is_native = (s2c.s & ACC_NATIVE) != 0;
    ptr->is_sync = (s2c.s & ACC_SYNCHRONIZED) != 0;
    ptr->is_static = (s2c.s & ACC_STATIC) != 0;

    /* name index */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->name_index = s2c.s;

    /* descriptor index */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->descriptor_index = s2c.s;

    /* attributes count */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
    s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
    ptr->attributes_count = s2c.s;

    if (ptr->attributes_count) {
        ptr->attributes = (AttributeInfo *) jvm_calloc(sizeof(AttributeInfo) * ptr->attributes_count);
    }
    /* parse methodRef attributes */
    _parseMethodAttr(ptr, buf);

    _this->methodPool.method_used++;
    return 0;
}

s32 _parse_method_pool(JClass *_this, ByteBuf *buf, s32 count) {

    s32 size = sizeof(MethodInfo) * count;
    _this->methodPool.method = jvm_calloc(size);
    s32 i;
    for (i = 0; i < count; i++)
        _parseMP(_this, buf);
    return 0;
}


s32 _class_method_info_destroy(JClass *clazz) {
    s32 i, j;
    for (i = 0; i < clazz->methodPool.method_used; i++) {
        MethodInfo *mi = &clazz->methodPool.method[i];
        for (j = 0; j < mi->attributes_count; j++) {
            AttributeInfo *attr = &mi->attributes[j];
            if (attr->info)jvm_free(attr->info);//Some things are not transferred
            attr->info = NULL;

        }
        if (mi->converted_code) {
            CodeAttribute *ca = (CodeAttribute *) mi->converted_code;
            jvm_free(ca->code);//info has been converted to converted_attribute
            ca->code = NULL;
            jvm_free(ca->bytecode_for_jit);//
            ca->bytecode_for_jit = NULL;
#if defined(JARBOX_HOST_RENDER_ISLAND_TEST) || (defined(JARBOX_RENDER_ISLAND_EXPERIMENT) && JARBOX_RENDER_ISLAND_EXPERIMENT && __JVM_OS_IOS__)
            free(ca->render_island_plan);
#endif
#if defined(JARBOX_BLOCK_IR_EXPERIMENT) && JARBOX_BLOCK_IR_EXPERIMENT
            jarbox_block_ir_release(ca,ca->block_ir_plan);
            ca->block_ir_plan = NULL;
#endif
#if (defined(JARBOX_HOST_RESIDUAL_TEST) && !__JVM_OS_IOS__) || (defined(TREO_RESIDUAL_EXPERIMENT) && TREO_RESIDUAL_EXPERIMENT && __JVM_OS_IOS__) || (defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB)
            free(ca->host_residual_plan);
            ca->host_residual_plan = NULL;
#endif
            jvm_free(ca->exception_table);//info has been converted to converted_attribute
            ca->exception_table = NULL;
            jvm_free(ca->line_number_table);
            ca->line_number_table = NULL;
            if (ca->local_var_table)jvm_free(ca->local_var_table);
            ca->local_var_table = NULL;
            jit_destroy(&ca->jit);
            //
            jvm_free(mi->converted_code);
            mi->converted_code = NULL;
        }
        if (mi->attributes)jvm_free(mi->attributes);
        mi->attributes = NULL;
        if (mi->jump_2_pos)pairlist_destroy(mi->jump_2_pos);
        mi->jump_2_pos = NULL;
        if (mi->pos_2_label)pairlist_destroy(mi->pos_2_label);
        mi->pos_2_label = NULL;
        utf8_destroy(mi->paraType);
        utf8_destroy(mi->returnType);
        if (mi->breakpoint)jvm_free(mi->breakpoint);
        mi->breakpoint = NULL;
        // Clean up method annotations
        _annotations_destroy(mi->annotationsAttr);
        mi->annotationsAttr = NULL;
    }
    if (clazz->methodPool.method)jvm_free(clazz->methodPool.method);
    clazz->methodPool.method = NULL;
    return 0;
}

s32 _parse_attribute_pool(JClass *_this, ByteBuf *buf, s32 count) {

    s32 size = sizeof(AttributeInfo) * count;
    _this->attributePool.attribute = jvm_calloc(size);
    _this->attributePool.attribute_used = count;
    s32 i;

    for (i = 0; i < count; i++) {
        AttributeInfo *ptr = &(_this->attributePool.attribute[i]);

        /* access flag */
        //fread(short_tmp, 2, 1, fp);
        Short2Char s2c;
        s2c.c1 = (u8) bytebuf_read(buf);//short_tmp[0];
        s2c.c0 = (u8) bytebuf_read(buf);//short_tmp[1];
        ptr->attribute_name_index = s2c.s;

        //fread(integer_tmp, 4, 1, fp);
        Int2Float i2c;
        i2c.c3 = (u8) bytebuf_read(buf);//integer_tmp[0];
        i2c.c2 = (u8) bytebuf_read(buf);//integer_tmp[1];
        i2c.c1 = (u8) bytebuf_read(buf);//integer_tmp[2];
        i2c.c0 = (u8) bytebuf_read(buf);//integer_tmp[3];
        ptr->attribute_length = i2c.i;

        //
        ptr->info = jvm_calloc(ptr->attribute_length);
        //fread(ptr->info, ptr->attribute_length, 1, fp);
        bytebuf_read_batch(buf, (c8 *) ptr->info, ptr->attribute_length);
    }
    return 0;
}

s32 _class_attribute_info_destroy(JClass *clazz) {
    s32 i;
    for (i = 0; i < clazz->attributePool.attribute_used; i++) {
        AttributeInfo *ptr = &(clazz->attributePool.attribute[i]);
        if (ptr->info) {
            jvm_free(ptr->info);
            ptr->info = NULL;
        }
    }
    if (clazz->attributePool.attribute)jvm_free(clazz->attributePool.attribute);
    return 0;
}

/* A bounded, read-only first pass counts the six indexed CP lists. This lets
 * the real parser reserve exact capacities instead of repeatedly doubling
 * and copying pointer arrays. Any unknown/truncated classfile simply keeps
 * the original grow-on-demand path. The source ByteBuf cursor is untouched. */
static int jarbox_cp_reserve_lists(JClass *clazz, ByteBuf *buf, s32 count) {
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    const char *legacy = getenv("JARBOX_LAB_CP_RESERVE_LEGACY");
    if (legacy && !strcmp(legacy, "1")) return 0;
#endif
    if (!clazz || !buf || !buf->buf || count < 1 || buf->rp > buf->wp) return 0;
    u32 pos = buf->rp;
    const u32 end = buf->wp;
    s32 utf8 = 0, classes = 0, strings = 0, fields = 0, methods = 0, interfaces = 0;
    for (s32 i = 1; i < count; ++i) {
        if (pos >= end) return 0;
        const u8 tag = (u8)buf->buf[pos++];
        u32 skip = 0;
        switch (tag) {
            case CONSTANT_UTF8: {
                if (end - pos < 2) return 0;
                const u32 length = ((u32)(u8)buf->buf[pos] << 8) | (u8)buf->buf[pos + 1];
                pos += 2;
                if (length > end - pos) return 0;
                pos += length;
                ++utf8;
                continue;
            }
            case CONSTANT_INTEGER:
            case CONSTANT_FLOAT: skip = 4; break;
            case CONSTANT_LONG:
            case CONSTANT_DOUBLE: skip = 8; ++i; break;
            case CONSTANT_CLASS: skip = 2; ++classes; break;
            case CONSTANT_STRING_REF: skip = 2; ++strings; break;
            case CONSTANT_FIELD_REF: skip = 4; ++fields; break;
            case CONSTANT_METHOD_REF: skip = 4; ++methods; break;
            case CONSTANT_INTERFACE_METHOD_REF: skip = 4; ++interfaces; break;
            case CONSTANT_NAME_AND_TYPE: skip = 4; break;
            case CONSTANT_METHOD_TYPE: skip = 2; break;
            case CONSTANT_METHOD_HANDLE: skip = 3; break;
            case CONSTANT_INVOKE_DYNAMIC: skip = 4; break;
            default: return 0;
        }
        if (skip > end - pos) return 0;
        pos += skip;
    }
    /* A failed reserve is deliberately non-fatal: the established parser
     * and ArrayList growth path remain authoritative. */
    if (utf8) arraylist_reserve(clazz->constantPool.utf8CP, utf8);
    if (classes) arraylist_reserve(clazz->constantPool.classRef, classes);
    if (strings) arraylist_reserve(clazz->constantPool.stringRef, strings);
    if (fields) arraylist_reserve(clazz->constantPool.fieldRef, fields);
    if (methods) arraylist_reserve(clazz->constantPool.methodRef, methods);
    if (interfaces) arraylist_reserve(clazz->constantPool.interfaceMethodRef, interfaces);
    return 1;
}

s32 _parse_constant_pool(JClass *_this, ByteBuf *buf, s32 count) {
    u8 tag = 0;
    s32 i = 0;
    u64 offset_start = 0;
    u64 offset_end = 0;
    jarbox_cp_reserve_lists(_this, buf, count);
    _this->constant_item_ptr = jvm_calloc(count * sizeof(void *));
    _this->constant_item_count = count;
    for (i = 1; i < count; i++) {
        //fread(&tag, 1, 1, fp);
        tag = (u8) bytebuf_read(buf);
        offset_start = buf->rp;
        //jvm_printf("!!!read tag = %02x!!!\n", tag);
        __refer ptr = NULL;
        s32 idx = i;
        switch (tag) {
            case CONSTANT_UTF8:
                ptr = _parseCPString(_this, buf, i);
                break;
            case CONSTANT_INTEGER:
                ptr = _parseCPInteger(_this, buf, i);
                break;
            case CONSTANT_FLOAT:
                ptr = _parseCPFloat(_this, buf, i);
                break;
            case CONSTANT_LONG:
                ptr = _parseCPLong(_this, buf, i);
                i++;
                break;
            case CONSTANT_DOUBLE:
                ptr = _parseCPDouble(_this, buf, i);
                i++;
                break;
            case CONSTANT_STRING_REF:
                ptr = _parseCPStringRef(_this, buf, i);
                break;
            case CONSTANT_CLASS:
                ptr = _parseCPClass(_this, buf, i);
                break;
            case CONSTANT_FIELD_REF:
                ptr = _parseCPField(_this, buf, i);
                break;
            case CONSTANT_METHOD_REF:
                ptr = _parseCPMethod(_this, buf, i);
                break;
            case CONSTANT_INTERFACE_METHOD_REF:
                ptr = _parseCPMethod(_this, buf, i);//parseCPInterface(_this, fp, i);
                break;
            case CONSTANT_NAME_AND_TYPE:
                ptr = _parseCPNameAndType(_this, buf, i);
                break;
            case CONSTANT_METHOD_TYPE:
                ptr = _parseCPMethodType(_this, buf, i);
                break;
            case CONSTANT_METHOD_HANDLE:
                ptr = _parseCPMethodHandle(_this, buf, i);
                break;
            case CONSTANT_INVOKE_DYNAMIC:
                ptr = _parseCPInvokeDynamic(_this, buf, i);
                break;
            default:
                jvm_printf("\n!!!unknow constant item tag = %02x!!!\n\n", tag);
                //fseek(fp, -1, SEEK_CUR);
                break;
        };
        offset_end = buf->rp;
        _this->constant_item_ptr[idx] = ptr;
    }

    return 0;
}

/**
 *  change bytes order in  method bytecode to cpu bytes order
 * @param method
 */
void _changeBytesOrder(MethodInfo *method) {

    method->pos_2_label = pairlist_create(4);
    method->jump_2_pos = pairlist_create(4);
    CodeAttribute *ca = method->converted_code;
    spin_init(&ca->compile_lock, 0);
    int preparation_complete = 1;
#if defined(__APPLE__) || defined(__linux__)
    const unsigned prepared_epoch = atomic_load(&jarbox_prepared_epoch);
    const uint64_t prepared_hash = ca->bytecode_for_jit ?
        jarbox_prepared_hash(ca->code, ca->code_length) : 0;
    if (prepared_hash && jarbox_prepared_profile) ++jarbox_prepared_profile->candidates;
    if (jarbox_prepared_lookup(method, prepared_hash, prepared_epoch)) {
        if (jarbox_prepared_profile) {
            ++jarbox_prepared_profile->hits;
            jarbox_prepared_profile->hit_bytes += (uint64_t)ca->code_length;
        }
        goto prepared_finish;
    }
    // Reuse the already allocated second buffer as the raw cache key on a
    // miss. The final copy below restores its original converted contents.
    if (prepared_hash) memcpy(ca->bytecode_for_jit, ca->code, (size_t)ca->code_length);
#endif

    u8 *ip = ca->code;
    u8 *end = ca->code_length + ip;
    //jvm_printf("adapte method %s.%s()\n", method->_this_class->name->data, method->name->data);
    while (ip < end) {
        u8 cur_inst = *ip;
        s32 code_idx = (s32) (ip - ca->code);
        if (cur_inst < op_breakpoint) {
//            if (utf8_equals_c(method->name, "test_typecast"))
//                jvm_printf("%8d, %s\n", pc, inst_name[cur_inst]);
        } else {
//            int debug = 1;
        }
        switch (cur_inst) {
            case op_nop:
            case op_aconst_null:
            case op_iconst_m1:
            case op_iconst_0:
            case op_iconst_1:
            case op_iconst_2:
            case op_iconst_3:
            case op_iconst_4:
            case op_iconst_5:
            case op_lconst_0:
            case op_lconst_1:
            case op_fconst_0:
            case op_fconst_1:
            case op_fconst_2:
            case op_dconst_0:
            case op_dconst_1: {
                ip++;
                break;
            }
            case op_bipush: {
                ip += 2;
                break;
            }
            case op_sipush: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];
                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;
                break;
            }


            case op_ldc: {

                ip += 2;
                break;
            }

            case op_ldc_w: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];
                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;
                break;
            }

            case op_ldc2_w: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;

                break;
            }


            case op_iload:
            case op_fload:
            case op_aload: {
                ip += 2;
                break;
            }
            case op_lload:
            case op_dload: {
                ip += 2;
                break;
            }

            case op_iload_0:
            case op_iload_1:
            case op_iload_2:
            case op_iload_3:
            case op_lload_0:
            case op_lload_1:
            case op_lload_2:
            case op_lload_3:
            case op_fload_0:
            case op_fload_1:
            case op_fload_2:
            case op_fload_3:
            case op_dload_0:
            case op_dload_1:
            case op_dload_2:
            case op_dload_3:
            case op_aload_0:
            case op_aload_1:
            case op_aload_2:
            case op_aload_3:
            case op_iaload:
            case op_faload:
            case op_laload:
            case op_daload:
            case op_aaload:
            case op_baload:
            case op_caload:
            case op_saload: {
                ip++;
                break;
            }
            case op_istore:
            case op_fstore:
            case op_astore:
            case op_lstore:
            case op_dstore: {
                ip += 2;
                break;
            }

            case op_istore_0:
            case op_istore_1:
            case op_istore_2:
            case op_istore_3:
            case op_lstore_0:
            case op_lstore_1:
            case op_lstore_2:
            case op_lstore_3:
            case op_fstore_0:
            case op_fstore_1:
            case op_fstore_2:
            case op_fstore_3:
            case op_dstore_0:
            case op_dstore_1:
            case op_dstore_2:
            case op_dstore_3:
            case op_astore_0:
            case op_astore_1:
            case op_astore_2:
            case op_astore_3:
            case op_fastore:
            case op_iastore:
            case op_dastore:
            case op_lastore:
            case op_aastore:
            case op_bastore:
            case op_castore:
            case op_sastore:
            case op_pop:
            case op_pop2:
            case op_dup:
            case op_dup_x1:
            case op_dup_x2:
            case op_dup2:
            case op_dup2_x1:
            case op_dup2_x2:
            case op_swap:
            case op_iadd:
            case op_ladd:
            case op_fadd:
            case op_dadd:
            case op_isub:
            case op_lsub:
            case op_fsub:
            case op_dsub:
            case op_imul:
            case op_lmul:
            case op_fmul:
            case op_dmul:
            case op_idiv:
            case op_ldiv:
            case op_fdiv:
            case op_ddiv:
            case op_irem:
            case op_lrem:
            case op_frem:
            case op_drem:
            case op_ineg:
            case op_lneg:
            case op_fneg:
            case op_dneg:
            case op_ishl:
            case op_lshl:
            case op_ishr:
            case op_lshr:
            case op_iushr:
            case op_lushr:
            case op_iand:
            case op_land:
            case op_ior:
            case op_lor:
            case op_ixor:
            case op_lxor: {
                ip++;
                break;
            }

            case op_iinc: {
                ip += 3;
                break;
            }

            case op_i2l:
            case op_i2f:
            case op_i2d:
            case op_l2i:
            case op_l2f:
            case op_l2d:
            case op_f2i:
            case op_f2l:
            case op_f2d:
            case op_d2i:
            case op_d2l:
            case op_d2f:
            case op_i2b:
            case op_i2c:
            case op_i2s:
            case op_lcmp:
            case op_fcmpl:
            case op_fcmpg:
            case op_dcmpl:
            case op_dcmpg: {
                ip++;
                break;
            }


            case op_ifeq:
            case op_ifne:
            case op_iflt:
            case op_ifge:
            case op_ifgt:
            case op_ifle:
            case op_if_icmpeq:
            case op_if_icmpne:
            case op_if_icmplt:
            case op_if_icmpge:
            case op_if_icmpgt:
            case op_if_icmple:
            case op_if_acmpeq:
            case op_if_acmpne:
            case op_goto:
            case op_jsr: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];
                u8 *addr = ip + 1;
                *((s16 *) addr) = s2c.s;
                s32 jumpto = code_idx + s2c.s;
                if (pairlist_putl(method->pos_2_label, jumpto, -1) < 0) preparation_complete = 0;// save label pos in list
                if (pairlist_putl(method->pos_2_label, code_idx + 3, -1) < 0) preparation_complete = 0;// save label pos in list
                ip += 3;
                break;
            }

            case op_ret: {
                ip += 2;
                break;
            }


            case op_tableswitch: {
                s32 pos = 0;
                pos = 4 - ((((u64) (intptr_t) ip) - (u64) (intptr_t) (ca->code)) % 4);//4 byte对齐

                u8 *addr = ip + pos;
                Int2Float i2c;
                i2c.c3 = ip[pos++];
                i2c.c2 = ip[pos++];
                i2c.c1 = ip[pos++];
                i2c.c0 = ip[pos++];
                s32 default_offset = i2c.i;
                if (pairlist_putl(method->pos_2_label, code_idx + i2c.i, -1) < 0) preparation_complete = 0;
                *((s32 *) addr) = i2c.i;
                addr += 4;
                i2c.c3 = ip[pos++];
                i2c.c2 = ip[pos++];
                i2c.c1 = ip[pos++];
                i2c.c0 = ip[pos++];
                s32 low = i2c.i;
                *((s32 *) addr) = i2c.i;
                addr += 4;
                i2c.c3 = ip[pos++];
                i2c.c2 = ip[pos++];
                i2c.c1 = ip[pos++];
                i2c.c0 = ip[pos++];
                s32 high = i2c.i;
                *((s32 *) addr) = i2c.i;
                addr += 4;
                //
                s32 i = low;
                for (; i <= high; i++) {

                    i2c.c3 = ip[pos++];
                    i2c.c2 = ip[pos++];
                    i2c.c1 = ip[pos++];
                    i2c.c0 = ip[pos++];
                    *((s32 *) addr) = i2c.i;
                    if (pairlist_putl(method->pos_2_label, code_idx + i2c.i, -1) < 0) preparation_complete = 0;// save label pos in list
                    addr += 4;
                }
                ip += pos;
                break;
            }

            case op_lookupswitch: {
                s32 pos = 0;
                pos = 4 - ((((u64) (intptr_t) ip) - (u64) (intptr_t) (ca->code)) % 4);//4 byte alignment

                u8 *addr = ip + pos;

                Int2Float i2c;
                i2c.c3 = ip[pos++];
                i2c.c2 = ip[pos++];
                i2c.c1 = ip[pos++];
                i2c.c0 = ip[pos++];
                s32 default_offset = i2c.i;
                if (pairlist_putl(method->pos_2_label, code_idx + i2c.i, -1) < 0) preparation_complete = 0;
                *((s32 *) addr) = i2c.i;
                i2c.c3 = ip[pos++];
                i2c.c2 = ip[pos++];
                i2c.c1 = ip[pos++];
                i2c.c0 = ip[pos++];
                s32 n = i2c.i;
                addr += 4;
                *((s32 *) addr) = i2c.i;
                s32 i, key;

                s32 offset = default_offset;
                for (i = 0; i < n; i++) {
                    i2c.c3 = ip[pos++];
                    i2c.c2 = ip[pos++];
                    i2c.c1 = ip[pos++];
                    i2c.c0 = ip[pos++];
                    key = i2c.i;
                    addr += 4;
                    *((s32 *) addr) = i2c.i;
                    i2c.c3 = ip[pos++];
                    i2c.c2 = ip[pos++];
                    i2c.c1 = ip[pos++];
                    i2c.c0 = ip[pos++];
                    offset = i2c.i;
                    if (pairlist_putl(method->pos_2_label, code_idx + i2c.i, -1) < 0) preparation_complete = 0;// save label pos in list
                    addr += 4;
                    *((s32 *) addr) = i2c.i;
                }
                ip += pos;
                break;
            }

            case op_lreturn:
            case op_dreturn:
            case op_ireturn:
            case op_freturn:
            case op_areturn:
            case op_return: {
                ip++;
                break;
            }

            case op_getstatic:
            case op_putstatic:
            case op_getfield:
            case op_putfield: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;
                break;
            }

            case op_invokevirtual: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;

                ip += 3;

                break;
            }


            case op_invokespecial: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;

                break;
            }


            case op_invokestatic: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];
                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;
                break;
            }


            case op_invokeinterface: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;

                ip += 5;
                break;
            }

            case op_invokedynamic: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 5;
                break;
            }


            case op_new: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;

                break;
            }


            case op_newarray: {
                ip += 2;
                break;
            }

            case op_anewarray: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];
                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;

                break;
            }

            case op_arraylength: {
                ip++;
                break;
            }


            case op_athrow: {
                ip++;
                break;
            }

            case op_checkcast: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 3;

                break;
            }


            case op_instanceof: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;

                ip += 3;

                break;
            }

            case op_monitorenter:
            case op_monitorexit: {
                ip++;

                break;
            }

            case op_wide: {
                ip++;

                cur_inst = *ip;
                switch (cur_inst) {
                    case op_iload:
                    case op_fload:
                    case op_aload:
                    case op_lload:
                    case op_dload:
                    case op_istore:
                    case op_fstore:
                    case op_astore:
                    case op_lstore:
                    case op_dstore:
                    case op_ret: {
                        Short2Char s2c;
                        s2c.c1 = ip[1];
                        s2c.c0 = ip[2];
                        u8 *addr = ip + 1;
                        *((u16 *) addr) = s2c.us;
                        ip += 3;
                        break;
                    }
                    case op_iinc    : {
                        Short2Char s2c1, s2c2;

                        s2c1.c1 = ip[1];
                        s2c1.c0 = ip[2];
                        s2c2.c1 = ip[3];
                        s2c2.c0 = ip[4];

                        u8 *addr = ip + 1;
                        *((u16 *) addr) = s2c1.us;
                        addr += 2;
                        *((u16 *) addr) = s2c2.us;
                        ip += 5;
                        break;
                    }
                    default:
                        preparation_complete = 0;
                        jvm_printf("instruct wide %x not found\n", cur_inst);
                }
                break;
            }

            case op_multianewarray: {
                //data type index
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];

                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;
                ip += 4;
                break;
            }


            case op_ifnull:
            case op_ifnonnull: {
                Short2Char s2c;
                s2c.c1 = ip[1];
                s2c.c0 = ip[2];
                u8 *addr = ip + 1;
                *((u16 *) addr) = s2c.us;

                s32 jumpto = code_idx + s2c.s;
                if (pairlist_putl(method->pos_2_label, jumpto, -1) < 0) preparation_complete = 0;// save label pos in list

                ip += 3;
                break;
            }

            case op_breakpoint: {
                ip += 1;
                break;
            }


            case op_goto_w: {
                Int2Float i2f;
                i2f.c3 = ip[1];
                i2f.c2 = ip[2];
                i2f.c1 = ip[3];
                i2f.c0 = ip[4];

                u8 *addr = ip + 1;
                *((s32 *) addr) = i2f.i;

                s32 jumpto = code_idx + i2f.i;
                if (pairlist_putl(method->pos_2_label, jumpto, -1) < 0) preparation_complete = 0;// save label pos in list

                ip += 5;


                break;
            }

            case op_jsr_w: {
                Int2Float i2f;
                i2f.c3 = ip[1];
                i2f.c2 = ip[2];
                i2f.c1 = ip[3];
                i2f.c0 = ip[4];

                u8 *addr = ip + 1;
                *((s32 *) addr) = i2f.i;

                s32 jumpto = code_idx + i2f.i;
                if (pairlist_putl(method->pos_2_label, jumpto, -1) < 0) preparation_complete = 0;// save label pos in list
                if (pairlist_putl(method->pos_2_label, code_idx + 5, -1) < 0) preparation_complete = 0;// save label pos in list

                ip += 5;
                break;
            }
            default:
                preparation_complete = 0;
                jvm_printf("adapte instruct %x not found\n", cur_inst);
        }
    }

#if defined(__APPLE__) || defined(__linux__)
    if (preparation_complete && ip == end)
        jarbox_prepared_publish(method, prepared_hash, prepared_epoch);
prepared_finish:
#else
    (void)preparation_complete;
#endif
    memcpy(ca->bytecode_for_jit, ca->code, ca->code_length);

    u8 *mc = ca->code;
    if (ca->code_length == 5) {//optimize getter eg: void getSize(){return this.size;}
        u8 mc4 = mc[4];
        if (method->para_count_with_this == 1
            && mc[1] == op_getfield
            && mc[0] == op_aload_0
            && (mc4 >= op_ireturn && mc4 <= op_areturn)) {
            method->is_getter = 1;
            //jvm_printf(" getter %s.%s  %d \n", utf8_cstr(method->_this_class->name), utf8_cstr(method->name), method->_this_class->status);
        }
    } else if (ca->code_length == 6) {//optimize setter eg: void setSize(int size){this.size=size;}
        u8 mc1 = mc[1];
        if (method->para_count_with_this == 2
            && mc[5] == op_return
            && mc[0] == op_aload_0
            && mc[2] == op_putfield
            && (mc1 == op_aload_1 || mc1 == op_dload_1 || mc1 == op_lload_1 || mc1 == op_iload_1 || mc1 == op_fload_1)) {
            method->is_setter = 1;
            //jvm_printf(" setter %s.%s  %d \n", utf8_cstr(method->_this_class->name), utf8_cstr(method->name), method->_this_class->status);
        }
    }
}

s32 _convert_to_code_attribute(CodeAttribute *ca, AttributeInfo *attr, JClass *clazz) {
    s32 info_p = 0;

    ca->attribute_name_index = attr->attribute_name_index;
    ca->attribute_length = attr->attribute_length;
    Short2Char s2c;
    s2c.c1 = attr->info[info_p++];
    s2c.c0 = attr->info[info_p++];
    ca->max_stack = s2c.s;
    s2c.c1 = attr->info[info_p++];
    s2c.c0 = attr->info[info_p++];
    ca->max_locals = s2c.s;
    Int2Float i2c;
    i2c.c3 = attr->info[info_p++];
    i2c.c2 = attr->info[info_p++];
    i2c.c1 = attr->info[info_p++];
    i2c.c0 = attr->info[info_p++];
    ca->code_length = i2c.i;
    ca->code = (u8 *) jvm_calloc(sizeof(u8) * ca->code_length);
    ca->bytecode_for_jit = (u8 *) jvm_calloc(sizeof(u8) * ca->code_length);
    memcpy(ca->code, attr->info + info_p, ca->code_length);
    info_p += ca->code_length;
    s2c.c1 = attr->info[info_p++];
    s2c.c0 = attr->info[info_p++];
    ca->exception_table_length = s2c.s;
    s32 bytelen = sizeof(ExceptionTable) * ca->exception_table_length;
    ca->exception_table = jvm_calloc(bytelen);
    s32 i;
    for (i = 0; i < 4 * ca->exception_table_length; i++) {
        s2c.c1 = attr->info[info_p++];
        s2c.c0 = attr->info[info_p++];
        ((u16 *) ca->exception_table)[i] = s2c.s;
    }
    //line number
    s2c.c1 = attr->info[info_p++];
    s2c.c0 = attr->info[info_p++];
    s32 attr_count = (u16) s2c.s;
    for (i = 0; i < attr_count; i++) {
        s2c.c1 = attr->info[info_p++];
        s2c.c0 = attr->info[info_p++];
        s32 attribute_name_index = (u16) s2c.s;
        i2c.c3 = attr->info[info_p++];
        i2c.c2 = attr->info[info_p++];
        i2c.c1 = attr->info[info_p++];
        i2c.c0 = attr->info[info_p++];
        s32 attribute_lenth = (u32) i2c.i;
        //Line number table
        if (utf8_equals_c(class_get_utf8_string(clazz, attribute_name_index), "LineNumberTable")) {
            s2c.c1 = attr->info[info_p++];
            s2c.c0 = attr->info[info_p++];
            ca->line_number_table_length = (u16) s2c.s;
            ca->line_number_table = jvm_calloc(sizeof(u32) * ca->line_number_table_length);
            s32 j;
            for (j = 0; j < ca->line_number_table_length; j++) {
                s2c.c1 = attr->info[info_p++];
                s2c.c0 = attr->info[info_p++];
                //setFieldShort(ca->line_number_table[j].start_pc, s2c.s);
                ca->line_number_table[j].start_pc = s2c.s;
                s2c.c1 = attr->info[info_p++];
                s2c.c0 = attr->info[info_p++];
                //setFieldShort(ca->line_number_table[j].line_number, s2c.s);
                ca->line_number_table[j].line_number = s2c.s;
            }
        } else if (utf8_equals_c(class_get_utf8_string(clazz, attribute_name_index), "LocalVariableTable")) {
            s2c.c1 = attr->info[info_p++];
            s2c.c0 = attr->info[info_p++];
            ca->local_var_table_length = (u16) s2c.s;
            ca->local_var_table = jvm_calloc(sizeof(LocalVarTable) * ca->local_var_table_length);
            s32 j;
            for (j = 0; j < ca->local_var_table_length; j++) {
                s2c.c1 = attr->info[info_p++];
                s2c.c0 = attr->info[info_p++];
                ca->local_var_table[j].start_pc = s2c.s;
                s2c.c1 = attr->info[info_p++];
                s2c.c0 = attr->info[info_p++];
                ca->local_var_table[j].length = s2c.s;
                s2c.c1 = attr->info[info_p++];
                s2c.c0 = attr->info[info_p++];
                ca->local_var_table[j].name_index = s2c.s;
                s2c.c1 = attr->info[info_p++];
                s2c.c0 = attr->info[info_p++];
                ca->local_var_table[j].descriptor_index = s2c.s;
                s2c.c1 = attr->info[info_p++];
                s2c.c0 = attr->info[info_p++];
                ca->local_var_table[j].index = s2c.s;
            }
        } else {
            info_p += attribute_lenth;
        }
    }
    return 0;
}

void _convert_2_bootstrap_methods(AttributeInfo *attr, JClass *clazz) {
    BootstrapMethodsAttr *bms = jvm_calloc(sizeof(BootstrapMethodsAttr));
    s32 ptr = 0;
    Short2Char s2c;
    s2c.c1 = attr->info[ptr++];
    s2c.c0 = attr->info[ptr++];
    bms->num_bootstrap_methods = s2c.s;
    bms->bootstrap_methods = jvm_calloc(sizeof(BootstrapMethod) * bms->num_bootstrap_methods);

    s32 i;
    for (i = 0; i < bms->num_bootstrap_methods; i++) {
        BootstrapMethod *bm = &bms->bootstrap_methods[i];
        s2c.c1 = attr->info[ptr++];
        s2c.c0 = attr->info[ptr++];
        bm->bootstrap_method_ref = s2c.s;

        s2c.c1 = attr->info[ptr++];
        s2c.c0 = attr->info[ptr++];
        bm->num_bootstrap_arguments = s2c.s;
        bm->bootstrap_arguments = jvm_calloc(sizeof(u16) * bm->num_bootstrap_arguments);
        s32 j;
        for (j = 0; j < bm->num_bootstrap_arguments; j++) {
            s2c.c1 = attr->info[ptr++];
            s2c.c0 = attr->info[ptr++];
            bm->bootstrap_arguments[j] = s2c.s;
        }

    }
    jvm_free(attr->info);
    attr->info = NULL;
    clazz->bootstrapMethodAttr = bms;
}

void _class_bootstrap_methods_destroy(JClass *clazz) {
    BootstrapMethodsAttr *bms = clazz->bootstrapMethodAttr;
    if (!bms)return;

    s32 i;
    for (i = 0; i < bms->num_bootstrap_methods; i++) {
        BootstrapMethod *bm = &bms->bootstrap_methods[i];

        if (bm->bootstrap_arguments) {
            jvm_free(bm->bootstrap_arguments);
        }
    }
    jvm_free(bms->bootstrap_methods);
    jvm_free(bms);
    clazz->bootstrapMethodAttr = NULL;
}

// Parse element value recursively
ElementValue *_parse_element_value(u8 *info, s32 *ptr) {
    ElementValue *ev = jvm_calloc(sizeof(ElementValue));
    ev->tag = info[(*ptr)++];

    switch (ev->tag) {
        case ELEMENT_VALUE_BYTE:
        case ELEMENT_VALUE_CHAR:
        case ELEMENT_VALUE_DOUBLE:
        case ELEMENT_VALUE_FLOAT:
        case ELEMENT_VALUE_INT:
        case ELEMENT_VALUE_LONG:
        case ELEMENT_VALUE_SHORT:
        case ELEMENT_VALUE_BOOLEAN:
        case ELEMENT_VALUE_STRING: {
            Short2Char s2c;
            s2c.c1 = info[(*ptr)++];
            s2c.c0 = info[(*ptr)++];
            ev->value.const_value_index = s2c.us;
            break;
        }
        case ELEMENT_VALUE_ENUM: {
            Short2Char s2c;
            s2c.c1 = info[(*ptr)++];
            s2c.c0 = info[(*ptr)++];
            ev->value.enum_const_value.type_name_index = s2c.us;
            s2c.c1 = info[(*ptr)++];
            s2c.c0 = info[(*ptr)++];
            ev->value.enum_const_value.const_name_index = s2c.us;
            break;
        }
        case ELEMENT_VALUE_CLASS: {
            Short2Char s2c;
            s2c.c1 = info[(*ptr)++];
            s2c.c0 = info[(*ptr)++];
            ev->value.class_info_index = s2c.us;
            break;
        }
        case ELEMENT_VALUE_ANNOTATION: {
            // For simplicity, we'll implement this later
            ev->value.annotation_value = NULL;
            break;
        }
        case ELEMENT_VALUE_ARRAY: {
            Short2Char s2c;
            s2c.c1 = info[(*ptr)++];
            s2c.c0 = info[(*ptr)++];
            ev->value.array_value.num_values = s2c.us;
            ev->value.array_value.values = jvm_calloc(sizeof(ElementValue) * ev->value.array_value.num_values);
            s32 j;
            for (j = 0; j < ev->value.array_value.num_values; j++) {
                ElementValue *nested_ev = _parse_element_value(info, ptr);
                ev->value.array_value.values[j] = *nested_ev;
                jvm_free(nested_ev);
            }
            break;
        }
    }
    return ev;
}

RuntimeVisibleAnnotationsAttr *_parse_runtime_visible_annotations(u8 *info) {
    RuntimeVisibleAnnotationsAttr *annotations = jvm_calloc(sizeof(RuntimeVisibleAnnotationsAttr));
    s32 ptr = 0;

    // Read number of annotations
    Short2Char s2c;
    s2c.c1 = info[ptr++];
    s2c.c0 = info[ptr++];
    annotations->num_annotations = s2c.us;

    if (annotations->num_annotations > 0) {
        annotations->annotations = jvm_calloc(sizeof(Annotation) * annotations->num_annotations);

        s32 i;
        for (i = 0; i < annotations->num_annotations; i++) {
            Annotation *ann = &annotations->annotations[i];

            // Read type index
            s2c.c1 = info[ptr++];
            s2c.c0 = info[ptr++];
            ann->type_index = s2c.us;

            // Read number of element value pairs
            s2c.c1 = info[ptr++];
            s2c.c0 = info[ptr++];
            ann->num_element_value_pairs = s2c.us;

            if (ann->num_element_value_pairs > 0) {
                ann->element_value_pairs = jvm_calloc(sizeof(ElementValuePair) * ann->num_element_value_pairs);

                s32 j;
                for (j = 0; j < ann->num_element_value_pairs; j++) {
                    ElementValuePair *evp = &ann->element_value_pairs[j];

                    // Read element name index
                    s2c.c1 = info[ptr++];
                    s2c.c0 = info[ptr++];
                    evp->element_name_index = s2c.us;

                    // Parse element value
                    ElementValue *ev = _parse_element_value(info, &ptr);
                    evp->value = *ev;
                    jvm_free(ev);
                }
            }
        }
    }

    return annotations;
}

void _convert_2_runtime_visible_annotations(AttributeInfo *attr, JClass *clazz) {
    RuntimeVisibleAnnotationsAttr *annotations = _parse_runtime_visible_annotations(attr->info);
    jvm_free(attr->info);
    attr->info = NULL;
    clazz->annotationsAttr = annotations;
}

void _annotations_destroy(RuntimeVisibleAnnotationsAttr *annotations) {
    if (!annotations) return;

    s32 i;
    for (i = 0; i < annotations->num_annotations; i++) {
        Annotation *ann = &annotations->annotations[i];
        if (ann->element_value_pairs) {
            s32 j;
            for (j = 0; j < ann->num_element_value_pairs; j++) {
                ElementValuePair *evp = &ann->element_value_pairs[j];
                // Clean up element value if needed
                if (evp->value.tag == ELEMENT_VALUE_ARRAY && evp->value.value.array_value.values) {
                    jvm_free(evp->value.value.array_value.values);
                }
            }
            jvm_free(ann->element_value_pairs);
        }
    }
    jvm_free(annotations->annotations);
    jvm_free(annotations);
}

void _class_annotations_destroy(JClass *clazz) {
    _annotations_destroy(clazz->annotationsAttr);
    clazz->annotationsAttr = NULL;
}

/* Fast path for valid JVM parameter descriptors. Collect at most 255 slots
 * before publishing the output, so unsupported inputs leave it untouched.
 * Reference types and arrays always occupy one slot, including long[] and
 * double[]. No temporary Utf8String, substring shifts or per-ref output. */
static s32 jarbox_method_para_fast(Utf8String *methodType, Utf8String *out) {
    if (!methodType || !methodType->data || methodType->length < 3 ||
        methodType->data[0] != '(') return -1;
    const unsigned char *data = methodType->data;
    const s32 len = methodType->length;
    s32 pos = 1, slots = 0, n = 0;
    unsigned char types[255];
    while (pos < len && data[pos] != ')') {
        int array = 0;
        while (pos < len && data[pos] == '[') { array = 1; ++pos; }
        if (pos >= len) return -1;
        unsigned char ch = data[pos++];
        unsigned char kind;
        switch (ch) {
            case 'S': case 'C': case 'B': case 'I': case 'F': case 'Z':
                kind = array ? 'R' : '4'; break;
            case 'D': case 'J':
                kind = array ? 'R' : '8'; break;
            case 'L': {
                s32 start = pos;
                while (pos < len && data[pos] != ';') {
                    if (data[pos] == '(' || data[pos] == ')' || data[pos] == '[' ||
                        data[pos] == 0) return -1;
                    ++pos;
                }
                if (pos == start || pos >= len) return -1;
                ++pos;
                kind = 'R'; break;
            }
            default: return -1;
        }
        slots += kind == '8' ? 2 : 1;
        if (slots > 255) return -1;
        if (out) types[n++] = kind;
    }
    // Preserve the legacy last-')' behavior for unusual descriptors by
    // declining the fast path if another ')' is present after this one.
    if (pos >= len || pos + 1 >= len) return -1;
    for (s32 i = pos + 1; i < len; ++i)
        if (data[i] == ')') return -1;
    if (out && n) utf8_append_data(out, (const char *)types, n);
    return slots;
}

s32 parseMethodPara(Utf8String *methodType, Utf8String *out) {
    s32 fast = jarbox_method_para_fast(methodType, out);
    if (fast >= 0) return fast;
    // Keep legacy behavior for unusual descriptors outside the fast path.
    s32 count = 0;
    Utf8String *para = utf8_create_copy(methodType);
    utf8_substring(para, utf8_indexof_c(para, "(") + 1, utf8_last_indexof_c(para, ")"));
    //Split method parameters from back to front, pop them from the stack and put them into local variables
    s32 i = 0;
    while (para->length > 0) {
        c8 ch = utf8_char_at(para, 0);
        switch (ch) {
            case 'S':
            case 'C':
            case 'B':
            case 'I':
            case 'F':
            case 'Z':
                utf8_substring(para, 1, para->length);
                utf8_append_c(out, "4");
                count++;
                break;
            case 'D':
            case 'J': {
                utf8_substring(para, 1, para->length);
                utf8_append_c(out, "8");
                count += 2;
                break;
            }
            case 'L':
                utf8_substring(para, utf8_indexof_c(para, ";") + 1, para->length);
                utf8_append_c(out, "R");
                count += 1;
                break;
            case '[':
                while (utf8_char_at(para, 1) == '[') {
                    utf8_substring(para, 1, para->length);//Remove the [ character in [[[[LObject;
                }
                if (utf8_char_at(para, 1) == 'L') {
                    utf8_substring(para, utf8_indexof_c(para, ";") + 1, para->length);
                } else {
                    utf8_substring(para, 2, para->length);
                }
                utf8_append_c(out, "R");
                count += 1;
                break;
        }
        i++;
    }
    utf8_destroy(para);
    return count;
}

static s32 jarbox_method_para_slots(Utf8String *descriptor) {
    s32 slots = jarbox_method_para_fast(descriptor, NULL);
    if (slots >= 0) return slots;
    Utf8String *tmp = utf8_create();
    slots = parseMethodPara(descriptor, tmp);
    utf8_destroy(tmp);
    return slots;
}


/**
 * Convert each index into a direct address reference to speed up processing
 * @param clazz class
 */
void _class_optimize(JClass *clazz) {
    Utf8String *ustr = class_get_utf8_string(clazz,
                                             class_get_constant_classref(clazz, clazz->cff.this_class)->stringIndex);
    clazz->name = utf8_create_copy(ustr);
//    if (utf8_equals_c(clazz->name, "com/meslewis/simplegltf2/simpleviewer/SimpleViewer$1")) {
//        int debug = 1;
//    }
    s32 i;
    for (i = 0; i < clazz->interfacePool.clasz_used; i++) {
        ConstantClassRef *ptr = &clazz->interfacePool.clasz[i];
        ptr->name = class_get_utf8_string(clazz, class_get_constant_classref(clazz, ptr->stringIndex)->stringIndex);
    }

    for (i = 0; i < clazz->fieldPool.field_used; i++) {
        FieldInfo *fi = &clazz->fieldPool.field[i];
        fi->name = class_get_utf8_string(clazz, fi->name_index);
        fi->descriptor = class_get_utf8_string(clazz, fi->descriptor_index);
        fi->datatype_idx = getDataTypeIndex(utf8_char_at(fi->descriptor, 0));
        fi->isrefer = isDataReferByIndex(fi->datatype_idx);
        fi->datatype_bytes = DATA_TYPE_BYTES[fi->datatype_idx];
        fi->isvolatile = fi->access_flags & ACC_VOLATILE;
#if __JVM_OS_IOS__
        if ((fi->access_flags & ACC_STATIC) && clazz->name && fi->name && fi->descriptor)
            fi->game_health_field=jbh_field_role(utf8_cstr(clazz->name),utf8_cstr(fi->name),utf8_cstr(fi->descriptor));
#endif

        //for gc iterator fast
        if (isDataReferByIndex(fi->datatype_idx)) {
            if (fi->access_flags & ACC_STATIC) {
                arraylist_push_back_unsafe(clazz->staticFieldPtrIndex, fi);
            } else {
                arraylist_push_back_unsafe(clazz->insFieldPtrIndex, fi);
            }
        }

        //for static final
        s32 j;
        for (j = 0; j < fi->attributes_count; j++) {
            AttributeInfo *att = &fi->attributes[j];
            Utf8String *attName = class_get_constant_utf8(clazz, att->attribute_name_index)->utfstr;
            if (utf8_equals_c(attName, "ConstantValue")) {
                Short2Char s2c;
                s2c.c1 = att->info[0];
                s2c.c0 = att->info[1];
                fi->const_value_item = class_get_constant_item(clazz, s2c.us);
            } else if (utf8_equals_c(attName, "Signature")) {
                Short2Char s2c;
                s2c.c1 = att->info[0];
                s2c.c0 = att->info[1];
                fi->signature = class_get_utf8_string(clazz, s2c.us);
            } else if (utf8_equals_c(attName, "RuntimeVisibleAnnotations")) {
                fi->annotationsAttr = _parse_runtime_visible_annotations(att->info);
            }
        }

    }
    for (i = 0; i < clazz->methodPool.method_used; i++) {
        MethodInfo *ptr = &clazz->methodPool.method[i];
        ptr->name = class_get_utf8_string(clazz, ptr->name_index);
        ptr->descriptor = class_get_utf8_string(clazz, ptr->descriptor_index);
        ptr->_this_class = clazz;
#if __JVM_OS_IOS__
        if (clazz->name && ptr->name && ptr->descriptor)
            ptr->game_health_role = jbh_role(utf8_cstr(clazz->name),utf8_cstr(ptr->name),utf8_cstr(ptr->descriptor));
#endif
        if (!ptr->paraType) {//First execution
            // eg:  (Ljava/lang/Object;IBLjava/lang/String;[[[ILjava/lang/Object;)Ljava/lang/String;Z
            ptr->paraType = utf8_create();
            //parse method description return slots
            ptr->para_slots = parseMethodPara(ptr->descriptor, ptr->paraType);
            ptr->para_count_with_this = ptr->paraType->length;
            if (!(ptr->is_static)) {
                ptr->para_slots++;//add this pointer
                ptr->para_count_with_this++;
            }
            s32 pos = utf8_indexof_c(ptr->descriptor, ")") + 1;
            ptr->returnType = utf8_create_part(ptr->descriptor, pos, ptr->descriptor->length - pos);
            c8 ch = utf8_char_at(ptr->returnType, 0);
            if (ch == 'J' || ch == 'D') {
                ptr->return_slots = 2;
            } else if (ch == 'V') {
                ptr->return_slots = 0;
            } else {
                ptr->return_slots = 1;
            }
        }
        s32 j;

        //Convert attribute to CodeAttribute
        for (j = 0; j < ptr->attributes_count; j++) {
            Utf8String *attname = class_get_utf8_string(clazz, ptr->attributes[j].attribute_name_index);
            if (utf8_equals_c(attname, "Code") == 1) {
//                if (utf8_equals_c(clazz->name, "espresso/syntaxtree/ExpressionNode") && utf8_equals_c(ptr->name, "evaluateExp")) {
//                    int debug = 1;
//                }

                CodeAttribute *ca = jvm_calloc(sizeof(CodeAttribute));
                _convert_to_code_attribute(ca, &ptr->attributes[j], clazz);
                jvm_free(ptr->attributes[j].info);//useless deletion
                ptr->attributes[j].info = NULL;
                ptr->converted_code = ca;
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && !defined(TREO_VM_INT_LEAF_DISABLED)
                if (ptr->is_static && !ptr->is_native && !ptr->is_sync &&
                    ptr->return_slots == 1 && ptr->para_slots == ca->max_locals)
                    ptr->treo_int_leaf_kind = jarbox_int_leaf_match(
                        ca->code, ca->code_length, utf8_cstr(ptr->descriptor),
                        ca->max_locals, ca->max_stack, ca->exception_table_length);
#endif
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && !defined(TREO_VM_REF_LEAF_DISABLED)
                if (ptr->is_static && !ptr->is_native && !ptr->is_sync &&
                    ptr->para_slots == 0 && ptr->return_slots == 1)
                    ptr->treo_ref_leaf = jarbox_ref_leaf_match(
                        ca->code, ca->code_length, utf8_cstr(ptr->descriptor),
                        ca->max_locals, ca->max_stack, ca->exception_table_length);
#endif
#if defined(TREO_IOS_GAME_JIT) && __JVM_OS_IOS__ && defined(TREO_VM_DECODED_INT_EXPERIMENT) && TREO_VM_DECODED_INT_EXPERIMENT
                if (!ptr->treo_int_leaf_kind && ptr->is_static && !ptr->is_native && !ptr->is_sync &&
                    ptr->return_slots == 1 && ptr->para_slots == ca->max_locals)
                    ca->jarbox_decoded_int_plan = jarbox_decoded_int_build(
                        ca->code, ca->code_length, utf8_cstr(ptr->descriptor),
                        ca->max_locals, ca->max_stack, ca->exception_table_length);
#endif
                _changeBytesOrder(ptr);
                jit_init(ca);
            } else if (utf8_equals_c(attname, "Signature") == 1) {
                Short2Char s2c;
                s2c.c1 = ptr->attributes[j].info[0];
                s2c.c0 = ptr->attributes[j].info[1];
                ptr->signature = class_get_utf8_string(clazz, s2c.us);
            } else if (utf8_equals_c(attname, "Exceptions") == 1) {
                Short2Char s2c;
                s2c.c1 = ptr->attributes[j].info[0];
                s2c.c0 = ptr->attributes[j].info[1];
                ((u16 *) ptr->attributes[j].info)[0] = s2c.us;
                s32 cnt = s2c.us;
                s32 k;
                for (k = 1; k < cnt + 1; k++) {
                    s2c.c1 = ptr->attributes[j].info[k * 2 + 0];
                    s2c.c0 = ptr->attributes[j].info[k * 2 + 1];
                    ((u16 *) ptr->attributes[j].info)[k] = s2c.us;
                }
                ptr->exceptions_index_in_attributes = j;
            } else if (utf8_equals_c(attname, "RuntimeVisibleAnnotations") == 1) {
                ptr->annotationsAttr = _parse_runtime_visible_annotations(ptr->attributes[j].info);
            }
        }
    }
    for (i = 0; i < clazz->attributePool.attribute_used; i++) {
        AttributeInfo *ptr = &clazz->attributePool.attribute[i];
        Utf8String *name = class_get_utf8_string(clazz, ptr->attribute_name_index);
        if (utf8_equals_c(name, "SourceFile")) {
            Short2Char s2c;
            s2c.c1 = ptr->info[0];
            s2c.c0 = ptr->info[1];
            clazz->source = class_get_utf8_string(clazz, s2c.us);
        } else if (utf8_equals_c(name, "BootstrapMethods")) {
            _convert_2_bootstrap_methods(ptr, clazz);

        } else if (utf8_equals_c(name, "Signature")) {
            Short2Char s2c;
            s2c.c1 = ptr->info[0];
            s2c.c0 = ptr->info[1];
            clazz->signature = class_get_utf8_string(clazz, s2c.us);
        } else if (utf8_equals_c(name, "RuntimeVisibleAnnotations")) {
            _convert_2_runtime_visible_annotations(ptr, clazz);
        }

    }

    for (i = 0; i < clazz->constantPool.classRef->length; i++) {
        ConstantClassRef *ccr = (ConstantClassRef *) arraylist_get_value(clazz->constantPool.classRef, i);
        ccr->name = class_get_utf8_string(clazz, ccr->stringIndex);
    }

    for (i = 0; i < clazz->constantPool.fieldRef->length; i++) {
        ConstantFieldRef *cfr = (ConstantFieldRef *) arraylist_get_value(clazz->constantPool.fieldRef, i);
        cfr->nameAndType = class_get_constant_name_and_type(clazz, cfr->nameAndTypeIndex);
        cfr->name = class_get_utf8_string(clazz, cfr->nameAndType->nameIndex);
        cfr->descriptor = class_get_utf8_string(clazz, cfr->nameAndType->typeIndex);
        cfr->clsName = class_get_constant_classref(clazz, cfr->classIndex)->name;
    }
    for (i = 0; i < clazz->constantPool.methodRef->length; i++) {
        ConstantMethodRef *cmr = (ConstantMethodRef *) arraylist_get_value(clazz->constantPool.methodRef, i);
        cmr->nameAndType = class_get_constant_name_and_type(clazz, cmr->nameAndTypeIndex);
        cmr->name = class_get_utf8_string(clazz, cmr->nameAndType->nameIndex);
        cmr->descriptor = class_get_utf8_string(clazz, cmr->nameAndType->typeIndex);
        cmr->clsName = class_get_constant_classref(clazz, cmr->classIndex)->name;
//        if (utf8_equals_c(clazz->name, "java/lang/String")) {
//            printf("%s,%s\n", utf8_cstr(cmr->name), utf8_cstr(cmr->clsName));
//            int debug = 1;
//        }
        if (cmr->para_slots == -1) {
            cmr->para_slots = jarbox_method_para_slots(cmr->descriptor);
        }
    }
    for (i = 0; i < clazz->constantPool.interfaceMethodRef->length; i++) {
        // Interface refs are a distinct constant-pool table. Indexing
        // methodRef here can read the wrong entry (or NULL) in obfuscated
        // MIDlets and leave invokeinterface resolution uninitialized.
        ConstantMethodRef *cmr = (ConstantMethodRef *) arraylist_get_value(clazz->constantPool.interfaceMethodRef, i);
        cmr->nameAndType = class_get_constant_name_and_type(clazz, cmr->nameAndTypeIndex);
        cmr->name = class_get_utf8_string(clazz, cmr->nameAndType->nameIndex);
        cmr->descriptor = class_get_utf8_string(clazz, cmr->nameAndType->typeIndex);
        cmr->clsName = class_get_constant_classref(clazz, cmr->classIndex)->name;
        if (cmr->para_slots == -1) {
            cmr->para_slots = jarbox_method_para_slots(cmr->descriptor);
        }
    }

}


#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
/* Inclusive timing: recursive preparation can load another class.
 * These sums are not additive critical-path durations. */
static _Thread_local JarBoxSession *jarbox_class_profile_session;
static uint64_t jarbox_class_profile_clock(clockid_t clock) {
    struct timespec t;
    if (clock_gettime(clock, &t) != 0) return 0;
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}
static void jarbox_class_profile_add(uint64_t *counter, uint64_t start, clockid_t clock) {
    uint64_t end = jarbox_class_profile_clock(clock);
    if (start && end >= start)
        __atomic_fetch_add(counter, end - start, __ATOMIC_RELAXED);
}
#endif

/* Parse Class File */
s32 _LOAD_CLASS_FROM_BYTES(JClass *_this, ByteBuf *buf) {
    ClassFileFormat *cff = &(_this->cff);

    /* magic number */
    bytebuf_read_batch(buf, (c8 *) &cff->magic_number, 4);
//    fread(cff->magic_number, 4, 1, fp);

    /* minor_version */
    //fread(short_tmp, 2, 1, fp);
    Short2Char s2c;
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->minor_version = s2c.s;

    /* major_version */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->major_version = s2c.s;

    /* constant pool */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->constant_pool_count = s2c.s;
    /* constant pool table */
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    uint64_t pool0 = jarbox_class_profile_clock(CLOCK_THREAD_CPUTIME_ID);
#endif
    _parse_constant_pool(_this, buf, cff->constant_pool_count);
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    if (jarbox_class_profile_session)
        jarbox_class_profile_add(&jarbox_class_profile_session->lab_class_pool_cpu_ns, pool0, CLOCK_THREAD_CPUTIME_ID);
#endif
    /* access flag */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->access_flags = s2c.s;

    /* this class */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->this_class = s2c.s;

    /* super class */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->super_class = s2c.s;

    /* interfaceRef count */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->interface_count = s2c.s;
    /* interfaceRef pool table */
    _parse_interface_pool(_this, buf, cff->interface_count);

    /* fieldRef count */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->fields_count = s2c.s;

    /* fieldRef pool table */
    _parse_field_pool(_this, buf, cff->fields_count);
    /* methodRef count */
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->methods_count = s2c.s;

    /* methodRef pool table */
    _parse_method_pool(_this, buf, cff->methods_count);

    //attribute
    //fread(short_tmp, 2, 1, fp);
    s2c.c1 = (c8) bytebuf_read(buf);
    s2c.c0 = (c8) bytebuf_read(buf);
    cff->attributes_count = s2c.s;
    _parse_attribute_pool(_this, buf, cff->attributes_count);

    //fclose(fp);

#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    uint64_t optimize0 = jarbox_class_profile_clock(CLOCK_THREAD_CPUTIME_ID);
#endif
    _class_optimize(_this);
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
    if (jarbox_class_profile_session)
        jarbox_class_profile_add(&jarbox_class_profile_session->lab_class_optimize_cpu_ns, optimize0, CLOCK_THREAD_CPUTIME_ID);
#endif

    _this->status = CLASS_STATUS_LOADED;
    return 0;
}


JClass *class_parse(Instance *loader, ByteBuf *bytebuf, Runtime *runtime) {
    JClass *tmpclazz = NULL, *tmp_for_del = NULL;
    if (bytebuf != NULL) {
        tmp_for_del = class_create(runtime);
        tmp_for_del->jloader = loader;
        MiniJVM *jvm = runtime->jvm;

#if defined(__APPLE__) || defined(__linux__)
        JarBoxPreparedProfile profile = {0};
        JarBoxPreparedProfile *previous_profile = jarbox_prepared_profile;
        jarbox_prepared_profile = jvm->session ? &profile : NULL;
#endif
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
        JarBoxSession *previous_class_session = jarbox_class_profile_session;
        jarbox_class_profile_session = jvm->session;
        uint64_t wall0 = jarbox_class_profile_clock(CLOCK_MONOTONIC);
        uint64_t cpu0 = jarbox_class_profile_clock(CLOCK_THREAD_CPUTIME_ID);
#endif
        s32 iret = tmp_for_del->_load_class_from_bytes(tmp_for_del, bytebuf);//load file
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
        jarbox_class_profile_session = previous_class_session;
        if (jvm->session) {
            jarbox_class_profile_add(&jvm->session->lab_class_parse_cpu_ns, cpu0, CLOCK_THREAD_CPUTIME_ID);
            jarbox_class_profile_add(&jvm->session->lab_class_parse_wall_ns, wall0, CLOCK_MONOTONIC);
            __atomic_fetch_add(&jvm->session->lab_class_parse_calls, 1, __ATOMIC_RELAXED);
        }
#endif
#if defined(__APPLE__) || defined(__linux__)
        jarbox_prepared_profile = previous_profile;
        if (jvm->session && profile.candidates) {
            __atomic_fetch_add(&jvm->session->shared_prepared_candidates, profile.candidates, __ATOMIC_RELAXED);
            if (profile.hits) {
                __atomic_fetch_add(&jvm->session->shared_prepared_hits, profile.hits, __ATOMIC_RELAXED);
                __atomic_fetch_add(&jvm->session->shared_prepared_hit_bytes, profile.hit_bytes, __ATOMIC_RELAXED);
            }
        }
#endif

        if (iret == 0) {
            tmpclazz = classes_get(jvm, loader, tmp_for_del->name);// if class already loaded
            if (!tmpclazz) {
                tmpclazz = tmp_for_del;
                tmp_for_del = NULL;
                classes_put(jvm, tmpclazz);
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                wall0 = jarbox_class_profile_clock(CLOCK_MONOTONIC);
                cpu0 = jarbox_class_profile_clock(CLOCK_THREAD_CPUTIME_ID);
#endif
                class_prepar(loader, tmpclazz, runtime);
#if defined(JARBOX_DESKTOP_LAB) && JARBOX_DESKTOP_LAB
                if (jvm->session) {
                    jarbox_class_profile_add(&jvm->session->lab_class_prepare_cpu_ns, cpu0, CLOCK_THREAD_CPUTIME_ID);
                    jarbox_class_profile_add(&jvm->session->lab_class_prepare_wall_ns, wall0, CLOCK_MONOTONIC);
                    __atomic_fetch_add(&jvm->session->lab_class_prepare_calls, 1, __ATOMIC_RELAXED);
                }
#endif
                if (jdwp_client_count(jvm->jdwpserver) && tmpclazz)event_on_class_prepare(jvm->jdwpserver, runtime, tmpclazz);
#if _JVM_DEBUG_LOG_LEVEL > 2
                jvm_printf("load class (%016llx load %016llx):  %s \n", (s64) (intptr_t) loader, (s64) (intptr_t) tmpclazz, utf8_cstr(tmpclazz->name));
#endif
            } else {
                //may be user load class twice or more from ClassLoader.defineClass()
                jvm_printf("multiple load class: %llx  %s \n", (s64) (intptr_t) tmp_for_del, utf8_cstr(tmp_for_del->name));
            }
        } else {
            jvm_printf("load class error: %llx  %s \n", (s64) (intptr_t) tmp_for_del, utf8_cstr(tmp_for_del->name));
        }
        if (tmp_for_del) {
            // class register to gc when it created ,
            // gc will remove the same name class from class_table when gc destroy this class ,
            // so we need clear its name to avoid gc remove a class with same name
            utf8_clear(tmp_for_del->name);
        }
    }
    return tmpclazz;
}

/**
 * Loads a Java class from the classpath using specified ClassLoader or the bootstrap classloader.
 *
 * @param jloader The Instance pointer representing the ClassLoader to use for loading, or NULL for the bootstrap classloader.
 * @param pClassName The Utf8String containing the fully-qualified name of the class to load.
 * @param runtime A pointer to the Runtime instance that represents the current execution context.
 * @return A JClass* pointer to the loaded class on success; NULL if the class could not be found or loaded.

 * This function performs the following steps:
 * 1. Copies and normalizes the class name (replacing '.' with '/').
 * 2. Tries to find the class in the JVM's classes map using the given ClassLoader.
   *   If the class name starts with "[", it creates an array class instead.
 * 3. If the class is not found, attempts to load the ".class" file from the classpath associated with the ClassLoader.
 * 4. Parses the loaded bytecode into a JClass structure using `class_parse`.
 * 5. If loading through ClassLoader fails, and a custom `launcher_loadClass` method is available, calls this method to attempt loading.
 * 6. Cleans up resources and returns the loaded class, or NULL if the class was not found or could not be loaded.
 * 7. Logs debug information if the class cannot be found and `_JVM_DEBUG_LOG_LEVEL > 2`.
 */

JClass *load_class(Instance *jloader, Utf8String *pClassName, Runtime *runtime) {
    if (!pClassName)return NULL;
    MiniJVM *jvm = runtime->jvm;
    //
    Utf8String *clsName = utf8_create_copy(pClassName);
    utf8_replace_c(clsName, ".", "/");

    JClass *tmpclazz = classes_get(jvm, jloader, clsName);

    if (utf8_indexof_c(clsName, "[") == 0) {
        tmpclazz = array_class_create_get(runtime, jloader, clsName);
    }
    if (!tmpclazz) {
        ByteBuf *bytebuf = NULL;
        PeerClassLoader *pcl = jloader ? classLoaders_find_by_instance(jvm, jloader) : jvm->boot_classloader;


        utf8_append_c(clsName, ".class");
        bytebuf = load_file_from_classpath(pcl, clsName);//load class from classloader
        if (bytebuf != NULL) {
            tmpclazz = class_parse(jloader, bytebuf, runtime);
            bytebuf_destroy(bytebuf);
        } else if (jloader) { //using appclassloader load
            if (jvm->shortcut.launcher_loadClass) {
//                if (utf8_equals_c(pClassName, "test/AppManagerTest")) {
//                    int debug = 1;
//                }

                runtime->thrd_info->no_pause++;
                utf8_clear(clsName);
                utf8_append(clsName, pClassName);
                utf8_replace_c(clsName, "/", ".");
                // save the enclosing Java operand-stack depth. A failed
                // app ClassLoader.loadClass() returns an exception on the
                // shared stack; this helper returns NULL (not an exception
                // status), so leaving that Throwable there corrupts the
                // caller's operand stack. In particular a speculative eager
                // method resolution can otherwise replace an invokevirtual
                // receiver with java/lang/ClassNotFoundException.
                RuntimeStack *loader_stack = runtime->stack;
                const s32 loader_stack_before = stack_size(loader_stack);
                Instance *jstr = jstring_create(pClassName, runtime);
                push_ref(loader_stack, jstr);
                push_ref(loader_stack, jloader);

                s32 ret = execute_method_impl(jvm->shortcut.launcher_loadClass, runtime);
                if (ret == RUNTIME_STATUS_NORMAL &&
                    stack_size(loader_stack) > loader_stack_before) {
                    Instance *ins_of_clazz = pop_ref(loader_stack);
                    if (ins_of_clazz) {
                        tmpclazz = insOfJavaLangClass_get_classHandle(runtime, ins_of_clazz);
                    }
                }
                // On failure, discard the Throwable belonging to this
                // unsuccessful internal lookup. A bytecode operation that
                // truly requires the missing class still receives NULL and
                // must raise its own linkage/lookup error at that site.
                // Do not discard stack values belonging to the caller.
                if (stack_size(loader_stack) > loader_stack_before) {
                    loader_stack->sp = loader_stack->store + loader_stack_before;
                }
                runtime->thrd_info->no_pause--;
            }
        }
    }
#if _JVM_DEBUG_LOG_LEVEL > 2
    if (!tmpclazz) {
        //jvm_printf("class not found in bootstrap classpath:  %s \n", utf8_cstr(clsName));
    }
#endif
    utf8_destroy(clsName);
    return tmpclazz;
}


s32 _DESTROY_CLASS(JClass *clazz) {
#if _JVM_DEBUG_LOG_LEVEL > 2
    jvm_printf("destroy class (%016llx load %016llx):  %s \n", (s64) (intptr_t) clazz->jloader, (s64) (intptr_t) clazz, utf8_cstr(clazz->name));
#endif
    //
    _class_method_info_destroy(clazz);
    _class_bootstrap_methods_destroy(clazz);
    _class_annotations_destroy(clazz);
    _class_interface_pool_destroy(clazz);
    _class_field_info_destroy(clazz);
    _class_constant_pool_destroy(clazz);
    _class_attribute_info_destroy(clazz);
    if (clazz->field_static)jvm_free(clazz->field_static);
    clazz->field_static = NULL;
    if (clazz->constant_item_ptr)jvm_free(clazz->constant_item_ptr);
    clazz->constant_item_ptr = NULL;
    jthreadlock_destroy(&clazz->mb);
    constant_list_destroy(clazz);
    utf8_destroy(clazz->name);
    return 0;
}
