/* Mac-only memory characterization. Two fresh processes; not an iOS RAM claim. */
#define main parity_main
#include "darwin_single_backing.c"
#undef main
#include <mach/task_info.h>
static uint64_t footprint(void){
    task_vm_info_data_t vm={0}; mach_msg_type_number_t count=TASK_VM_INFO_COUNT;
    CHECK(task_info(mach_task_self(),TASK_VM_INFO,(task_info_t)&vm,&count)==KERN_SUCCESS);
    return vm.phys_footprint;
}
int main(int argc,char **argv){
    CHECK(argc==2);int shared=strcmp(argv[1],"shared")==0;CHECK(shared||strcmp(argv[1],"old")==0);
    cs=CGColorSpaceCreateDeviceRGB();CHECK(cs);
    enum {N=192,W=256,H=256};CGImageRef images[N];CFDataRef pixels[N];
    CGContextRef canvas=ctx(W,H);
    /* Warm framework allocations identically before measuring. */
    CGContextRef warm=ctx(W,H);seed(warm,W,H,0);CGImageRef wi=CGBitmapContextCreateImage(warm);
    CGContextDrawImage(canvas,CGRectMake(0,0,W,H),wi);CGImageRelease(wi);CGContextRelease(warm);
    uint64_t before=footprint();
    for(unsigned k=0;k<N;k++){
        CGContextRef c=ctx(W,H);seed(c,W,H,k);
        CGImageRef old=CGBitmapContextCreateImage(c);CHECK(old);
        pixels[k]=CFDataCreate(NULL,CGBitmapContextGetData(c),W*H*4);CHECK(pixels[k]);
        if(shared){RenderImage ri={old,W,H,W};images[k]=jb_single_snapshot(&ri,pixels[k]);CHECK(images[k]);CGImageRelease(old);}
        else images[k]=old;
        CGContextRelease(c);
    }
    uint64_t retained=footprint();
    for(unsigned repeat=0;repeat<3;repeat++)for(unsigned k=0;k<N;k++){
        CGContextDrawImage(canvas,CGRectMake(0,0,W,H),images[k]);CGContextFlush(canvas);
        CHECK(CFDataGetLength(pixels[k])==W*H*4);
    }
    uint64_t drawn=footprint();
    for(unsigned k=0;k<N;k++){CGImageRelease(images[k]);CFRelease(pixels[k]);}
    uint64_t released=footprint();
    CGContextRelease(canvas);CGColorSpaceRelease(cs);
    printf("MEM mode=%s n=%u pixel_bytes=%llu before=%llu retained=%llu drawn=%llu released=%llu\n",argv[1],N,(unsigned long long)N*W*H*4,(unsigned long long)before,(unsigned long long)retained,(unsigned long long)drawn,(unsigned long long)released);
    return 0;
}
