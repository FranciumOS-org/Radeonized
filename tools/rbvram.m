/* SPDX-License-Identifier: MIT */
/* 3bnd-bz: rbvram, a read-only VRAM dump through RembrandtGPUPeer (-rbgpudalpoke).
 *
 *   rbvram [--floor 0xBYTES] 0xOFFSET 0xLENGTH outfile
 *
 * OFFSET is a VRAM byte offset, LENGTH a byte count. Both are dword multiples (the
 * offset is also at least the read floor, and offset + length stays inside the 512 MB
 * carve-out). The read floor defaults to 16 MB. --floor 0xBYTES first sets the plugin's
 * RBVramFloor dial (3bnd-et; RAM only, clamped to 4..16 MB, reset by a reboot) and waits
 * until RBVramFloorEff shows the effective floor. Without --floor the tool assumes 16 MB
 * and refuses anything below it, whatever the plugin's dial holds. Example, one-off read
 * of the MSI buffer: rbvram --floor 0x700000 0x700000 0x1000 out.bin
 * The range is read in 64 KB requests. Each request is sent as RBVramRead, the tool waits
 * for the plugin's vram_seq to advance, checks vram_rc, vram_off and vram_len echo the
 * request, reads RBVramBlob, and checks its length before writing a byte. Any failure
 * stops the run, deletes the partial file, and exits 1 with the verdict named.
 *
 * The policy is the plugin's (src/common/rb_vramdump.h, included here so the packing and
 * the request size are the same code). The tool refuses a bad range before the first send,
 * so a bad argument writes nothing to the chip. The access is MM_INDEX only: no VRAM write.
 *
 * Needs root for IORegistryEntrySetCFProperties, as rbpoke does. The plugin must be armed
 * with -rbgpudalpoke, which itself needs -rbgpudalpipe (and the DIG2 route, rbgpudalenc=).
 *
 * Exit: 0 written; 1 the plugin refused or did not reply, or a write failed; 2 usage.
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "rb_vramdump.h"

#define POLL_US   20000       /* 20 ms between polls of RBGPUDiag */
#define POLL_MAX  10000000    /* 10 s: a full 64 KB request is 1024 chunks */

static const char *rcName(uint32_t rc)
{
    static const char *names[] = {
        "OK", "DISARMED (boot without -rbgpudalpoke, or -rbgpudalpipe not live)",
        "NOLOCK (no MM_INDEX lock: plugin predates 3bnd-bz)",
        "OFF_ALIGN (offset not dword aligned)", "OFF_LOW (offset below the RBVramFloor)",
        "LEN_ZERO", "LEN_ALIGN (length not a dword multiple)",
        "LEN_MAX (above 64 KB)", "RANGE (past the 512 MB carve-out)",
        "PUB (RBVramBlob did not publish)" };
    if (rc >= RB_VRAMDUMP_RD_BASE)
        return "READ (rb_dmubwsub_vram_read refused; see its code)";
    return (rc <= RB_VRAMDUMP_PUB) ? names[rc] : "unknown";
}

static NSDictionary *diagDict(io_service_t peer)
{
    CFTypeRef d = IORegistryEntryCreateCFProperty(peer, CFSTR("RBGPUDiag"),
                                                  kCFAllocatorDefault, 0);
    NSDictionary *out = nil;
    if (d && CFGetTypeID(d) == CFDictionaryGetTypeID())
        out = [(__bridge NSDictionary *)d copy];
    if (d) { CFRelease(d); }
    return out;
}

static unsigned long long keyValue(NSDictionary *dg, NSString *key, BOOL *present)
{
    NSNumber *v = dg[key];
    *present = (v != nil);
    return v ? [v unsignedLongLongValue] : 0ull;
}

/* Set the RBVramFloor dial, then poll RBVramFloorEff (published on the plugin's refresh
 * thread, so it can lag) until it shows the floor the dial clamps to. 0 = not set. */
