/* How fast can the CPU write a write-combined GPU buffer? (PAT check: PA6 must be WC.)
 * clang -arch x86_64 -O2 -fobjc-arc tools/wcspeed.m -framework Metal -framework Foundation -o build/out/wcspeed */
#import <Metal/Metal.h>
#include <mach/mach_time.h>
#include <stdlib.h>
#include <string.h>
int main(void) {
    @autoreleasepool {
        id<MTLDevice> d = MTLCreateSystemDefaultDevice();
        const size_t n = 4 << 20; void *src = malloc(n); memset(src, 7, n);
        mach_timebase_info_data_t tb; mach_timebase_info(&tb);
        struct { const char *name; MTLResourceOptions o; } T[] = {
            { "shared, cached",         MTLResourceStorageModeShared },
            { "shared, write-combined", MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined } };
        for (int t = 0; t < 2; t++) {
            id<MTLBuffer> b = [d newBufferWithLength:n options:T[t].o];
            memset(b.contents, 0, n);                       /* fault the pages in first */
            const int reps = t ? 4 : 64;
            uint64_t a = mach_absolute_time();
            for (int r = 0; r < reps; r++) memcpy(b.contents, src, n);
            __asm__ volatile("sfence");
            double s = (double)(mach_absolute_time() - a) * tb.numer / tb.denom / 1e9;
            printf("%-24s write %8.0f MB/s\n", T[t].name, reps * (n / 1048576.0) / s);
        }
    }
    return 0;
}
