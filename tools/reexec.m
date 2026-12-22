/* reexec: does a process that execs itself still get the Metal patch (3bnd-gi)?
 * The address is amdMtl_HWL_DetermineSwizzleMode on 26.7.3 (mtlcave/darwin25.h).
 * clang -arch x86_64 -fobjc-arc tools/reexec.m -framework Metal -framework Foundation -o build/out/reexec */
#import <Metal/Metal.h>
#include <mach-o/dyld.h>
#include <unistd.h>
static void show(const char *w) {
    for (uint32_t i = 0; i < _dyld_image_count(); i++)
        if (strstr(_dyld_get_image_name(i), "AMDRadeonX6000MTLDriver.bundle")) {
            const unsigned char *p = (const unsigned char *)(0x7ffb1121622dULL + _dyld_get_image_vmaddr_slide(i));
            printf("pid %d %s: first byte %02x (%s)\n", getpid(), w, p[0], p[0] == 0xe9 ? "patched" : "STOCK"); fflush(stdout); return; }
}
int main(int argc, char **argv) {
    @autoreleasepool {
        id<MTLDevice> d = MTLCreateSystemDefaultDevice();
        (void)d;
        show(argc > 1 ? "after re-exec" : "first image");
        if (argc == 1) { execl(argv[0], argv[0], "again", (char *)NULL); perror("execl"); }
    }
    return 0;
}