static BOOL setFloor(io_service_t peer, unsigned long long dial, unsigned long long want)
{
    NSDictionary *set = @{ @"RBVramFloor": @(dial) };
    kern_return_t kr = IORegistryEntrySetCFProperties(peer, (__bridge CFTypeRef)set);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "rbvram: RBVramFloor set returned %#x (root needed?)\n", kr);
        return NO;
    }
    for (unsigned waited = 0; waited < POLL_MAX; waited += POLL_US) {
        CFTypeRef e = IORegistryEntryCreateCFProperty(peer, CFSTR("RBVramFloorEff"),
                                                      kCFAllocatorDefault, 0);
        if (e && CFGetTypeID(e) == CFNumberGetTypeID()) {
            unsigned long long got = 0;
            CFNumberGetValue((CFNumberRef)e, kCFNumberSInt64Type, &got);
            CFRelease(e);
            if (got == want)
                return YES;
        } else if (e) {
            CFRelease(e);
        }
        usleep(POLL_US);
    }
    fprintf(stderr, "rbvram: RBVramFloorEff did not reach %#llx within 10 s\n", want);
    return NO;
}

/* Send one RBVramRead, then poll until vram_seq advances. Returns the diag, or nil. */
static NSDictionary *sendAndWait(io_service_t peer, unsigned long long packed)
{
    NSDictionary *dg0 = diagDict(peer);
    BOOL p0 = NO;
    unsigned long long before = dg0 ? keyValue(dg0, @"vram_seq", &p0) : 0ull;
    NSDictionary *set = @{ @"RBVramRead": @(packed) };
    kern_return_t kr = IORegistryEntrySetCFProperties(peer, (__bridge CFTypeRef)set);
    for (unsigned waited = 0; waited < POLL_MAX; waited += POLL_US) {
        NSDictionary *dg = diagDict(peer);
        if (dg) {
            BOOL p = NO;
            unsigned long long s = keyValue(dg, @"vram_seq", &p);
            if (p && (!p0 || s != before))
                return dg;
        }
        usleep(POLL_US);
    }
    fprintf(stderr, "no reply from the plugin within 10 s (set returned %#x): not armed, "
                    "not root, or the plugin predates 3bnd-bz\n", kr);
    return nil;
}

/* Read RBVramBlob for the request that just completed. Length must be exactly `want`. */
static NSData *readBlob(io_service_t peer, uint32_t want)
{
    CFTypeRef b = IORegistryEntryCreateCFProperty(peer, CFSTR("RBVramBlob"),
                                                  kCFAllocatorDefault, 0);
    if (!b || CFGetTypeID(b) != CFDataGetTypeID()) {
        if (b) { CFRelease(b); }
        fprintf(stderr, "RBVramBlob absent or not data\n");
        return nil;
    }
    NSData *d = [(__bridge NSData *)b copy];
    CFRelease(b);
    if ([d length] != want) {
        fprintf(stderr, "RBVramBlob is %lu bytes, the request was %u\n",
                (unsigned long)[d length], want);
        return nil;
    }
    return d;
}

static int fail(FILE *f, const char *path, const char *why)
{
    if (f) { fclose(f); }
    if (path) { unlink(path); }
    fprintf(stderr, "rbvram: %s; partial file removed\n", why);
    return 1;
}

