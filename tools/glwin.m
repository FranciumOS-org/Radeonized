/* glwin: does OpenGL reach the screen? A plain green control window, then four
 * OpenGL ones, each red then held green. Each is read back from WindowServer.
 * cc -fobjc-arc tools/glwin.m -framework Cocoa -framework OpenGL \
 *    -framework QuartzCore -Wno-deprecated-declarations -o build/out/glwin
 * Stops itself after 25 s. */
#import <Cocoa/Cocoa.h>
#import <OpenGL/gl.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <unistd.h>

static int frame;
static void paint(void) {
    /* red while animating, green once held */
    if (frame < 60) glClearColor(1, 0, 0, 1); else glClearColor(0, 1, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

@interface Layer : CAOpenGLLayer @end
@implementation Layer
- (void)drawInCGLContext:(CGLContextObj)c pixelFormat:(CGLPixelFormatObj)p
            forLayerTime:(CFTimeInterval)t displayTime:(const CVTimeStamp *)ts {
    paint();
    [super drawInCGLContext:c pixelFormat:p forLayerTime:t displayTime:ts];
}
@end

static void pump(double s) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:s];
    while ([end timeIntervalSinceNow] > 0) {
        NSEvent *e = [NSApp nextEventMatchingMask:NSEventMaskAny
            untilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]
               inMode:NSDefaultRunLoopMode dequeue:YES];
        if (e) [NSApp sendEvent:e];
    }
}

/* The window as WindowServer holds it. A process may capture its own window
 * without Screen Recording permission; the call is gone from the SDK headers. */
static void look(NSWindow *w, const char *when) {
    CGImageRef (*cap)(CGRect, uint32_t, uint32_t, uint32_t) =
        dlsym(RTLD_DEFAULT, "CGWindowListCreateImage");
    CGImageRef img = cap ? cap(CGRectNull, 1u << 3, (uint32_t)w.windowNumber, 1u) : NULL;
    if (!img) { printf("    %-6s capture failed\n", when); return; }
    NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithCGImage:img];
    NSColor *c = [[r colorAtX:r.pixelsWide / 2 y:r.pixelsHigh * 3 / 4]
                  colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
    printf("    %-6s rgb=%.2f,%.2f,%.2f a=%.2f visible=%d\n", when, c.redComponent,
           c.greenComponent, c.blueComponent, c.alphaComponent,
           (w.occlusionState & NSWindowOcclusionStateVisible) != 0);
    CGImageRelease(img);
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        alarm(25);
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        NSOpenGLPixelFormatAttribute a[] = {
            NSOpenGLPFAAccelerated, NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
        const char *names[] = {"NSOpenGLContext", "NSOpenGL layered",
                               "CAOpenGLLayer", "NSOpenGL translucent"};
        NSWindow *ctl = [[NSWindow alloc] initWithContentRect:NSMakeRect(200, 200, 320, 240)
            styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
        ctl.releasedWhenClosed = NO;
        ctl.backgroundColor = NSColor.greenColor;
        ctl.level = NSFloatingWindowLevel;
        [ctl makeKeyAndOrderFront:nil];
        pump(1.0);
        printf("control, no OpenGL\n");
        look(ctl, "green:");
        [ctl close];
        for (int v = 0; v < 4; v++) {
            NSWindow *w = [[NSWindow alloc] initWithContentRect:NSMakeRect(200, 200, 320, 240)
                styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
            w.releasedWhenClosed = NO;
            w.title = @(names[v]);
            NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
            w.contentView = view;
            NSOpenGLContext *gl = nil;
            Layer *layer = nil;
            if (v == 2) {
                layer = [Layer layer];
                layer.asynchronous = NO;
                view.layer = layer; view.wantsLayer = YES;
            } else {
                view.wantsLayer = v != 0;
                if (v == 3) { w.opaque = NO; w.backgroundColor = NSColor.clearColor; }
            }
            w.level = NSFloatingWindowLevel;
            [w makeKeyAndOrderFront:nil];
            [NSApp activateIgnoringOtherApps:YES];
            pump(0.3);
            if (v != 2) {
                NSOpenGLPixelFormat *pf = [[NSOpenGLPixelFormat alloc] initWithAttributes:a];
                gl = [[NSOpenGLContext alloc] initWithFormat:pf shareContext:nil];
                gl.view = view;
            }
            printf("%d of 4: %s\n", v + 1, names[v]);
            for (frame = 0; frame < 90; frame++) {
                if (frame == 60) look(w, "red:");
                if (gl) { [gl makeCurrentContext]; [gl update]; paint(); [gl flushBuffer]; }
                else [layer setNeedsDisplay];
                pump(0.016);
            }
            pump(1.0);
            look(w, "green:");
            pump(1.5);
            [gl clearDrawable];
            [w close];
        }
    }
    return 0;
}
