/* mtlup: do read-only Metal textures hold what is uploaded? Sizes and settings
 * from Steam's splash (700x100, 700x440, BGRA, ShaderRead, managed). Each is
 * filled three ways, sampled by a compute kernel and compared exactly.
 * clang -fobjc-arc tools/mtlup.m -framework Metal -framework Foundation -o build/out/mtlup */
#import <Metal/Metal.h>

static void px(unsigned char *p, int x, int y) {
    p[0] = (unsigned char)((x >> 8) * 17 + (y >> 8) * 61 + 5);
    p[1] = (unsigned char)y; p[2] = (unsigned char)x; p[3] = 255;
}

int main(void) { @autoreleasepool {
    id<MTLDevice> d = MTLCreateSystemDefaultDevice();
    id<MTLCommandQueue> q = [d newCommandQueue];
    NSError *err = nil;
    id<MTLLibrary> lib = [d newLibraryWithSource:@"#include <metal_stdlib>\nusing namespace metal;\n"
        "kernel void rd(texture2d<float,access::read> s [[texture(0)]], device uchar4 *o [[buffer(0)]],"
        " uint2 g [[thread_position_in_grid]]) { float4 c = s.read(g);"
        " o[g.y * s.get_width() + g.x] = uchar4(round(c.bgra * 255.0)); }" options:nil error:&err];
    id<MTLComputePipelineState> ps = lib ? [d newComputePipelineStateWithFunction:[lib newFunctionWithName:@"rd"] error:&err] : nil;
    if (!ps) { printf("pipeline: %s\n", err.description.UTF8String); return 2; }
    static const int dim[][2] = {{64, 64}, {256, 100}, {512, 100}, {640, 100}, {698, 100}, {700, 100},
        {704, 100}, {700, 440}, {698, 438}, {704, 440}, {854, 480}, {1000, 1000}, {1024, 1024}};
    static const char *how[] = {"replaceRegion", "blit from buffer", "blit from texture"};
    int failed = 0;
    printf("%s\n", d.name.UTF8String);
    for (int m = getenv("MTLUP_SPLASH_FIRST") ? 3 : 0; m < 3; m++) {
        printf("%-20s", how[m]);
        for (unsigned i = 0; i < sizeof dim / sizeof dim[0]; i++) @autoreleasepool {
            int w = dim[i][0], h = dim[i][1];
            size_t row = (size_t)w * 4, len = row * h;
            unsigned char *src = malloc(len);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) px(src + y * row + x * 4, x, y);
            MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                width:w height:h mipmapped:NO];
            td.usage = MTLTextureUsageShaderRead;
            td.storageMode = MTLStorageModeManaged;
            id<MTLTexture> t = [d newTextureWithDescriptor:td];
            id<MTLCommandBuffer> cb = [q commandBuffer];
            if (m == 0) {
                [t replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:src bytesPerRow:row];
            } else {
                id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
                if (m == 1) {
                    id<MTLBuffer> buf = [d newBufferWithBytes:src length:len options:MTLResourceStorageModeShared];
                    [b copyFromBuffer:buf sourceOffset:0 sourceBytesPerRow:row sourceBytesPerImage:len
                           sourceSize:MTLSizeMake(w, h, 1) toTexture:t destinationSlice:0 destinationLevel:0
                    destinationOrigin:MTLOriginMake(0, 0, 0)];
                } else {
                    id<MTLTexture> s = [d newTextureWithDescriptor:td];
                    [s replaceRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0 withBytes:src bytesPerRow:row];
                    [b copyFromTexture:s toTexture:t];
                }
                [b endEncoding];
            }
            id<MTLBuffer> out = [d newBufferWithLength:len options:MTLResourceStorageModeShared];
            id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
            [c setComputePipelineState:ps];
            [c setTexture:t atIndex:0];
            [c setBuffer:out offset:0 atIndex:0];
            [c dispatchThreads:MTLSizeMake(w, h, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
            [c endEncoding];
            [cb commit];
            [cb waitUntilCompleted];
            const unsigned char *g = out.contents;
            int bad = 0;
            for (size_t k = 0; k < len; k += 4) if (memcmp(g + k, src + k, 4)) bad++;
            if (bad) { printf(" %dx%d:BAD(%d)", w, h, bad); failed++; }
            free(src);
        }
        printf("\n");
    }
    /* 3bnd-gi: what Steam's splash does: full blit of a 700x440 staging texture,
     * then a 700x100 one into row 113, then sample. Both blits from managed
     * textures filled by the CPU, in order, on one queue. */
    for (int wait = 1; wait >= 0; wait--) @autoreleasepool {
        int W = 700, H = 440, SH = 100, Y = 113;
        size_t row = (size_t)W * 4, len = row * H;
        unsigned char *src = malloc(len), *strip = malloc(row * SH), *want = malloc(len);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) px(src + y * row + x * 4, x, y);
        for (int y = 0; y < SH; y++) for (int x = 0; x < W; x++) px(strip + y * row + x * 4, x + 3, y + 900);
        memcpy(want, src, len);
        memcpy(want + Y * row, strip, row * SH);
        MTLTextureDescriptor *td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:W height:H mipmapped:NO];
        MTLTextureDescriptor *sd = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm width:W height:SH mipmapped:NO];
        td.usage = sd.usage = MTLTextureUsageShaderRead;
        td.storageMode = sd.storageMode = MTLStorageModeManaged;
        id<MTLTexture> dst = [d newTextureWithDescriptor:td], full = [d newTextureWithDescriptor:td], st = [d newTextureWithDescriptor:sd];
        [full replaceRegion:MTLRegionMake2D(0, 0, W, H) mipmapLevel:0 slice:0 withBytes:src bytesPerRow:row bytesPerImage:0];
        [st replaceRegion:MTLRegionMake2D(0, 0, W, SH) mipmapLevel:0 slice:0 withBytes:strip bytesPerRow:row bytesPerImage:0];
        id<MTLBuffer> out = [d newBufferWithLength:len options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> cb = nil;
        for (int k = 0; k < 2; k++) {
            cb = [q commandBuffer];
            id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
            if (!k) [b copyFromTexture:full toTexture:dst];
            else [b copyFromTexture:st sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0) sourceSize:MTLSizeMake(W, SH, 1)
                        toTexture:dst destinationSlice:0 destinationLevel:0 destinationOrigin:MTLOriginMake(0, Y, 0)];
            [b endEncoding];
            [cb commit];
            if (wait) [cb waitUntilCompleted];
        }
        cb = [q commandBuffer];
        id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
        [c setComputePipelineState:ps];
        [c setTexture:dst atIndex:0];
        [c setBuffer:out offset:0 atIndex:0];
        [c dispatchThreads:MTLSizeMake(W, H, 1) threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
        [c endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        const unsigned char *g = out.contents;
        int in = 0, outside = 0;
        for (size_t k = 0; k < len; k += 4) if (memcmp(g + k, want + k, 4)) {
            int y = (int)(k / row);
            if (y >= Y && y < Y + SH) in++; else outside++;
        }
        printf("splash blits, %-10s bad in strip %d, outside %d\n", wait ? "waiting" : "no wait", in, outside);
        if (in || outside) failed++;
        free(src); free(strip); free(want);
    }
    printf("%d failing cases\n", failed);
    return failed != 0;
} }
