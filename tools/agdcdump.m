// agdcdump (3bnd-ci): replays the two queries CoreDisplay's association builder
// makes, and decodes the reply per node against the registry IDs of every
// IOFramebuffer. User space only, no sudo, no entitlement beyond what the open
// asks for. Sends NOTHING except the calls listed here.
//
// Offsets are from the disassembly of IOPresentment `__text` in the dyld cache
// (macOS 26.7.3, 25G342), unslid base 0x7ff815986000:
//
//   ioPresentmentCreateAssociationMap  0x7ff815988726  (frame 0x25c8)
//   ioPresentmentFindGPUWrangler       0x7ff8159881a0  (the connection source)
//
// Connection (FindGPUWrangler, 0x7ff8159881a0..0x7ff815988232):
//   kr = IOMasterPort(MACH_PORT_NULL, &master)                  (0x7ff8159881c0)
//   m  = IOServiceMatching("AppleGPUWrangler")   16-byte C string at 0x7ff81599f4f8
//   IOServiceGetMatchingServices(master, m, &iter)              (0x7ff8159881e9)
//   IOIteratorIsValid(iter) must be 1                           (0x7ff8159881f8)
//   svc = IOIteratorNext(iter) - the FIRST entry only, no name test, no loop
//   IOServiceOpen(svc, mach_task_self_, type 0, &conn)          (0x7ff815988221)
//   conn is returned as the builder's connection (-0x2518)
//   IOServiceClose on the builder's failure path only (0x7ff8159889cc)
//
// The two queries (builder 0x7ff815988726), IOConnectCallMethod argument order
// is (conn, selector, scalarIn, scalarInCnt, structIn, structInSize,
//      scalarOut, scalarOutCnt, structOut, structOutSize*):
//
//   call 1  selector 0xa0000001 at 0x7ff8159887fc:
//     scalarIn=NULL, scalarInCnt=0           (edx, ecx zero)
//     structIn = structOut = buf1 (-0x140), 4 bytes = 0x47570002 at 0x7ff8159887cd
//     structInSize = 4 (r9d)
//     scalarOut = NULL, scalarOutCnt = NULL  ((%rsp), 0x8(%rsp) zeroed, 0x7ff8159887e9)
//     structOutSize* = &size1 (-0x60), holding 4 at 0x7ff8159887d8
//     gate: return must be 0, else the builder stops here (0x7ff81598880c)
//
//   call 2  selector 0xa0000002 at 0x7ff815988836:
//     buf2 (-0x2510) is bzero'd to 0x23bc bytes first (0x7ff8159887b6)
//     scalarIn=NULL, scalarInCnt=0
//     structIn = structOut = buf2, structInSize = 0x23bc (r9d at 0x7ff81598882a)
//     scalarOut = NULL, scalarOutCnt = NULL
//     structOutSize* = &size2 (-0x120), holding 0x23bc at 0x7ff8159887bb
//     gate: return 0 AND reply dword0 != 0 (0x7ff81598884c..0x7ff81598885c)
//
// Reply decode (builder stores, 3bnd-ch):
//   dword0          = device count N; the builder caps at 16
//   device k        = reply + 0x3c + 0x238*k   (0x3c + 16*0x238 == 0x23bc)
//   device+0x18     = sub-entry count, builder caps at 8
//   device+0x8      = companion ID A (used only when non-zero)
//   device+0x220    = companion ID B (used only when A is non-zero)
//   device+0x20+16j = X_j    (OpenServiceForID input)
//   device+0x28+16j = Y_j
//
// Usage:  env -u DYLD_INSERT_LIBRARIES tools/agdcdump [raw-output-path]
//   default raw output: logs/agdcdump-<epoch>.bin (logs/ is git-ignored)
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"   // IOMasterPort, as the builder calls it

#define SEL_CALL1      0xa0000001u
#define SEL_CALL2      0xa0000002u
#define CALL1_BYTES    4u
#define CALL2_BYTES    0x23bcu
#define DEV_BASE       0x3cu
#define DEV_STRIDE     0x238u
#define DEV_MAX        16u
#define SUB_MAX        8u

