/* SPDX-License-Identifier: MIT */
/* 3bnd-bz: msipattern, a 1:1 device-pixel pattern on the first external display.
 *
 *   msipattern
 *
 * Covers the first non-built-in NSScreen with a borderless window. The image is the
 * screen's size in DEVICE pixels (convertRectToBacking), one image pixel per device pixel:
 *     R = x & 0xff
 *     G = y & 0xff
 *     B = ((x >> 8) & 0xf) | (((y >> 8) & 0xf) << 4)
 *     A = 255
 * x and y run from the top-left, so a camera or a capture of the screen can read the exact
 * coordinate of any pixel: R and G are the low 8 bits, B holds the high 4 bits of each.
 *
 * Colour: the image is tagged with the device RGB space (no sRGB or calibrated conversion
 * in this program). The compositor still maps device RGB to the display's own profile;
 * that step is macOS's, and the pattern is meant to show what the display receives.
 *
 * Stays up until Ctrl-C. Exit 1 when no external display is attached.
 */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <CoreGraphics/CoreGraphics.h>
#include <stdio.h>
#include <stdlib.h>

static NSScreen *externalScreen(void)
{
    for (NSScreen *s in [NSScreen screens]) {
        NSNumber *num = s.deviceDescription[@"NSScreenNumber"];
        if (!num)
            continue;
        if (!CGDisplayIsBuiltin((CGDirectDisplayID)num.unsignedIntValue))
            return s;
    }
    return nil;
}

/* The pattern, one 32-bit pixel per device pixel, copied into a CGImage. */
static CGImageRef makePattern(size_t w, size_t h)
{
    uint8_t *px = malloc(w * h * 4u);
    if (!px)
        return NULL;
    for (size_t y = 0; y < h; y++) {
        for (size_t x = 0; x < w; x++) {
            uint8_t *p = px + (y * w + x) * 4u;
            p[0] = (uint8_t)(x & 0xffu);
            p[1] = (uint8_t)(y & 0xffu);
            p[2] = (uint8_t)(((x >> 8) & 0xfu) | (((y >> 8) & 0xfu) << 4));
            p[3] = 255u;
        }
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(px, w, h, 8, w * 4u, cs,
                                             (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGImageRef img = ctx ? CGBitmapContextCreateImage(ctx) : NULL;
    if (ctx)
        CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    free(px);
    return img;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSScreen *scr = externalScreen();
        if (!scr) {
            fprintf(stderr, "msipattern: no external display is attached\n");
            return 1;
        }
        NSRect frame = scr.frame;
        NSRect dev = [scr convertRectToBacking:frame];
        size_t pw = (size_t)llround(dev.size.width);
        size_t ph = (size_t)llround(dev.size.height);
        CGImageRef img = makePattern(pw, ph);
        if (!img) {
            fprintf(stderr, "msipattern: cannot build the %zux%zu pattern\n", pw, ph);
            return 1;
        }
        printf("msipattern: screen %.0fx%.0f points = %zux%zu device pixels, scale %.2f; "
               "Ctrl-C to stop\n",
               frame.size.width, frame.size.height, pw, ph, scr.backingScaleFactor);
        fflush(stdout);

        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];

        NSWindow *win = [[NSWindow alloc] initWithContentRect:frame
                                                    styleMask:NSWindowStyleMaskBorderless
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO
                                                       screen:scr];
        win.level = NSScreenSaverWindowLevel;
        win.opaque = YES;
        win.hasShadow = NO;
        win.backgroundColor = [NSColor blackColor];
        win.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                                 NSWindowCollectionBehaviorStationary;

        NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, frame.size.width,
                                                                frame.size.height)];
        view.wantsLayer = YES;
        CALayer *layer = view.layer;
        layer.contents = (__bridge id)img;
        layer.contentsGravity = kCAGravityResize;
        layer.contentsScale = scr.backingScaleFactor;
        layer.magnificationFilter = kCAFilterNearest;
        layer.minificationFilter = kCAFilterNearest;
        layer.edgeAntialiasingMask = 0;
        win.contentView = view;
        [win setFrame:frame display:YES];
        [win orderFrontRegardless];
        CGImageRelease(img);

        [app run];
    }
    return 0;
}
