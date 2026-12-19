/* SPDX-License-Identifier: MIT */
/* 3dpk: rbpoke, the -rbgpudalpoke runtime register dial, sent to RembrandtGPUPeer.
 *
 *   rbpoke r NAME|0xDW [NAME|0xDW ...]          read each dword (absolute BAR5 dword)
 *   rbpoke w NAME|0xDW 0xVAL [NAME|0xDW 0xVAL]... write each pair, in order
 *
 * NAME is a 3.1.2 register name, resolved from third_party/linux-ref/dcn_3_1_2_offset.h
 * (the header this tool was built against: base[BASE_IDX] + offset, the same bases as
 * the generated tables). A number takes any C base. The plugin decides what may be
 * read or written (src/common/rb_poke.h); this tool only packs the argument and prints
 * the verdict. A refusal is shown as its name (verdictName), never as a value.
 *
 * 3bu: the header is parsed once per run. Every argument is resolved before the first
 * send, so a bad name in a long list refuses the whole run and writes nothing. Each
 * send waits for the plugin's poke_seq to advance (src/plugin/kern_start.cpp), not a
 * fixed sleep. A refused access still advances poke_seq, so the verdict is read.
 *
 * Needs root for IORegistryEntrySetCFProperties. The plugin must be armed with
 * -rbgpudalpoke, which itself needs -rbgpudalpipe (and the DIG2 route, rbgpudalenc=).
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef RBPOKE_HDR
#define RBPOKE_HDR "third_party/linux-ref/dcn_3_1_2_offset.h"
#endif

#define OP_READ  1ull
#define OP_WRITE 2ull
#define DW_MAX   0x20000u
#define POLL_US  20000      /* 20 ms between polls of RBGPUDiag */
#define POLL_MAX 4000000    /* 4 s before "no reply" */
#define V_READ_OK  10u
#define V_WRITE_OK 11u

static const uint32_t kBases[5] = { 0x12u, 0xc0u, 0x34c0u, 0x9000u, 0x2403c00u };

static NSDictionary *gHdr = nil;   /* "regNAME" and "regNAME_BASE_IDX" -> NSNumber */

static const char *verdictName(uint32_t v)
{
    static const char *names[] = {
        "UNSET", "DISARMED (boot without -rbgpudalpoke, or -rbgpudalpipe not live)",
        "OP_BAD", "DW_BAD (zero or past BAR5)", "WEDGE (DPCS band)",
        "IO (AUX, *_INDEX or *_DATA)", "NOT_LISTED (not in any read or write list)",
        "INST0 (display instance 0 write)", "READ_VAL (a read carries a value)",
        "NO_LIVE (no live DAL object)", "READ_OK", "WRITE_OK" };
    return (v < sizeof(names) / sizeof(names[0])) ? names[v] : "unknown";
}

/* Parse the header once. Every "#define reg..." line becomes one dictionary entry. */
static BOOL loadHeader(void)
{
    if (gHdr)
        return YES;
    NSString *txt = [NSString stringWithContentsOfFile:@RBPOKE_HDR
                                              encoding:NSUTF8StringEncoding error:nil];
    if (!txt) {
        fprintf(stderr, "cannot read %s\n", RBPOKE_HDR);
        return NO;
    }
    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithCapacity:8192];
    [txt enumerateLinesUsingBlock:^(NSString *line, BOOL *stop) {
        (void)stop;
        char nm[160];
        long v = 0;
        if (sscanf([line UTF8String], "#define %159s %li", nm, &v) == 2 &&
            strncmp(nm, "reg", 3) == 0)
            d[[NSString stringWithUTF8String:nm]] = @(v);
    }];
    gHdr = d;
    return YES;
}

/* 3bnv: the graphics hub's GCVM_CONTEXT0 registers are not in the 3.1.2 header. These
 * are the absolute dwords poke_gen.py GC_RD emits (seg0 0x1260 + gc_10_3_0 offset). */