int main(int argc, char **argv)
{
    const char *usage = "usage: rbvram [--floor 0xBYTES] 0xOFFSET 0xLENGTH outfile\n";
    int a = 1;
    int haveFloor = 0;
    unsigned long long floorDial = 0;
    if (a < argc && strcmp(argv[a], "--floor") == 0) {
        char *ef = NULL;
        if (a + 1 >= argc || !argv[a + 1][0]) {
            fprintf(stderr, "%s", usage);
            return 2;
        }
        floorDial = strtoull(argv[a + 1], &ef, 0);
        if (*ef != '\0') {
            fprintf(stderr, "rbvram: --floor takes a number of bytes\n");
            return 2;
        }
        haveFloor = 1;
        a += 2;
    }
    if (argc - a != 3) {
        fprintf(stderr, "%s", usage);
        return 2;
    }
    /* The floor the plugin will use: the dial clamped to 4..16 MB (0 or garbage = 16 MB).
     * Without --floor this is the default, so the tool never assumes a lower floor. */
    const uint64_t floorEff = rb_vramdump_floor((uint64_t)floorDial);
    if (haveFloor && floorEff != floorDial)
        fprintf(stderr, "rbvram: --floor %#llx is clamped to %#llx\n", floorDial,
                (unsigned long long)floorEff);
    char *e1 = NULL, *e2 = NULL;
    unsigned long long off = strtoull(argv[a], &e1, 0);
    unsigned long long len = strtoull(argv[a + 1], &e2, 0);
    if (!argv[a][0] || *e1 != '\0' || !argv[a + 1][0] || *e2 != '\0') {
        fprintf(stderr, "rbvram: offset and length must be numbers\n");
        return 2;
    }
    if (off < floorEff) {
        fprintf(stderr, "rbvram: refused here: offset %#llx is below the read floor %#llx "
                        "(16 MB unless --floor lowers it; 4 MB at the least)\n",
                off, (unsigned long long)floorEff);
        return 2;
    }
    if (len > 0xffffffffULL) {
        fprintf(stderr, "rbvram: refused here: length %s is past 32 bits\n", argv[a + 1]);
        return 2;
    }
    /* Written so it cannot wrap: off is checked against the end first. */
    if (off >= RB_VRAMDUMP_VRAM_END || len > RB_VRAMDUMP_VRAM_END - off) {
        fprintf(stderr, "rbvram: refused here: offset + length is past the 512 MB carve-out\n");
        return 2;
    }
    /* The first request's verdict is the policy's (armed and lock are assumed here: the
     * plugin still decides). Shape errors are caught before anything is sent. */
    {
        uint32_t first = (len > RB_VRAMDUMP_REQ_MAX) ? RB_VRAMDUMP_REQ_MAX : (uint32_t)len;
        uint32_t v = rb_vramdump_plan(rb_vramdump_pack((uint64_t)off, first), 1, 1,
                                      floorEff, NULL, NULL);
        if (v != RB_VRAMDUMP_OK) {
            fprintf(stderr, "rbvram: refused here: %s\n", rcName(v));
            return 2;
        }
    }
    const char *outPath = argv[a + 2];

    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) {
        fprintf(stderr, "no RembrandtGPUPeer - is the accelerator armed?\n");
        return 1;
    }
    if (haveFloor && !setFloor(peer, floorDial, floorEff)) {
        IOObjectRelease(peer);
        return 1;
    }
    FILE *f = fopen(outPath, "wb");
    if (!f) {
        IOObjectRelease(peer);
        fprintf(stderr, "rbvram: cannot open %s for writing\n", outPath);
        return 1;
    }

    unsigned long long done = 0;
    unsigned requests = 0;
    while (done < len) {
        uint32_t reqLen = (len - done > RB_VRAMDUMP_REQ_MAX) ? RB_VRAMDUMP_REQ_MAX
                                                             : (uint32_t)(len - done);
        uint64_t reqOff = (uint64_t)off + done;
        NSDictionary *dg = sendAndWait(peer, rb_vramdump_pack(reqOff, reqLen));
        if (!dg) {
            IOObjectRelease(peer);
            return fail(f, outPath, "the plugin did not answer");
        }
        BOOL p = NO;
        uint32_t rc = (uint32_t)keyValue(dg, @"vram_rc", &p);
        if (!p) {
            IOObjectRelease(peer);
            return fail(f, outPath, "vram_rc absent (rule 14)");
        }
        if (rc != RB_VRAMDUMP_OK) {
            IOObjectRelease(peer);
            fprintf(stderr, "rbvram: request at %#llx (%u bytes) refused: %s (rc %u)\n",
                    (unsigned long long)reqOff, reqLen, rcName(rc), rc);
            return fail(f, outPath, "the plugin refused a request");
        }
        unsigned long long echoOff = keyValue(dg, @"vram_off", &p);
        unsigned long long echoLen = keyValue(dg, @"vram_len", &p);
        if (echoOff != reqOff || echoLen != reqLen) {
            IOObjectRelease(peer);
            fprintf(stderr, "rbvram: plugin echoed %#llx/%llu for request %#llx/%u\n",
                    echoOff, echoLen, (unsigned long long)reqOff, reqLen);
            return fail(f, outPath, "echo mismatch");
        }
        NSData *blob = readBlob(peer, reqLen);
        if (!blob) {
            IOObjectRelease(peer);
            return fail(f, outPath, "bad blob");
        }
        if (fwrite([blob bytes], 1, reqLen, f) != reqLen) {
            IOObjectRelease(peer);
            return fail(f, outPath, "short write to the output file");
        }
        done += reqLen;
        requests++;
    }
    IOObjectRelease(peer);
    if (fclose(f) != 0) {
        unlink(outPath);
        fprintf(stderr, "rbvram: close failed; partial file removed\n");
        return 1;
    }
    printf("rbvram: %llu bytes from VRAM %#llx to %s in %u requests\n",
           done, off, outPath, requests);
    return 0;
}