static const char *rcname(kern_return_t rc)
{
    switch ((unsigned)rc) {
    case 0:            return "success";
    case 0x10000003u:  return "MACH_SEND_INVALID_DEST";
    case 0xe00002beu:  return "kIOReturnNoResources";
    case 0xe00002c2u:  return "kIOReturnBadArgument";
    case 0xe00002c7u:  return "kIOReturnUnsupported";
    case 0xe00002e2u:  return "kIOReturnNotPermitted";
    case 0xe00002f0u:  return "kIOReturnNoDevice";
    default:           return "?";
    }
}

static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

// One registry entry of a class: its regID, name, class and path.
typedef struct {
    uint64_t rid;
    char cls[128];
    char name[128];
    char path[512];
} regEntry;

static int collect(mach_port_t master, const char *klass, regEntry **out, int *n)
{
    io_iterator_t it = 0;
    CFMutableDictionaryRef m = IOServiceMatching(klass);
    if (!m) return -1;
    kern_return_t rc = IOServiceGetMatchingServices(master, m, &it);
    if (rc) { printf("  gms(%s) %#x\n", klass, (unsigned)rc); return -1; }
    int cap = 16, cnt = 0;
    regEntry *a = calloc((size_t)cap, sizeof *a);
    io_service_t svc;
    while ((svc = IOIteratorNext(it))) {
        if (cnt == cap) { cap *= 2; a = realloc(a, (size_t)cap * sizeof *a); }
        regEntry *e = &a[cnt];
        memset(e, 0, sizeof *e);
        IORegistryEntryGetRegistryEntryID(svc, &e->rid);
        io_name_t nm = {0};
        IORegistryEntryGetName(svc, nm);
        strlcpy(e->name, nm, sizeof e->name);
        io_name_t cl = {0};
        IOObjectGetClass(svc, cl);
        strlcpy(e->cls, cl, sizeof e->cls);
        io_string_t p = {0};
        if (IORegistryEntryGetPath(svc, kIOServicePlane, p) == KERN_SUCCESS)
            strlcpy(e->path, p, sizeof e->path);
        cnt++;
        IOObjectRelease(svc);
    }
    IOObjectRelease(it);
    *out = a;
    *n = cnt;
    return 0;
}

