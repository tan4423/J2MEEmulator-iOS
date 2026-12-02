/* V16 isolated Darwin gate, not app integration. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <ImageIO/ImageIO.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <mach/mach.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);exit(1);} }while(0)
typedef struct {CGImageRef immutableSnapshot; int width,height;size_t softwareStride;} RenderImage;
static CGImageRef jb_single_snapshot(RenderImage *img, CFDataRef pixels) {
    CGImageRef old = img->immutableSnapshot;
    const size_t row=img->softwareStride * 4u;
    if (!old || CGImageIsMask(old) ||
        CGImageGetWidth(old)!=(size_t)img->width ||
        CGImageGetHeight(old)!=(size_t)img->height ||
        CGImageGetBitsPerComponent(old)!=8 || CGImageGetBitsPerPixel(old)!=32 ||
        CGImageGetBytesPerRow(old)!=row ||
        CGImageGetBitmapInfo(old)!=(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little) ||
        !CGImageGetColorSpace(old) || CGImageGetDecode(old)!=NULL ||
        (size_t)CFDataGetLength(pixels)!=row*(size_t)img->height) return NULL;
    CGDataProviderRef provider=CGDataProviderCreateWithCFData(pixels);
    if (!provider) return NULL;
    CGImageRef snapshot=CGImageCreate(img->width,img->height,8,32,row,
        CGImageGetColorSpace(old),CGImageGetBitmapInfo(old),provider,NULL,
        CGImageGetShouldInterpolate(old),CGImageGetRenderingIntent(old));
    CGDataProviderRelease(provider);
    return snapshot;
}
static CGColorSpaceRef cs;
static CGContextRef ctx(size_t w,size_t h) {
    CGContextRef c=CGBitmapContextCreate(NULL,w,h,8,w*4,cs,kCGImageAlphaPremultipliedFirst|kCGBitmapByteOrder32Little);
    CHECK(c); return c;
}
static void seed(CGContextRef c,size_t w,size_t h,unsigned k) {
    uint8_t *p=CGBitmapContextGetData(c);
    for(size_t i=0;i<w*h;i++){unsigned a=(unsigned)((i*29+k*13)%256);
        p[i*4]=(uint8_t)((i*11+k)% (a+1));p[i*4+1]=(uint8_t)((i*5+k)% (a+1));
        p[i*4+2]=(uint8_t)((i*19+k)% (a+1));p[i*4+3]=(uint8_t)a;}
}
static CGImageRef roundtrip(CGImageRef source,CFStringRef type){
    CFMutableDataRef data=CFDataCreateMutable(NULL,0);CHECK(data);
    CGImageDestinationRef dest=CGImageDestinationCreateWithData(data,type,1,NULL);CHECK(dest);
    CGImageDestinationAddImage(dest,source,NULL);CHECK(CGImageDestinationFinalize(dest));CFRelease(dest);
    CGImageSourceRef dec=CGImageSourceCreateWithData(data,NULL);CHECK(dec);
    CGImageRef img=CGImageSourceCreateImageAtIndex(dec,0,NULL);CHECK(img);
    CFRelease(dec);CFRelease(data);return img;
}
static void compare(CGImageRef a,CGImageRef b,size_t w,size_t h,int kind) {
    CGContextRef x=ctx(w,h),y=ctx(w,h);
    CGContextSetBlendMode(x,kCGBlendModeCopy);CGContextSetBlendMode(y,kCGBlendModeCopy);
    if(kind==2){CGContextTranslateCTM(x,w,0);CGContextTranslateCTM(y,w,0);CGContextScaleCTM(x,-1,1);CGContextScaleCTM(y,-1,1);}
    CGContextDrawImage(x,CGRectMake(0,0,w,h),a);CGContextDrawImage(y,CGRectMake(0,0,w,h),b);
    CGContextFlush(x);CGContextFlush(y);
    CHECK(memcmp(CGBitmapContextGetData(x),CGBitmapContextGetData(y),w*h*4)==0);
    CGContextRelease(x);CGContextRelease(y);
}
typedef struct {CGImageRef a,b;CFDataRef pixels;size_t w,h;} Work;
static void *worker(void *arg){
    Work *v=arg;
    for(int j=0;j<20;j++){CGImageRef a=CGImageRetain(v->a),b=CGImageRetain(v->b);CFDataRef p=CFRetain(v->pixels);
        compare(a,b,v->w,v->h,j%3);CHECK(CFDataGetLength(p)==(CFIndex)(v->w*v->h*4));
        CGImageRelease(a);CGImageRelease(b);CFRelease(p);}
    return NULL;
}
int main(void){
    cs=CGColorSpaceCreateDeviceRGB();CHECK(cs);
    size_t dims[][2]={{1,1},{3,7},{17,29},{128,96},{256,512}};
    unsigned checks=0;
    for(unsigned d=0;d<sizeof dims/sizeof dims[0];d++)for(unsigned type=0;type<3;type++){
        size_t w=dims[d][0],h=dims[d][1];CGContextRef c=ctx(w,h);seed(c,w,h,d+type);
        if(type){CGImageRef initial=CGBitmapContextCreateImage(c);CHECK(initial);CGImageRef decoded=roundtrip(initial,type==1?CFSTR("public.png"):CFSTR("public.jpeg"));CGImageRelease(initial);
            CGContextClearRect(c,CGRectMake(0,0,w,h));CGContextDrawImage(c,CGRectMake(0,0,w,h),decoded);CGImageRelease(decoded);}
        CGImageRef old=CGBitmapContextCreateImage(c);CHECK(old);
        CFDataRef pixels=CFDataCreate(NULL,CGBitmapContextGetData(c),(CFIndex)(w*h*4));CHECK(pixels);
        RenderImage ri={old,(int)w,(int)h,w};
        printf("fixture=%u type=%u bitmap=%u row=%zu interp=%d\n",d,type,(unsigned)CGImageGetBitmapInfo(old),CGImageGetBytesPerRow(old),CGImageGetShouldInterpolate(old));
        CGImageRef shared=jb_single_snapshot(&ri,pixels);CHECK(shared);
        RenderImage invalid=ri;invalid.width++;CHECK(!jb_single_snapshot(&invalid,pixels));
        CFDataRef data=CGDataProviderCopyData(CGImageGetDataProvider(shared));CHECK(data);
        CHECK(CFDataGetLength(data)==CFDataGetLength(pixels)&&!memcmp(CFDataGetBytePtr(data),CFDataGetBytePtr(pixels),w*h*4));CFRelease(data);
        CGContextRelease(c); /* no retained writable context */
        compare(old,shared,w,h,0);compare(old,shared,w*2+1,h*2+1,1);compare(old,shared,w,h,2);
        if(w>2&&h>2){CGImageRef a=CGImageCreateWithImageInRect(old,CGRectMake(1,1,w-2,h-2)),b=CGImageCreateWithImageInRect(shared,CGRectMake(1,1,w-2,h-2));CHECK(a&&b);compare(a,b,w-2,h-2,0);CGImageRelease(a);CGImageRelease(b);}
        if(d==3){Work v={old,shared,pixels,w,h};pthread_t threads[4];for(int i=0;i<4;i++)CHECK(!pthread_create(&threads[i],NULL,worker,&v));for(int i=0;i<4;i++)CHECK(!pthread_join(threads[i],NULL));}
        CFRelease(pixels); /* provider still owns backing */
        compare(old,shared,w,h,0);CGImageRelease(old);CGImageRelease(shared);checks++;
    }
    CGColorSpaceRelease(cs);printf("DARWIN_PIXEL_PARITY PASS fixtures=%u\n",checks);return 0;
}
