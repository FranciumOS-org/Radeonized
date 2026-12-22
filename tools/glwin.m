/* glwin: does OpenGL reach the screen? Four windows, one after another, each
 * red for a second then solid green for 3 s. Judge by eye: a window capture
 * needs Screen Recording permission.
 * cc -fobjc-arc tools/glwin.m -framework Cocoa -framework OpenGL \
 *    -framework QuartzCore -Wno-deprecated-declarations -o build/out/glwin
 * Stops itself after 25 s. */
#import <Cocoa/Cocoa.h>
#import <OpenGL/gl.h>
#import <QuartzCore/QuartzCore.h>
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

int main(void) {
    @autoreleasepool {
        alarm(25);
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        NSOpenGLPixelFormatAttribute a[] = {
            NSOpenGLPFAAccelerated, NSOpenGLPFADoubleBuffer, NSOpenGLPFAColorSize, 24, 0};
        const char *names[] = {"NSOpenGLContext", "NSOpenGL layered",
                               "CAOpenGLLayer", "NSOpenGL translucent"};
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
            [w makeKeyAndOrderFront:nil];
            [NSApp activateIgnoringOtherApps:YES];
            pump(0.3);
            if (v != 2) {
                NSOpenGLPixelFormat *pf = [[NSOpenGLPixelFormat alloc] initWithAttributes:a];
                gl = [[NSOpenGLContext alloc] initWithFormat:pf shareContext:nil];
                gl.view = view;
            }
            for (frame = 0; frame < 90; frame++) {
                if (gl) { [gl makeCurrentContext]; [gl update]; paint(); [gl flushBuffer]; }
                else [layer setNeedsDisplay];
                pump(0.016);
            }
            printf("%d of 4: %s — should be solid GREEN now\n", v + 1, names[v]);
            fflush(stdout);
            pump(3.0);
            [gl clearDrawable];
            [w close];
        }
    }
    return 0;
}
