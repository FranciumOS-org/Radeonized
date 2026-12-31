/* vtdec - read-only hardware-required VideoToolbox decode probe.
 *
 * Encodes a short synthetic stream with a SOFTWARE VTCompressionSession, then
 * asks a hardware-REQUIRED VTDecompressionSession to decode it and checks the
 * decoded frames (count, dimensions, luma mean, checksum).  It never writes
 * hardware registers or opens the VCN engine directly; it only exercises the
 * public VideoToolbox API so a boot with -rbgpuvcnstat can be compared before
 * and after.
 */
#import <Foundation/Foundation.h>
#import <VideoToolbox/VideoToolbox.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct {
    int expected_w, expected_h;
    int frames;
    int status_failures;
    int size_mismatch;
    OSStatus last_status;
    double luma_sum;
    long luma_count;
    uint64_t checksum;
} DecStats;

static double buffer_luma(CVPixelBufferRef pb, int *w, int *h, uint32_t *fmt,
                          uint64_t *checksum, double *sum_out, long *count_out)
{
    *w = (int)CVPixelBufferGetWidth(pb);
    *h = (int)CVPixelBufferGetHeight(pb);
    *fmt = CVPixelBufferGetPixelFormatType(pb);
    double sum = 0;
    long n = 0;
    uint64_t cs = 0;
    CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    if (CVPixelBufferIsPlanar(pb)) {
        size_t bpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
        uint8_t *base = CVPixelBufferGetBaseAddressOfPlane(pb, 0);
        if (base) {
            for (int y = 0; y < *h; y++) {
                uint8_t *row = base + y * bpr;
                for (int x = 0; x < *w; x++) {
                    sum += row[x];
                    cs += row[x];
                    n++;
                }
            }
        }
    } else {
        size_t bpr = CVPixelBufferGetBytesPerRow(pb);
        uint8_t *base = CVPixelBufferGetBaseAddress(pb);
        if (base) {
            for (int y = 0; y < *h; y++) {
                uint8_t *row = base + y * bpr;
                for (int x = 0; x < *w; x++) {
                    uint8_t *p = row + x * 4;
                    int v;
                    if (*fmt == kCVPixelFormatType_32BGRA)
                        v = (p[0] + p[1] + p[2]) / 3;
                    else
                        v = (p[0] + p[1] + p[2]) / 3;
                    sum += v;
                    cs += v;
                    n++;
                }
            }
        }
    }
    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    if (sum_out) *sum_out = sum;
    if (count_out) *count_out = n;
    if (checksum) *checksum = cs;
    return n ? sum / n : 0;
}

static CVPixelBufferRef make_source_frame(int w, int h, int idx)
{
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    CFDictionaryRef io = CFDictionaryCreate(
        kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCVPixelBufferIOSurfacePropertiesKey, io);
    CFRelease(io);
    CVPixelBufferRef pb = NULL;
    CVReturn r = CVPixelBufferCreate(
        kCFAllocatorDefault, (size_t)w, (size_t)h,
        kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
        attrs, &pb);
    CFRelease(attrs);
    if (r != kCVReturnSuccess || !pb) return NULL;

    CVPixelBufferLockBaseAddress(pb, 0);
    size_t ybpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
    uint8_t *ybase = CVPixelBufferGetBaseAddressOfPlane(pb, 0);
    int base = 40 + idx * 14;
    for (int y = 0; y < h; y++) {
        uint8_t *row = ybase + y * ybpr;
        for (int x = 0; x < w; x++) {
            int v = base + (x * 150) / w;
            if (v > 235) v = 235;
            row[x] = (uint8_t)v;
        }
    }
    if (CVPixelBufferGetPlaneCount(pb) > 1) {
        size_t ubpr = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
        uint8_t *ubase = CVPixelBufferGetBaseAddressOfPlane(pb, 1);
        size_t uh = CVPixelBufferGetHeightOfPlane(pb, 1);
        size_t uw = CVPixelBufferGetWidthOfPlane(pb, 1);
        for (size_t y = 0; y < uh; y++)
            memset(ubase + y * ubpr, 128, uw * 2 * sizeof(uint8_t));
    }
    CVPixelBufferUnlockBaseAddress(pb, 0);
    return pb;
}

