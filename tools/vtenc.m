/*
 * vtenc - hardware encode on a named GPU (3bnd-hy).
 *
 * AppleGVA asks for an Intel encoder unless the session names a GPU, so
 * vtcaps never reaches the AMD path. This names the system default GPU.
 *
 *   vtenc            create the session only
 *   vtenc N          also encode N frames - first real VCN work, may hang
 *   vtenc N h264     one codec only (also: hevc)
 *
 * cc -fobjc-arc -arch x86_64 tools/vtenc.m -o build/out/vtenc \
 *    -framework Foundation -framework Metal -framework VideoToolbox \
 *    -framework CoreMedia -framework CoreVideo
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <VideoToolbox/VideoToolbox.h>
#include <string.h>
#include <strings.h>

static int g_out;
static size_t g_bytes;

static void done(void *a, void *b, OSStatus st, VTEncodeInfoFlags f,
                 CMSampleBufferRef s)
{
    if (st == noErr && s) {
        g_out++;
        g_bytes += CMSampleBufferGetTotalSampleSize(s);
    } else {
        printf("    frame callback err %d\n", (int)st);
    }
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        int frames = argc > 1 ? atoi(argv[1]) : 0, w = 1920, h = 1080;
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        uint64_t rid = dev.registryID;
        setvbuf(stdout, NULL, _IONBF, 0);
        printf("vtenc: %s registryID 0x%llx, %dx%d, %d frames\n",
               dev.name.UTF8String, rid, w, h, frames);

        struct { const char *n; CMVideoCodecType c; } codecs[] = {
            { "HEVC", kCMVideoCodecType_HEVC },
            { "H.264", kCMVideoCodecType_H264 },
        };
        for (int i = 0; i < 2; i++) {
            if (argc > 2 && strcasecmp(argv[2], i ? "h264" : "hevc"))
                continue;
            NSDictionary *spec = @{
                (id)kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder : @YES,
                (id)kVTVideoEncoderSpecification_RequiredEncoderGPURegistryID : @(rid),
                @"MetalRegistryID" : @(rid),   /* what AppleGVA reads */
            };
            VTCompressionSessionRef s = NULL;
            OSStatus e = VTCompressionSessionCreate(NULL, w, h, codecs[i].c,
                (__bridge CFDictionaryRef)spec, NULL, NULL, done, NULL, &s);
            printf("  %-6s create err %d\n", codecs[i].n, (int)e);
            if (e != noErr || !s) continue;

            g_out = 0; g_bytes = 0;
            for (int n = 0; n < frames; n++) {
                CVPixelBufferRef px = NULL;
                if (CVPixelBufferCreate(NULL, w, h,
                        kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
                        (__bridge CFDictionaryRef)@{ (id)kCVPixelBufferIOSurfacePropertiesKey : @{} },
                        &px) != kCVReturnSuccess)
                    break;
                CVPixelBufferLockBaseAddress(px, 0);
                for (size_t p = 0; p < 2; p++)
                    memset(CVPixelBufferGetBaseAddressOfPlane(px, p), p ? 128 : (n * 8) & 0xff,
                           CVPixelBufferGetBytesPerRowOfPlane(px, p) *
                           CVPixelBufferGetHeightOfPlane(px, p));
                CVPixelBufferUnlockBaseAddress(px, 0);
                OSStatus f = VTCompressionSessionEncodeFrame(s, px,
                    CMTimeMake(n, 30), kCMTimeInvalid, NULL, NULL, NULL);
                if (f != noErr) printf("    encode %d err %d\n", n, (int)f);
                CVPixelBufferRelease(px);
            }
            if (frames) {
                OSStatus c = VTCompressionSessionCompleteFrames(s, kCMTimeInvalid);
                printf("         complete err %d, %d/%d frames out, %zu bytes\n",
                       (int)c, g_out, frames, g_bytes);
            }
            VTCompressionSessionInvalidate(s);
            CFRelease(s);
        }
    }
    return 0;
}
