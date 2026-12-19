/* tools/re/presentment_replay.c (3bnd-cm). User-space replay of the captured AppleGPUWrangler
 * reply into IOPresentment's association builder (ioPresentmentCreateAssociationMap, unslid
 * 0x7ff815988726) and matcher (ioPresentmentMatch, unslid 0x7ff81598ae77). Runs in our own
 * process: no WindowServer, no sudo, no kext, no EFI.
 *
 * Mechanics: the IOKit imports that IOPresentment calls are re-pointed through its own GOT slots
 * (the slots behind the __stubs entries; dyld interposing does not reach the cache image). Only
 * the wrangler is "opened" (fake handle 0x7000). IOConnectCallMethod on that handle answers
 * 0xa0000001 and 0xa0000002 from the two reply files, and selector 1 with a SYNTHETIC gate
 * (dword +0x28 = RB_VENDOR, default 1). Every other connection is refused. The malloc/free of the
 * 0x4088-byte map are hooked: the first free after the writer snapshots it to map_dump.bin.
 *
 * Build: clang -g -O0 -o probe presentment_replay.c -framework IOKit -framework CoreFoundation
 * Run:   env -u DYLD_INSERT_LIBRARIES ./probe replyA.bin replyB.bin
 *        (replies: python3 tools/re/wrangler_reply_extract.py <ioreg dump> replyA.bin replyB.bin)
 * Argument 3 (any value) enables the black-box IOPresentmentCreateForRegistryID test. It aborts
 * in GPUWrangler (GPUWranglerForEachGPU) because the probe refuses its real opens, so it is off
 * by default. Addresses are per boot cache slide, derived from IOPresentmentCreateForRegistryID. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>
#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>

#define UNSLID_BASE   0x7ff815986000ULL
#define UNSLID_BUILD  0x7ff815988726ULL   /* ioPresentmentCreateAssociationMap(sioPresentmentDeviceMap **) */
#define UNSLID_MATCH  0x7ff81598ae77ULL   /* ioPresentmentMatch(map, assoc*, flag, arg0, regID) */
#define FAKE_CONN     ((io_connect_t)0x7000)

static void *(*realMalloc)(size_t, uint64_t);
static void (*realFree)(void *);
static void *Rptr;
static uint8_t Rsnap[0x4088];
static int RsnapValid;
static unsigned long nMallocR, nFreeR;
static void *my_malloc_type(size_t size, uint64_t tid) {
    void *p = realMalloc(size, tid);
    if (size == 0x4088 && !Rptr) { Rptr = p; nMallocR++; }
    return p;
}
static void my_free(void *p) {
    if (p && p == Rptr && !RsnapValid) {
        memcpy(Rsnap, p, sizeof Rsnap);
        RsnapValid = 1;
        Rptr = NULL;
        nFreeR++;
        fprintf(stderr, "[free] builder freed its map; snapshot taken\n");
    }
    realFree(p);
}

static io_service_t (*realGMS)(mach_port_t, CFDictionaryRef);
static unsigned long nOGS;
static io_service_t my_IOServiceGetMatchingService(mach_port_t m, CFDictionaryRef d) {
    uint64_t id = 0;
    if (d) {
        CFStringRef k = CFStringCreateWithCString(NULL, "IORegistryEntryID", kCFStringEncodingUTF8);
        CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(d, k);
        if (n) CFNumberGetValue(n, kCFNumberSInt64Type, &id);
        CFRelease(k);
    }
    if (Rptr) {
        const uint64_t known[] = {0x100000582ULL, 0x1000005e7ULL, 0x1000005e9ULL, 0x1000005eeULL, 0x1000005f0ULL,
                                  0x1000005f2ULL, 0x100000603ULL, 0x100000709ULL};
        uint8_t *rp = (uint8_t *)Rptr;
        for (int k = 0; k < 8; k++)
            for (size_t off = 0; off + 8 <= 0x4088; off += 4) {
                uint64_t v; memcpy(&v, rp + off, 8);
                if (v == known[k]) fprintf(stderr, "    R@0x%zx holds 0x%llx (at call for 0x%llx)\n", off, (unsigned long long)v, (unsigned long long)id);
            }
    }
    io_service_t s = realGMS(m, d);
    uint64_t got = 0;
    if (s) IORegistryEntryGetRegistryEntryID(s, &got);
    nOGS++;
    fprintf(stderr, "[ogs] id 0x%llx -> handle %u (entry id 0x%llx)\n", (unsigned long long)id, s, (unsigned long long)got);
    return s;
}

static uint8_t replyA[4];
static uint8_t replyB[0x23bc];
static size_t lenA, lenB;
static unsigned long nOpenFake, nOpenRefused, nCallA, nCallB, nCallOther;

static size_t load(const char *p, uint8_t *buf, size_t cap) {
    FILE *f = fopen(p, "rb");
    if (!f) { perror(p); exit(2); }
    size_t n = fread(buf, 1, cap, f);
    fclose(f);
    return n;
}