static void enc_cb(void *refcon, void *source_refcon, OSStatus status,
                   VTEncodeInfoFlags flags, CMSampleBufferRef sb)
{
    (void)source_refcon;
    (void)flags;
    CFMutableArrayRef arr = (CFMutableArrayRef)refcon;
    if (status != noErr || !sb) return;
    CFArrayAppendValue(arr, sb);
}

static void dec_cb(void *refcon, void *source_refcon, OSStatus status,
                   VTDecodeInfoFlags flags, CVImageBufferRef imageBuffer,
                   CMTime pts, CMTime duration)
{
    (void)source_refcon;
    (void)flags;
    (void)pts;
    (void)duration;
    DecStats *st = (DecStats *)refcon;
    if (status != noErr || !imageBuffer) {
        st->status_failures++;
        st->last_status = status;
        fprintf(stderr, "  frame error: status %d\n", (int)status);
        return;
    }
    int w = 0, h = 0;
    uint32_t fmt = 0;
    uint64_t cs = 0;
    double sum = 0;
    long count = 0;
    double mean = buffer_luma((CVPixelBufferRef)imageBuffer, &w, &h, &fmt,
                              &cs, &sum, &count);
    printf("  decoded frame %d: %dx%d fmt '%c%c%c%c' luma %.2f checksum 0x%llx\n",
           st->frames, w, h,
           (char)(fmt >> 24), (char)(fmt >> 16), (char)(fmt >> 8), (char)fmt,
           mean, (unsigned long long)cs);
    if (w != st->expected_w || h != st->expected_h) st->size_mismatch = 1;
    st->luma_sum += sum;
    st->luma_count += count;
    st->checksum += cs;
    st->frames++;
}

