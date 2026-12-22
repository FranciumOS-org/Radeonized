/* ibwhere.m - 3bnd-go: where do Metal's PM4 command buffers live, and are they
 * write-combined? Encodes a recognisable dispatch, finds its packet in our own
 * address space and times reads of that region (WC reads are very slow).
 *   clang -fobjc-arc -framework Foundation -framework Metal tools/ibwhere.m -o build/out/ibwhere */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/mach_time.h>

static double mbps(const void *p, size_t len) {
    static uint64_t sink[8192];
    mach_timebase_info_data_t tb; mach_timebase_info(&tb);
    if (len > sizeof(sink)) len = sizeof(sink);
    uint64_t t0 = mach_absolute_time();
    for (int i = 0; i < 16; i++) { memcpy(sink, p, len); __asm__ volatile("" ::: "memory"); }
    double ns = (double)(mach_absolute_time() - t0) * tb.numer / tb.denom;
    return 16.0 * (double)len / ns * 1000.0;
}

int main(void) {
    @autoreleasepool {
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        id<MTLLibrary> lib = [dev newLibraryWithSource:
            @"kernel void k(device uint *o [[buffer(0)]]) { o[0] = 1; }" options:nil error:nil];
        id<MTLComputePipelineState> ps =
            [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"k"] error:nil];
        id<MTLBuffer> out = [dev newBufferWithLength:4096 options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> cb = [[dev newCommandQueue] commandBuffer];
        id<MTLComputeCommandEncoder> e = [cb computeCommandEncoder];
        [e setComputePipelineState:ps];
        [e setBuffer:out offset:0 atIndex:0];
        [e dispatchThreadgroups:MTLSizeMake(0x1234, 5, 7) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)];
        [e endEncoding];

        mach_vm_address_t a = 0; mach_vm_size_t sz = 0;
        natural_t depth = 0; int hits = 0;
        char *ref = malloc(1 << 20); memset(ref, 1, 1 << 20);
        printf("reference cached heap: %.0f MB/s\n", mbps(ref, 1 << 16));
        uint32_t *tmp = malloc(1 << 20);
        for (;;) {
            struct vm_region_submap_info_64 info; mach_msg_type_number_t n = VM_REGION_SUBMAP_INFO_COUNT_64;
            if (mach_vm_region_recurse(mach_task_self(), &a, &sz, &depth, (vm_region_recurse_info_t)&info, &n)) break;
            if (info.is_submap) { depth++; continue; }
            if ((info.protection & VM_PROT_READ) && sz <= (64u << 20) && a != (mach_vm_address_t)tmp) {
                for (mach_vm_size_t o = 0; o < sz; o += (1 << 20)) {
                    mach_vm_size_t want = sz - o < (1 << 20) ? sz - o : (1 << 20), got = 0;
                    if (mach_vm_read_overwrite(mach_task_self(), a + o, want, (mach_vm_address_t)tmp, &got)) break;
                    for (mach_vm_size_t i = 1; i + 3 < got / 4; i++) {
                        if (tmp[i] == 0x1234 && tmp[i+1] == 5 && tmp[i+2] == 7 &&
                            (tmp[i-1] & 0xffffff00u) == 0xc0031500u) {
                            mach_vm_address_t at = a + o + i * 4;
                            printf("packet %08x at %#llx  region %#llx+%#llx tag %u share %u  read %.0f MB/s\n",
                                   tmp[i-1], at, a, sz, info.user_tag, info.share_mode,
                                   mbps((void *)(at & ~0xfffULL), 0x1000));
                            hits++;
                        }
                    }
                    memset(tmp, 0, got);
                }
            }
            a += sz;
        }
        printf("hits: %d\n", hits);
    }
    return 0;
}