// Where does an ID appear in the registry? Returns a short tag or "".
static const char *fbFor(uint64_t id, const regEntry *fb, int nfb, const regEntry *acc, int nacc, char *buf, size_t bl)
{
    for (int i = 0; i < nfb; i++)
        if (fb[i].rid == id) { snprintf(buf, bl, "IOFramebuffer \"%s\"", fb[i].name); return buf; }
    for (int i = 0; i < nacc; i++)
        if (acc[i].rid == id) { snprintf(buf, bl, "IOAccelerator \"%s\"", acc[i].name); return buf; }
    return "";
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    time_t now = time(NULL);
    char defpath[256];
    snprintf(defpath, sizeof defpath, "logs/agdcdump-%ld.bin", (long)now);
    const char *rawpath = argc > 1 ? argv[1] : defpath;

    printf("== agdcdump: CoreDisplay association builder replay (macOS 26.7.3 25G342)\n");

    // --- connection, as ioPresentmentFindGPUWrangler does it ---------------
    mach_port_t master = MACH_PORT_NULL;
    kern_return_t rc = IOMasterPort(MACH_PORT_NULL, &master);
    printf("IOMasterPort = %#x (%s)\n", (unsigned)rc, rcname(rc));
    if (rc) return 2;

    CFMutableDictionaryRef m = IOServiceMatching("AppleGPUWrangler");
    if (!m) { printf("IOServiceMatching(\"AppleGPUWrangler\") = NULL\n"); return 2; }
    io_iterator_t it = 0;
    rc = IOServiceGetMatchingServices(master, m, &it);
    printf("IOServiceGetMatchingServices(\"AppleGPUWrangler\") = %#x (%s)\n", (unsigned)rc, rcname(rc));
    if (rc) return 2;
    printf("IOIteratorIsValid = %d (builder requires 1)\n", IOIteratorIsValid(it));
    if (IOIteratorIsValid(it) != 1) return 2;

    io_service_t svc = IOIteratorNext(it);   // first entry only, as the builder
    printf("IOIteratorNext = %#x\n", (unsigned)svc);
    if (!svc) { printf("no AppleGPUWrangler: the builder skips the device\n"); return 2; }

    io_connect_t conn = 0;
    uint8_t *c2 = NULL;
    uint32_t n = 0;
    rc = IOServiceOpen(svc, mach_task_self(), 0, &conn);   // type 0, as 0x7ff815988221
    printf("IOServiceOpen(type 0) = %#x (%s), conn %#x\n", (unsigned)rc, rcname(rc), (unsigned)conn);
    if (rc || !conn) {
        // Refused: no query is sent. The registry list still prints, so the
        // IDs are on record for the day the open is allowed.
        printf("no user client: no query was sent\n");
        goto registry;
    }

    // --- call 1: selector 0xa0000001 ---------------------------------------
    uint8_t c1[CALL1_BYTES] = { 0x02, 0x00, 0x57, 0x47 };   // 0x47570002, LE
    size_t c1Out = CALL1_BYTES;
    rc = IOConnectCallMethod(conn, SEL_CALL1, NULL, 0, c1, CALL1_BYTES,
                             NULL, NULL, c1, &c1Out);
    printf("\ncall 1  selector 0xa0000001: rc %#x (%s), out %zu bytes:",
           (unsigned)rc, rcname(rc), c1Out);
    for (size_t i = 0; i < c1Out && i < CALL1_BYTES; i++) printf(" %02x", c1[i]);
    printf("\n");
    if (rc) {
        printf("builder gate: call 1 failed, call 2 not sent\n");
        IOServiceClose(conn);
        conn = 0;
        goto registry;
    }

    // --- call 2: selector 0xa0000002 ---------------------------------------
    c2 = calloc(1, CALL2_BYTES);                       // bzero(0x23bc), 0x7ff8159887b6
    size_t c2Out = CALL2_BYTES;
    rc = IOConnectCallMethod(conn, SEL_CALL2, NULL, 0, c2, CALL2_BYTES,
                             NULL, NULL, c2, &c2Out);
    printf("call 2  selector 0xa0000002: rc %#x (%s), out %zu bytes\n",
           (unsigned)rc, rcname(rc), c2Out);
    n = rd32(c2);
    printf("  reply dword0 (device count) = %u (builder requires non-zero with rc 0)\n", n);

    // --- raw reply to logs/ ------------------------------------------------
    {
        FILE *f = fopen(rawpath, "wb");
        if (f) {
            size_t w = fwrite(c2, 1, c2Out < CALL2_BYTES ? c2Out : CALL2_BYTES, f);
            fclose(f);
            printf("raw reply written: %s (%zu bytes)\n", rawpath, w);
        } else {
            printf("raw reply NOT written: cannot open %s\n", rawpath);
        }
    }

    if (rc == 0 && n) {
        printf("\nheader bytes 0x00..0x3b:\n");
        for (uint32_t i = 0; i < DEV_BASE; i += 16) {
            printf("  %04x:", i);
            for (uint32_t j = i; j < i + 16 && j < DEV_BASE; j++) printf(" %02x", c2[j]);
            printf("\n");
        }
    }

registry:;
    // --- registry: every IOFramebuffer and IOAccelerator -------------------
    regEntry *fb = NULL, *acc = NULL;
    int nfb = 0, nacc = 0;
    collect(master, "IOFramebuffer", &fb, &nfb);
    collect(master, "IOAccelerator", &acc, &nacc);
    printf("\nregistry: %d IOFramebuffer, %d IOAccelerator\n", nfb, nacc);
    for (int i = 0; i < nfb; i++)
        printf("  FB  %-28s %-22s rid %#018llx  %s\n", fb[i].name, fb[i].cls,
               (unsigned long long)fb[i].rid, fb[i].path);
    for (int i = 0; i < nacc; i++)
        printf("  ACC %-28s %-22s rid %#018llx  %s\n", acc[i].name, acc[i].cls,
               (unsigned long long)acc[i].rid, acc[i].path);

    // --- decode per node ---------------------------------------------------
    // Per FB: which reply field it matches (for the summary).
    typedef struct { char hit[8][160]; int nhit; } fbHits;
    fbHits *hits = calloc((size_t)(nfb + 1), sizeof *hits);
    fbHits *ahits = calloc((size_t)(nacc + 1), sizeof *ahits);

    if (rc == 0 && n) {
        uint32_t devs = n < DEV_MAX ? n : DEV_MAX;
        printf("\ndecoded: %u device(s) (builder caps at %u)\n", n, DEV_MAX);
        for (uint32_t k = 0; k < devs; k++) {
            const uint8_t *D = c2 + DEV_BASE + DEV_STRIDE * k;
            uint64_t subRaw = rd64(D + 0x18);
            uint32_t sub = subRaw < SUB_MAX ? (uint32_t)subRaw : SUB_MAX;
            uint64_t compA = rd64(D + 0x08), compB = rd64(D + 0x220);
            printf("\n device %u  @reply+%#x  subCount %llu%s\n", k,
                   (unsigned)(DEV_BASE + DEV_STRIDE * k),
                   (unsigned long long)subRaw,
                   subRaw == 0 ? "  (builder skips this device)" : "");
            char tag[256];
            printf("   companion A  dev+0x08 = %#018llx %s\n", (unsigned long long)compA,
                   compA ? fbFor(compA, fb, nfb, acc, nacc, tag, sizeof tag) : "");
            printf("   companion B  dev+0x220 = %#018llx %s\n", (unsigned long long)compB,
                   compB ? fbFor(compB, fb, nfb, acc, nacc, tag, sizeof tag) : "");
            for (uint32_t j = 0; j < sub; j++) {
                uint64_t X = rd64(D + 0x20 + 16 * j), Y = rd64(D + 0x28 + 16 * j);
                printf("   sub %u  X(dev+0x%02x) = %#018llx %s\n", j, 0x20 + 16 * j,
                       (unsigned long long)X, fbFor(X, fb, nfb, acc, nacc, tag, sizeof tag));
                printf("          Y(dev+0x%02x) = %#018llx %s\n", 0x28 + 16 * j,
                       (unsigned long long)Y, fbFor(Y, fb, nfb, acc, nacc, tag, sizeof tag));
            }
        }

        // --- summary: which framebuffers have a reply entry -------------
        printf("\nsummary: framebuffers against the reply's IDs (all devices, all sub-entries)\n");
        for (int pass = 0; pass < 2; pass++) {
            int count = pass == 0 ? nfb : nacc;
            regEntry *list = pass == 0 ? fb : acc;
            fbHits *h = pass == 0 ? hits : ahits;
            for (int i = 0; i < count; i++) {
                for (uint32_t k = 0; k < devs; k++) {
                    const uint8_t *D = c2 + DEV_BASE + DEV_STRIDE * k;
                    uint64_t subRaw = rd64(D + 0x18);
                    uint32_t sub = subRaw < SUB_MAX ? (uint32_t)subRaw : SUB_MAX;
                    if (subRaw == 0) continue;
                    uint64_t cand[2 + 2 * SUB_MAX];
                    const char *lab[2 + 2 * SUB_MAX];
                    int nc = 0;
                    cand[nc] = rd64(D + 0x08); lab[nc++] = "dev+0x08";
                    cand[nc] = rd64(D + 0x220); lab[nc++] = "dev+0x220";
                    for (uint32_t j = 0; j < sub; j++) {
                        static char xl[SUB_MAX][16], yl[SUB_MAX][16];
                        snprintf(xl[j], 16, "X%u", j); snprintf(yl[j], 16, "Y%u", j);
                        cand[nc] = rd64(D + 0x20 + 16 * j); lab[nc++] = xl[j];
                        cand[nc] = rd64(D + 0x28 + 16 * j); lab[nc++] = yl[j];
                    }
                    for (int c = 0; c < nc; c++) {
                        if (!cand[c] || cand[c] != list[i].rid) continue;
                        if (h[i].nhit < 8)
                            snprintf(h[i].hit[h[i].nhit++], 160, "dev %u %s", k, lab[c]);
                    }
                }
                if (pass == 0)
                    printf("  FB  %-28s rid %#018llx  %s\n", list[i].name,
                           (unsigned long long)list[i].rid,
                           h[i].nhit ? "" : "NO ENTRY in reply");
                else
                    printf("  ACC %-28s rid %#018llx  %s\n", list[i].name,
                           (unsigned long long)list[i].rid,
                           h[i].nhit ? "" : "no entry in reply");
                for (int q = 0; q < h[i].nhit; q++)
                    printf("        matches %s\n", h[i].hit[q]);
            }
        }
    }

    free(c2);
    if (conn) IOServiceClose(conn);
    IOObjectRelease(svc);
    IOObjectRelease(it);
    printf("\ndone\n");
    return rc ? 1 : 0;
}
