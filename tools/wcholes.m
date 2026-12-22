/* wcholes.m - 3bnd-go: do CPU writes to write-combined shared memory reach the
 * GPU whole? Fill a WC buffer, let the GPU blit it to a cached one, compare in
 * 64-byte lines. Each case isolates one way a line could be missing.
 *
 *   clang -fobjc-arc -O2 -framework Foundation -framework Metal \
 *         tools/wcholes.m -o build/out/wcholes && build/out/wcholes [rounds]
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <pthread.h>
#include <stdatomic.h>
#include <immintrin.h>

#define LEN 65536u
#define BIG (1u << 20)

/* Push every dirty line out of the CPU caches by writing more than they hold. */
static void thrash(void) {
    static volatile char *t;
    if (!t) t = malloc(96u << 20);
    for (size_t i = 0; i < (96u << 20); i += 64) t[i]++;
}

/* Cases e/f: a fresh WC allocation may still have dirty zero lines in cache
 * from whoever zeroed it; written back, they erase what was stored since. */
static void stale(id<MTLDevice> dev, id<MTLCommandQueue> q, int rounds, int recycle) {
    MTLResourceOptions wc = MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined;
    id<MTLBuffer> out = [dev newBufferWithLength:BIG options:MTLResourceStorageModeShared];
    NSMutableArray *keep = [NSMutableArray array];
    unsigned long bad_rounds = 0, bad_lines = 0, zero_lines = 0, errs = 0;
    for (int r = 0; r < rounds; r++) @autoreleasepool {
        if (recycle) @autoreleasepool {
            id<MTLBuffer> d = [dev newBufferWithLength:BIG options:MTLResourceStorageModeShared];
            memset(d.contents, 0, BIG);
        }
        id<MTLBuffer> src = [dev newBufferWithLength:BIG options:wc];
        if (!recycle) [keep addObject:src];
        uint32_t *p = src.contents, tag = (uint32_t)(r + 1) * 0x40000u;
        for (uint32_t i = 0; i < BIG / 4; i++) p[i] = tag + i;
        _mm_sfence();
        thrash();
        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
        [b copyFromBuffer:src sourceOffset:0 toBuffer:out destinationOffset:0 size:BIG];
        [b endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        if (cb.status != MTLCommandBufferStatusCompleted) { errs++; continue; }
        const uint32_t *o = out.contents;
        unsigned long n = 0;
        for (uint32_t l = 0; l < BIG / 64; l++)
            for (uint32_t i = l * 16; i < l * 16 + 16; i++)
                if (o[i] != tag + i) { n++; zero_lines += o[i] == 0; break; }
        bad_lines += n;
        bad_rounds += n != 0;
    }
    printf("%-36s bad rounds %lu/%d  bad lines %lu (zero %lu)  gpu errors %lu\n",
           recycle ? "pages just zeroed cached, then WC" : "fresh WC pages, cache flushed out",
           bad_rounds, rounds, bad_lines, zero_lines, errs);
    fflush(stdout);
}

static _Atomic uint32_t g_go, g_done;
static uint32_t *g_dst;          /* what the helper thread fills */
static int g_fence;

static void fill(uint32_t *p, uint32_t tag) {
    for (uint32_t i = 0; i < LEN / 4; i++) p[i] = tag + i;
}

static void *helper(void *a) {
    uint32_t seen = 0;
    for (;;) {
        uint32_t t;
        while ((t = atomic_load_explicit(&g_go, memory_order_acquire)) == seen) _mm_pause();
        seen = t;
        fill(g_dst, t * 0x10000u);
        if (g_fence) _mm_sfence();
        atomic_store_explicit(&g_done, t, memory_order_release);   /* plain mov */
    }
    return a;
}

int main(int argc, char **argv) {
    @autoreleasepool {
        int rounds = argc > 1 ? atoi(argv[1]) : 2000;
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        id<MTLCommandQueue> q = [dev newCommandQueue];
        MTLResourceOptions wc = MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined;
        id<MTLBuffer> out = [dev newBufferWithLength:LEN options:MTLResourceStorageModeShared];
        id<MTLBuffer> kept = [dev newBufferWithLength:LEN options:wc];
        pthread_t th;
        pthread_create(&th, NULL, helper, NULL);
        stale(dev, q, 200, 0);
        stale(dev, q, 200, 1);
        static const char *name[] = {
            "same thread, one buffer", "same thread, new buffer each round",
            "other thread writes, no sfence", "other thread writes, sfence" };
        uint32_t ticket = 0;
        for (int c = 0; c < 4; c++) {
            unsigned long bad_rounds = 0, bad_lines = 0, errs = 0;
            for (int r = 0; r < rounds; r++) @autoreleasepool {
                id<MTLBuffer> src = (c == 1) ? [dev newBufferWithLength:LEN options:wc] : kept;
                uint32_t t = ++ticket;
                if (c < 2) {
                    fill(src.contents, t * 0x10000u);
                } else {
                    g_dst = src.contents;
                    g_fence = (c == 3);
                    atomic_store_explicit(&g_go, t, memory_order_release);
                    while (atomic_load_explicit(&g_done, memory_order_acquire) != t) _mm_pause();
                }
                id<MTLCommandBuffer> cb = [q commandBuffer];
                id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
                [b copyFromBuffer:src sourceOffset:0 toBuffer:out destinationOffset:0 size:LEN];
                [b endEncoding];
                [cb commit];
                [cb waitUntilCompleted];
                if (cb.status != MTLCommandBufferStatusCompleted) { errs++; continue; }
                const uint32_t *o = out.contents;
                unsigned long n = 0;
                for (uint32_t l = 0; l < LEN / 64; l++)
                    for (uint32_t i = l * 16; i < l * 16 + 16; i++)
                        if (o[i] != t * 0x10000u + i) { n++; break; }
                bad_lines += n;
                bad_rounds += n != 0;
            }
            printf("%-36s bad rounds %lu/%d  bad lines %lu  gpu errors %lu\n",
                   name[c], bad_rounds, rounds, bad_lines, errs);
            fflush(stdout);
        }
    }
    return 0;
}
