/* fbcursor: the hardware cursor's dials on RBAMDFramebuffer (3bnd-gj).
 *   fbcursor                 state and registers (no root)
 *   sudo fbcursor on|off
 *   sudo fbcursor now on|off     external pointer applied as it moves (3bnd-gp)
 *   sudo fbcursor ref KHZ | ttu0 VAL | ttu1 VAL
 * clang -fobjc-arc tools/fbcursor.m -framework Foundation -framework IOKit -o build/out/fbcursor */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
int main(int argc, char **argv) {
    @autoreleasepool {
        io_service_t s = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("RBAMDFramebuffer"));
        if (!s) { fprintf(stderr, "no RBAMDFramebuffer\n"); return 1; }
        if (argc > 2 && !strcmp(argv[1], "now")) {
            io_service_t p = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
            int on = !strcmp(argv[2], "on");
            kern_return_t r = p ? IORegistryEntrySetCFProperties(p, (__bridge CFTypeRef)@{ @"RBGPUCurNow" : @(on) }) : KERN_FAILURE;
            if (r != KERN_SUCCESS) { fprintf(stderr, "refused 0x%x (needs sudo and the route)\n", r); return 1; }
            printf("external pointer now: %s\n", on ? "on" : "off");
            return 0;
        }
        if (argc > 1) {
            NSString *key = nil; unsigned long v = 0;
            if (!strcmp(argv[1], "on")) { key = @"RBFBCursor"; v = 1; }
            else if (!strcmp(argv[1], "off")) { key = @"RBFBCursor"; v = 0; }
            else if (argc > 2) {
                v = strtoul(argv[2], NULL, 0);
                if (!strcmp(argv[1], "ref")) key = @"RBFBCurRefKHz";
                else if (!strcmp(argv[1], "ttu0")) key = @"RBFBCurTtu0";
                else if (!strcmp(argv[1], "ttu1")) key = @"RBFBCurTtu1";
            }
            if (!key) { fprintf(stderr, "usage: fbcursor [on|off|ref KHZ|ttu0 V|ttu1 V]\n"); return 2; }
            kern_return_t r = IORegistryEntrySetCFProperties(s, (__bridge CFTypeRef)@{ key : @((uint32_t)v) });
            if (r != KERN_SUCCESS) { fprintf(stderr, "refused 0x%x (needs sudo)\n", r); return 1; }
        }
        for (NSString *k in @[ @"RBFBCurState", @"RBFBCurWhy", @"RBFBCurPipe0", @"RBFBCurPipe1" ]) {
            id o = CFBridgingRelease(IORegistryEntryCreateCFProperty(s, (__bridge CFStringRef)k, NULL, 0));
            if (o) printf("%s: %s\n", k.UTF8String, [[o description] UTF8String]);
        }
        IOObjectRelease(s);
    }
    return 0;
}