static kern_return_t my_IOServiceOpen(io_service_t svc, task_port_t task, uint32_t type, io_connect_t *conn) {
    char name[128] = "";
    (void)task; (void)type;
    IORegistryEntryGetName(svc, name);
    if (strncmp(name, "AppleGPU", 8) == 0) {
        *conn = FAKE_CONN;
        nOpenFake++;
        fprintf(stderr, "[open] %s -> fake connect\n", name);
        return KERN_SUCCESS;
    }
    nOpenRefused++;
    fprintf(stderr, "[open] %s -> refused (no real open in probe)\n", name);
    return kIOReturnNotPrivileged;
}

static kern_return_t my_IOServiceClose(io_connect_t c) {
    if (c == FAKE_CONN) return KERN_SUCCESS;
    return kIOReturnBadArgument;
}

static kern_return_t my_IOConnectCallMethod(mach_port_t c, uint32_t sel, const uint64_t *in, uint32_t inCnt,
        const void *inStruct, size_t inStructCnt, uint64_t *outScalar, uint32_t *outScalarCnt,
        void *outStruct, size_t *outStructCnt) {
    (void)in; (void)inCnt; (void)inStruct; (void)inStructCnt; (void)outScalar; (void)outScalarCnt;
    if (c != FAKE_CONN) { nCallOther++; return kIOReturnNotOpen; }
    if (sel == 0xa0000001) {
        size_t cap = outStructCnt ? *outStructCnt : 0;
        size_t n = cap < lenA ? cap : lenA;
        if (outStruct) memcpy(outStruct, replyA, n);
        if (outStructCnt) *outStructCnt = lenA;
        nCallA++;
        fprintf(stderr, "[call] 0xa0000001 cap %zu -> %zu bytes\n", cap, lenA);
        return KERN_SUCCESS;
    }
    if (sel == 0xa0000002) {
        size_t cap = outStructCnt ? *outStructCnt : 0;
        size_t n = cap < lenB ? cap : lenB;
        if (outStruct) memcpy(outStruct, replyB, n);
        if (outStructCnt) *outStructCnt = lenB;
        nCallB++;
        fprintf(stderr, "[call] 0xa0000002 cap %zu -> %zu bytes\n", cap, lenB);
        return KERN_SUCCESS;
    }
    if (sel == 0x1) {
        /* SYNTHETIC (not captured): the AGDC enumeration's selector-1 gate. The builder reads the
         * dword at struct+0x28 and accepts 1 or 2, and requires a non-zero output length. Only the
         * success flag and a log line depend on it; the map entries come from the 0xa0000002 reply. */
        size_t n = 0x30;
        uint8_t buf[0x30];
        memset(buf, 0, sizeof buf);
        uint32_t vendor = getenv("RB_VENDOR") ? (uint32_t)atoi(getenv("RB_VENDOR")) : 1;
        memcpy(buf + 0x28, &vendor, 4);
        if (outStruct) memcpy(outStruct, buf, n);
        if (outStructCnt) *outStructCnt = n;
        fprintf(stderr, "[call] SYNTHETIC selector 1 vendor %u\n", vendor);
        return KERN_SUCCESS;
    }
    nCallOther++;
    fprintf(stderr, "[call] selector 0x%x refused (not replayed)\n", sel);
    return kIOReturnBadArgument;
}

static void *resolve_got(uintptr_t stub) {
    const uint8_t *p = (const uint8_t *)stub;
    int32_t disp;
    if (p[0] != 0xff || p[1] != 0x25) { fprintf(stderr, "stub %p is not ff25: %02x %02x\n", (void *)stub, p[0], p[1]); return NULL; }
    memcpy(&disp, p + 2, 4);
    return (void *)(stub + 6 + disp);
}
static int patch_got(void **got, void *fn) {
    long pg = getpagesize();
    uintptr_t page = (uintptr_t)got & ~(uintptr_t)(pg - 1);
    if (mprotect((void *)page, pg, PROT_READ | PROT_WRITE)) { perror("mprotect"); return -1; }
    *got = fn;
    return 0;
}