static const struct { const char *name; uint32_t dw; } kGcNames[] = {
    { "GCVM_CONTEXT0_CNTL",                        0x0285cu },
    { "GCVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32",   0x028c7u },
    { "GCVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_HI32",   0x028c8u },
    { "GCVM_CONTEXT0_PAGE_TABLE_START_ADDR_LO32",  0x028e7u },
    { "GCVM_CONTEXT0_PAGE_TABLE_START_ADDR_HI32",  0x028e8u },
    { "GCVM_CONTEXT0_PAGE_TABLE_END_ADDR_LO32",    0x02907u },
    { "GCVM_CONTEXT0_PAGE_TABLE_END_ADDR_HI32",    0x02908u },
};

/* Resolve NAME to an absolute BAR5 dword from the header. NO on any failure. */
static BOOL resolveName(const char *arg, uint32_t *dw_out)
{
    const char *name = (strncmp(arg, "reg", 3) == 0) ? arg + 3 : arg;
    for (size_t i = 0; i < sizeof(kGcNames) / sizeof(kGcNames[0]); i++) {
        if (strcmp(name, kGcNames[i].name) == 0) {
            *dw_out = kGcNames[i].dw;
            return YES;
        }
    }
    if (!loadHeader())
        return NO;
    NSNumber *off = gHdr[[NSString stringWithFormat:@"reg%s", name]];
    NSNumber *idx = gHdr[[NSString stringWithFormat:@"reg%s_BASE_IDX", name]];
    if (!off) {
        fprintf(stderr, "no register named %s in the 3.1.2 header\n", name);
        return NO;
    }
    if (!idx || idx.longValue < 0 || idx.longValue > 4) {
        fprintf(stderr, "%s has no BASE_IDX 0..4 in the header\n", name);
        return NO;
    }
    *dw_out = kBases[idx.longValue] + (uint32_t)off.longValue;
    return YES;
}

