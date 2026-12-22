#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>
#include <stdlib.h>
#define MAXF 4000
typedef struct { double pt[MAXF], lat[MAXF], wait[MAXF]; int n, sub, zero; NSInteger hz; const char *name; CAMetalLayer *layer; NSLock *lk; } S;
static int cmp(const void*a,const void*b){double x=*(const double*)a,y=*(const double*)b;return x<y?-1:x>y;}
static void report(S *s){
  static double iv[MAXF]; int m=0; qsort(s->pt,s->n,sizeof(double),cmp);
  for(int i=1;i<s->n;i++) iv[m++]=(s->pt[i]-s->pt[i-1])*1000.0;
  if(m<2){printf("%-14s presented %d of %d (no timestamps: %d)\n",s->name,s->n,s->sub,s->zero);return;}
  double dur=s->pt[s->n-1]-s->pt[0], per=1000.0/s->hz; int miss=0; for(int i=0;i<m;i++) if(iv[i]>per*1.5) miss++;
  qsort(iv,m,sizeof(double),cmp);
  qsort(s->lat,s->n,sizeof(double),cmp); qsort(s->wait,s->sub,sizeof(double),cmp);
  printf("%-14s %3ld Hz: %.1f fps shown, interval ms p50 %.2f p95 %.2f p99 %.2f max %.1f | late frames %d/%d (%.1f%%) | submit->screen p50 %.1f ms | nextDrawable wait p95 %.1f ms | no-time %d\n",
    s->name,(long)s->hz,(s->n-1)/dur,iv[m/2],iv[m*95/100],iv[m*99/100],iv[m-1],miss,m,100.0*miss/m,s->lat[s->n/2],s->wait[s->sub*95/100],s->zero);
}
int main(int argc,char**argv){@autoreleasepool{
  [NSApplication sharedApplication]; [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
  id<MTLDevice> dev=MTLCreateSystemDefaultDevice(); id<MTLCommandQueue> q=[dev newCommandQueue];
  int only=argc>1?atoi(argv[1]):-1; double secs=argc>2?atof(argv[2]):4.0;
  static S st[4]; int ns=0; NSMutableArray *wins=[NSMutableArray array];
  NSArray<NSScreen*> *scr=[NSScreen screens];
  for(int i=0;i<(int)scr.count&&i<4;i++){ if(only>=0&&i!=only) continue; NSScreen*sc=scr[i];
    NSRect f=NSMakeRect(sc.frame.origin.x+80,sc.frame.origin.y+80,480,300);
    NSWindow*w=[[NSWindow alloc]initWithContentRect:f styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
    w.level=NSFloatingWindowLevel; NSView*v=[[NSView alloc]initWithFrame:NSMakeRect(0,0,480,300)];
    CAMetalLayer*l=[CAMetalLayer layer]; l.device=dev; l.pixelFormat=MTLPixelFormatBGRA8Unorm; l.drawableSize=CGSizeMake(480,300);
    v.layer=l; v.wantsLayer=YES; w.contentView=v; [w orderFrontRegardless]; [wins addObject:w];
    st[ns].layer=l; st[ns].hz=sc.maximumFramesPerSecond; st[ns].name=strdup(sc.localizedName.UTF8String); st[ns].lk=[NSLock new]; ns++; }
  dispatch_group_t g=dispatch_group_create();
  for(int k=0;k<ns;k++){ S*s=&st[k];
    dispatch_group_async(g,dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE,0),^{
      [NSThread sleepForTimeInterval:0.5]; double t0=CACurrentMediaTime();
      while(CACurrentMediaTime()-t0<secs && s->sub<MAXF){ @autoreleasepool{
        double a=CACurrentMediaTime(); id<CAMetalDrawable> d=[s->layer nextDrawable]; double b=CACurrentMediaTime();
        if(!d) continue;
        MTLRenderPassDescriptor*rp=[MTLRenderPassDescriptor renderPassDescriptor]; rp.colorAttachments[0].texture=d.texture;
        rp.colorAttachments[0].loadAction=MTLLoadActionClear; rp.colorAttachments[0].clearColor=MTLClearColorMake((s->sub%100)/100.0,0.3,0.5,1);
        id<MTLCommandBuffer> cb=[q commandBuffer]; [[cb renderCommandEncoderWithDescriptor:rp] endEncoding];
        double c=CACurrentMediaTime();
        [d addPresentedHandler:^(id<MTLDrawable> dd){ [s->lk lock]; if(dd.presentedTime>0){ if(s->n<MAXF){s->pt[s->n]=dd.presentedTime; s->lat[s->n]=(dd.presentedTime-c)*1000; s->n++;} } else s->zero++; [s->lk unlock]; }];
        [cb presentDrawable:d]; [cb commit]; s->wait[s->sub++]=(b-a)*1000; } }
    }); }
  dispatch_group_notify(g,dispatch_get_main_queue(),^{ dispatch_after(dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_SEC/3),dispatch_get_main_queue(),^{ for(int k=0;k<ns;k++) report(&st[k]); exit(0); }); });
  [NSApp run];
}}