static int run_codec(const char *name, CMVideoCodecType codec,
                     int w, int h, int nframes, int verbose)
{
    (void)verbose;
    printf("\nvtdec: %s %dx%d, %d synthetic frame(s) via software encode\n",
           name, w, h, nframes);

    CVPixelBufferRef *src = calloc((size_t)nframes, sizeof(*src));
    double *src_luma = calloc((size_t)nframes, sizeof(*src_luma));
    if (!src || !src_luma) {
        fprintf(stderr, "vtdec: out of memory\n");
        free(src); free(src_luma);
        return 3;
    }
    for (int i = 0; i < nframes; i++) {
        src[i] = make_source_frame(w, h, i);
        if (!src[i]) {
            fprintf(stderr, "vtdec: source frame %d allocation failed\n", i);
            for (int j = 0; j < i; j++) CFRelease(src[j]);
            free(src); free(src_luma);
            return 3;
        }
        int lw = 0, lh = 0;
        uint32_t lfmt = 0;
        double sum = 0;
        long cnt = 0;
        src_luma[i] = buffer_luma(src[i], &lw, &lh, &lfmt, NULL, &sum, &cnt);
    }

    CFMutableArrayRef samples = CFArrayCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    const void *ek[1] = {
        kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder
    };
    const void *ev[1] = { kCFBooleanFalse };
    CFDictionaryRef espec = CFDictionaryCreate(
        kCFAllocatorDefault, ek, ev, 1, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    VTCompressionSessionRef enc = NULL;
    OSStatus e = VTCompressionSessionCreate(
        NULL, w, h, codec, espec, NULL, NULL, enc_cb, samples, &enc);
    CFRelease(espec);
    if (e != noErr || !enc) {
        printf("  encode session err: %d\n", (int)e);
        printf("  verdict: ENCODE_SESSION_FAILED (err %d)\n", (int)e);
        CFRelease(samples);
        for (int i = 0; i < nframes; i++) CFRelease(src[i]);
        free(src); free(src_luma);
        return 1;
    }
    VTSessionSetProperty(enc, kVTCompressionPropertyKey_RealTime, kCFBooleanFalse);
    VTSessionSetProperty(enc, kVTCompressionPropertyKey_AllowFrameReordering,
                         kCFBooleanFalse);
    int one = 1;
    CFNumberRef oneNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &one);
    VTSessionSetProperty(enc, kVTCompressionPropertyKey_MaxKeyFrameInterval, oneNum);
    CFRelease(oneNum);
    if (codec == kCMVideoCodecType_H264)
        VTSessionSetProperty(enc, kVTCompressionPropertyKey_ProfileLevel,
                             kVTProfileLevel_H264_Baseline_AutoLevel);
    else if (codec == kCMVideoCodecType_HEVC)
        VTSessionSetProperty(enc, kVTCompressionPropertyKey_ProfileLevel,
                             kVTProfileLevel_HEVC_Main_AutoLevel);

    OSStatus encErr = noErr;
    for (int i = 0; i < nframes; i++) {
        CMTime pts = CMTimeMake(i, 30);
        CMTime dur = CMTimeMake(1, 30);
        OSStatus r = VTCompressionSessionEncodeFrame(
            enc, src[i], pts, dur, NULL, NULL, NULL);
        if (r != noErr) { encErr = r; break; }
    }
    VTCompressionSessionCompleteFrames(enc, kCMTimeInvalid);
    VTCompressionSessionInvalidate(enc);
    CFRelease(enc);

    long encoded = (long)CFArrayGetCount(samples);
    printf("  encode: err %d, frames %ld\n", (int)encErr, encoded);
    if (encErr != noErr) {
        printf("  verdict: ENCODE_FAILED (err %d)\n", (int)encErr);
        CFRelease(samples);
        for (int i = 0; i < nframes; i++) CFRelease(src[i]);
        free(src); free(src_luma);
        return 1;
    }
    if (encoded == 0) {
        printf("  verdict: ENCODE_NO_FRAMES\n");
        CFRelease(samples);
        for (int i = 0; i < nframes; i++) CFRelease(src[i]);
        free(src); free(src_luma);
        return 1;
    }

    CMSampleBufferRef first = (CMSampleBufferRef)CFArrayGetValueAtIndex(samples, 0);
    CMVideoFormatDescriptionRef fmt = CMSampleBufferGetFormatDescription(first);
    if (!fmt) {
        printf("  format description missing\n");
        printf("  verdict: NO_FORMAT_DESCRIPTION\n");
        CFRelease(samples);
        for (int i = 0; i < nframes; i++) CFRelease(src[i]);
        free(src); free(src_luma);
        return 1;
    }
    CMVideoDimensions dim = CMVideoFormatDescriptionGetDimensions(fmt);
    printf("  encoded stream: %dx%d codec '%c%c%c%c'\n",
           (int)dim.width, (int)dim.height,
           (char)(codec >> 24), (char)(codec >> 16),
           (char)(codec >> 8), (char)codec);

    const void *dk[1] = {
        kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder
    };
    const void *dv[1] = { kCFBooleanTrue };
    CFDictionaryRef dspec = CFDictionaryCreate(
        kCFAllocatorDefault, dk, dv, 1, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    DecStats st;
    memset(&st, 0, sizeof st);
    st.expected_w = w;
    st.expected_h = h;
    st.last_status = noErr;
    VTDecompressionOutputCallbackRecord rec;
    rec.decompressionOutputCallback = dec_cb;
    rec.decompressionOutputRefCon = &st;
    VTDecompressionSessionRef dec = NULL;
    OSStatus de = VTDecompressionSessionCreate(
        NULL, fmt, dspec, NULL, &rec, &dec);
    CFRelease(dspec);
    printf("  decode session err (hardware-required): %d\n", (int)de);

    double srcMean = 0;
    for (int i = 0; i < nframes; i++) srcMean += src_luma[i];
    srcMean /= nframes;
    printf("  source: %d frame(s), luma mean %.2f\n", nframes, srcMean);

    if (de != noErr || !dec) {
        printf("  frames decoded: 0\n");
        printf("  pixel checksum: 0x0\n");
        printf("  verdict: SESSION_FAILED (err %d)\n", (int)de);
        CFRelease(samples);
        for (int i = 0; i < nframes; i++) CFRelease(src[i]);
        free(src); free(src_luma);
        return 1;
    }

    OSStatus decErr = noErr;
    for (CFIndex i = 0; i < CFArrayGetCount(samples); i++) {
        CMSampleBufferRef sb = (CMSampleBufferRef)CFArrayGetValueAtIndex(samples, i);
        OSStatus r = VTDecompressionSessionDecodeFrame(dec, sb, 0, NULL, NULL);
        if (r != noErr) { decErr = r; fprintf(stderr, "  decode submit err %d\n", (int)r); }
    }
    OSStatus waitErr = VTDecompressionSessionWaitForAsynchronousFrames(dec);
    VTDecompressionSessionInvalidate(dec);
    CFRelease(dec);

    double decMean = st.luma_count ? st.luma_sum / st.luma_count : 0;
    double delta = fabs(decMean - srcMean);
    printf("  decode submit err: %d, wait err: %d, callback status failures: %d\n",
           (int)decErr, (int)waitErr, st.status_failures);
    printf("  frames decoded: %d / %d\n", st.frames, nframes);
    printf("  pixel checksum: 0x%llx\n", (unsigned long long)st.checksum);
    printf("  decoded luma mean: %.2f (delta %.2f)\n", decMean, delta);

    int ok = (st.frames == nframes) && !st.size_mismatch &&
             !st.status_failures && decErr == noErr && waitErr == noErr &&
             delta <= 6.0;
    if (st.frames == 0) {
        printf("  verdict: NO_FRAMES (session created, no decoded output)\n");
    } else if (!ok) {
        printf("  verdict: MISMATCH (frames %d/%d, size_mismatch %d, "
               "callback_failures %d, luma delta %.2f)\n",
               st.frames, nframes, st.size_mismatch, st.status_failures, delta);
    } else {
        printf("  verdict: OK (hardware-required session decoded %d frames, "
               "dimensions and luma match source)\n", st.frames);
    }

    CFRelease(samples);
    for (int i = 0; i < nframes; i++) CFRelease(src[i]);
    free(src); free(src_luma);
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    int w = 320, h = 240, nframes = 3;
    const char *which = "both";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--codec") && i + 1 < argc) {
            which = argv[++i];
        } else if (!strcmp(argv[i], "--size") && i + 2 < argc) {
            w = atoi(argv[++i]);
            h = atoi(argv[++i]);
            if (w < 16 || h < 16 || w > 4096 || h > 4096) {
                fprintf(stderr, "vtdec: bad size %dx%d\n", w, h);
                return 2;
            }
        } else if (!strcmp(argv[i], "--frames") && i + 1 < argc) {
            nframes = atoi(argv[++i]);
            if (nframes < 1 || nframes > 60) {
                fprintf(stderr, "vtdec: bad frame count\n");
                return 2;
            }
        } else {
            fprintf(stderr,
                    "usage: %s [--codec h264|hevc|both] [--size W H] [--frames N]\n"
                    "  Read-only VideoToolbox probe: software-encodes synthetic\n"
                    "  frames, then decodes them with a hardware-required\n"
                    "  VTDecompressionSession.  Prints session err, frames,\n"
                    "  checksum and verdict.  Default 320x240, 3 frames, both.\n",
                    argv[0]);
            return 2;
        }
    }

    int rc = 0;
    if (!strcmp(which, "h264") || !strcmp(which, "both"))
        rc |= run_codec("H.264", kCMVideoCodecType_H264, w, h, nframes, 1);
    if (!strcmp(which, "hevc") || !strcmp(which, "both"))
        rc |= run_codec("HEVC", kCMVideoCodecType_HEVC, w, h, nframes, 1);
    if (!strcmp(which, "h264") || !strcmp(which, "hevc") || !strcmp(which, "both"))
        return rc;
    fprintf(stderr, "vtdec: unknown codec '%s'\n", which);
    return 2;
}