static BOOL parseDw(const char *arg, uint32_t *dw_out)
{
    if (arg[0] == '0' && (arg[1] == 'x' || arg[1] == 'X')) {
        unsigned long v = strtoul(arg, NULL, 0);
        if (v == 0 || v >= DW_MAX) {
            fprintf(stderr, "refused here: dword %s is zero or past BAR5\n", arg);
            return NO;
        }
        *dw_out = (uint32_t)v;
        return YES;
    }
    if (!resolveName(arg, dw_out))
        return NO;
    if (*dw_out == 0u || *dw_out >= DW_MAX) {
        fprintf(stderr, "refused here: %s resolves past BAR5 (dword %#x)\n", arg, *dw_out);
        return NO;
    }
    return YES;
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

static unsigned long long pack(unsigned long long op, uint32_t dw, uint32_t val)
{
    return op | ((unsigned long long)dw << 8) | ((unsigned long long)val << 32);
}

/* Send one packed argument, then poll RBGPUDiag until poke_seq advances. The
 * property set may return an error on a refusal (the plugin returns BadArgument for
 * one); the verdict is what counts, so kr is only shown when no reply comes. */
static BOOL sendAndWait(io_service_t peer, unsigned long long packed, NSDictionary **dgOut)
{
    NSDictionary *dg0 = diagDict(peer);
    BOOL p0 = NO;
    unsigned long long before = dg0 ? keyValue(dg0, @"poke_seq", &p0) : 0ull;
    NSDictionary *set = @{ @"RBGPUPoke": @(packed) };
    kern_return_t kr = IORegistryEntrySetCFProperties(peer, (__bridge CFTypeRef)set);
    for (unsigned waited = 0; waited < POLL_MAX; waited += POLL_US) {
        NSDictionary *dg = diagDict(peer);
        if (dg) {
            BOOL p = NO;
            unsigned long long s = keyValue(dg, @"poke_seq", &p);
            if (p && (!p0 || s != before)) {
                *dgOut = dg;
                return YES;
            }
        }
        usleep(POLL_US);
    }
    fprintf(stderr, "no reply from the plugin within 4 s (set returned %#x): not armed, "
                    "or the plugin predates poke_seq\n", kr);
    return NO;
}

/* Prints the verdict for one access; for an accepted access also its values. */
static uint32_t reportOne(NSDictionary *dg, const char *label, uint32_t dw,
                          unsigned long long *val, unsigned long long *prev)
{
    BOOL p = NO;
    uint32_t verdict = (uint32_t)keyValue(dg, @"poke_verdict", &p);
    if (!p) {
        printf("%s: poke_verdict ABSENT (rule 14)\n", label);
        return 0u;
    }
    *val  = keyValue(dg, @"poke_val", &p);
    *prev = keyValue(dg, @"poke_prev", &p);
    printf("%s dw %#x -> %s\n", label, dw, verdictName(verdict));
    return verdict;
}

static int doRead(io_service_t peer, const char *label, uint32_t dw)
{
    NSDictionary *dg = nil;
    unsigned long long val = 0, prev = 0;
    if (!sendAndWait(peer, pack(OP_READ, dw, 0), &dg))
        return 1;
    uint32_t verdict = reportOne(dg, label, dw, &val, &prev);
    if (verdict == V_READ_OK) {
        printf("  value %#llx (%llu)\n", val, val);
        return 0;
    }
    return 1;
}

static int doWrite(io_service_t peer, const char *label, uint32_t dw, uint32_t v)
{
    NSDictionary *dg = nil;
    unsigned long long val = 0, prev = 0;
    if (!sendAndWait(peer, pack(OP_WRITE, dw, v), &dg))
        return 1;
    uint32_t verdict = reportOne(dg, label, dw, &val, &prev);
    if (verdict == V_WRITE_OK) {
        printf("  before %#llx  wrote %#x  after %#llx\n", prev, v, val);
        return 0;
    }
    return 1;
}

static void usage(void)
{
    fprintf(stderr, "usage: rbpoke r NAME|0xDW [NAME|0xDW ...]\n"
                    "       rbpoke w NAME|0xDW 0xVAL [NAME|0xDW 0xVAL ...]\n");
}

int main(int argc, char **argv)
{
    if (argc < 3) { usage(); return 2; }
    int isRead = (strcmp(argv[1], "r") == 0);
    int isWrite = (strcmp(argv[1], "w") == 0);
    if (!isRead && !isWrite) { usage(); return 2; }
    if (isWrite && (argc < 4 || argc % 2 != 0)) { usage(); return 2; }

    /* Resolve everything first: a bad argument sends nothing. */
    uint32_t *dws = calloc((size_t)argc, sizeof(uint32_t));
    uint32_t *vals = calloc((size_t)argc, sizeof(uint32_t));
    if (!dws || !vals) { fprintf(stderr, "out of memory\n"); return 1; }
    int n = 0;
    if (isRead) {
        for (int i = 2; i < argc; i++, n++) {
            if (!parseDw(argv[i], &dws[n])) { free(dws); free(vals); return 2; }
        }
    } else {
        for (int i = 2; i < argc; i += 2, n++) {
            unsigned long v = strtoul(argv[i + 1], NULL, 0);
            if (!parseDw(argv[i], &dws[n])) { free(dws); free(vals); return 2; }
            if (v > 0xffffffffUL) {
                fprintf(stderr, "refused here: value %s is past 32 bits\n", argv[i + 1]);
                free(dws); free(vals);
                return 2;
            }
            vals[n] = (uint32_t)v;
        }
    }

    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) {
        fprintf(stderr, "no RembrandtGPUPeer - is the accelerator armed?\n");
        free(dws); free(vals);
        return 1;
    }
    int rc = 0;
    for (int k = 0; k < n; k++) {
        int r;
        if (isRead) {
            r = doRead(peer, argv[k + 2], dws[k]);
        } else {
            r = doWrite(peer, argv[2 * k + 2], dws[k], vals[k]);
        }
        if (r > rc) rc = r;
    }
    IOObjectRelease(peer);
    free(dws);
    free(vals);
    return rc;
}