typedef void *(*cfr_fn)(uint64_t arg0, uint64_t regID);
typedef void *(*build_fn)(void **out);
typedef uint8_t (*match_fn)(const void *map, void *assoc, uint8_t flag, uint64_t arg0, uint64_t regID);

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: probe replyA.bin replyB.bin [test...]\n"); return 2; }
    lenA = load(argv[1], replyA, sizeof replyA);
    lenB = load(argv[2], replyB, sizeof replyB);
    printf("replay: A %zu bytes, B %zu bytes\n", lenA, lenB);

    void *h = dlopen("/System/Library/PrivateFrameworks/IOPresentment.framework/Versions/A/IOPresentment", RTLD_NOW);
    if (!h) { printf("dlopen: %s\n", dlerror()); return 1; }
    void *cfr = dlsym(h, "IOPresentmentCreateForRegistryID");
    Dl_info di = {0};
    if (!cfr || !dladdr(cfr, &di)) { printf("no symbol\n"); return 1; }
    uintptr_t slide = (uintptr_t)di.dli_fbase - UNSLID_BASE;
    build_fn build = (build_fn)(UNSLID_BUILD + slide);
    void **gOpen = resolve_got(0x7ff81599e2beULL + slide);
    void **gClose = resolve_got(0x7ff81599e2a6ULL + slide);
    void **gCall = resolve_got(0x7ff81599e21cULL + slide);
    if (!gOpen || !gClose || !gCall) return 3;
    printf("GOT slots: open %p close %p call %p (were %p %p %p)\n", (void *)gOpen, (void *)gClose, (void *)gCall,
           *gOpen, *gClose, *gCall);
    if (patch_got(gOpen, (void *)my_IOServiceOpen) || patch_got(gClose, (void *)my_IOServiceClose) ||
        patch_got(gCall, (void *)my_IOConnectCallMethod)) return 4;
    void **gMal = resolve_got(0x7ff81599e49eULL + slide);
    void **gFree = resolve_got(0x7ff81599e486ULL + slide);
    if (!gMal || !gFree) return 5;
    realMalloc = (void *(*)(size_t, uint64_t))*gMal;
    realFree = (void (*)(void *))*gFree;
    if (patch_got(gMal, (void *)my_malloc_type) || patch_got(gFree, (void *)my_free)) return 6;
    void **gGMS = resolve_got(0x7ff81599e2acULL + slide);
    if (!gGMS) return 7;
    realGMS = (io_service_t (*)(mach_port_t, CFDictionaryRef))*gGMS;
    if (patch_got(gGMS, (void *)my_IOServiceGetMatchingService)) return 8;
    match_fn match = (match_fn)(UNSLID_MATCH + slide);
    printf("IOPresentment base %p slide 0x%lx builder %p matcher %p\n",
           di.dli_fbase, (unsigned long)slide, (void *)build, (void *)match);

    const uint64_t laptop = 0x100000582ULL;
    const uint64_t bel[5] = {0x1000005e7ULL, 0x1000005e9ULL, 0x1000005eeULL, 0x1000005f0ULL, 0x1000005f2ULL};

    /* Test 1: the real entry point CoreDisplay calls, flag-1 then flag-0 inside. */
    printf("== T1 IOPresentmentCreateForRegistryID(0, id)\n");
    for (int i = -1; i < 5 && argc > 3; i++) {
        uint64_t id = i < 0 ? laptop : bel[i];
        void *r = ((cfr_fn)cfr)(0, id);
        printf("  id 0x%llx (%s) -> %p\n", (unsigned long long)id, i < 0 ? "laptop" : "Belknap", r);
    }
    printf("  counters: open fake %lu refused %lu  callA %lu callB %lu other %lu\n",
           nOpenFake, nOpenRefused, nCallA, nCallB, nCallOther);

    /* Test 2: the builder alone, its map kept for inspection. */
    printf("== T2 builder\n");
    void *slot = NULL;
    void *R = build(&slot);
    printf("  builder returned %p  *out = %p\n", R, slot);
    if (!R && RsnapValid) {
        printf("  builder failed; using the snapshot taken at its free(R)\n");
        R = Rsnap;
    }
    if (!R) return 0;
    uint8_t *m = (uint8_t *)R;
    FILE *f = fopen("map_dump.bin", "wb");
    if (f) { fwrite(m, 1, 0x4088, f); fclose(f); }
    printf("  map dword0 %u  (device count)\n", *(uint32_t *)m);
    /* where each regID sits inside the map (qword and dword low) */
    uint64_t ids[6] = {laptop, bel[0], bel[1], bel[2], bel[3], bel[4]};
    for (int i = 0; i < 6; i++) {
        printf("  regID 0x%llx in map:", (unsigned long long)ids[i]);
        int hits = 0;
        for (size_t off = 0; off + 8 <= 0x4088; off += 4) {
            uint64_t v; memcpy(&v, m + off, 8);
            if (v == ids[i]) { printf(" q@0x%zx", off); hits++; }
        }
        if (!hits) printf(" none");
        printf("\n");
    }
    /* Test 3: the matcher, flag 0, arg0 0, for each id */
    printf("== T3 matcher(map, assoc, flag 0, arg0 0, id) on R+%d\n", getenv("RB_BASE") ? atoi(getenv("RB_BASE")) : 0);
    for (int i = 0; i < 6; i++) {
        uint8_t assoc[0x100];
        memset(assoc, 0, sizeof assoc);
        uint8_t ok = match((uint8_t *)R + (getenv("RB_BASE") ? atoi(getenv("RB_BASE")) : 0), assoc, 0, 0, ids[i]);
        printf("  id 0x%llx -> %s\n", (unsigned long long)ids[i], ok ? "MATCH" : "no");
        if (ok) { uint64_t v0; memcpy(&v0, assoc + 0, 8); printf("    assoc[0]=0x%llx\n", (unsigned long long)v0); }
    }
    return 0;
}
