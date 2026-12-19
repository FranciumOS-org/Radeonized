/* SPDX-License-Identifier: MIT */
/* 3dpk: rbpoke, the -rbgpudalpoke runtime register dial, sent to RembrandtGPUPeer.
 *
 *   rbpoke r NAME|0xDW [NAME|0xDW ...]   read each dword (absolute BAR5 dword)
 *   rbpoke w NAME|0xDW 0xVAL             write one dword; prints before, value, after
 *
 * NAME is a 3.1.2 register name, resolved from third_party/linux-ref/dcn_3_1_2_offset.h
 * (the header this tool was built against: base[BASE_IDX] + offset, the same bases as
 * the generated tables). A number takes any C base. The plugin decides what may be
 * read or written (src/common/rb_poke.h); this tool only packs the argument and prints
 * the verdict. A refusal is shown as its name (poke_verdict), never as a value.
 *
 * Needs root for IORegistryEntrySetCFProperties. The plugin must be armed with
 * -rbgpudalpoke, which itself needs -rbgpudalpipe (and the DIG2 route, rbgpudalenc=).
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef RBPOKE_HDR
#define RBPOKE_HDR "third_party/linux-ref/dcn_3_1_2_offset.h"
#endif

#define OP_READ  1ull
#define OP_WRITE 2ull
#define DW_MAX   0x20000u

static const uint32_t kBases[5] = { 0x12u, 0xc0u, 0x34c0u, 0x9000u, 0x2403c00u };

static const char *verdictName(uint32_t v)
{
    static const char *names[] = {
        "UNSET", "DISARMED (boot without -rbgpudalpoke, or -rbgpudalpipe not live)",
        "OP_BAD", "DW_BAD (zero or past BAR5)", "WEDGE (DPCS band)",
        "IO (AUX, *_INDEX or *_DATA)", "NOT_LISTED (not in the pipe, DIG2/DP2 or snapshot list)",
        "INST0 (display instance 0 write)", "READ_VAL (a read carries a value)",
        "NO_LIVE (no live DAL object)", "READ_OK", "WRITE_OK" };
    return (v < sizeof(names) / sizeof(names[0])) ? names[v] : "unknown";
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

/* Resolve NAME to an absolute BAR5 dword from the header. 0 on any failure. */
static BOOL resolveName(const char *arg, uint32_t *dw_out)
{
    const char *name = (strncmp(arg, "reg", 3) == 0) ? arg + 3 : arg;
    NSString *txt = [NSString stringWithContentsOfFile:@RBPOKE_HDR
                                              encoding:NSUTF8StringEncoding error:nil];
    if (!txt) {
        fprintf(stderr, "cannot read %s\n", RBPOKE_HDR);
        return NO;
    }
    NSString *want    = [NSString stringWithFormat:@"reg%s", name];
    NSString *wantIdx = [NSString stringWithFormat:@"reg%s_BASE_IDX", name];
    long off = -1;
    long idx = -1;
    NSCharacterSet *ws = [NSCharacterSet whitespaceCharacterSet];
    for (NSString *line in [txt componentsSeparatedByCharactersInSet:
                            [NSCharacterSet newlineCharacterSet]]) {
        NSArray *tok = [[line componentsSeparatedByCharactersInSet:ws]
                        filteredArrayUsingPredicate:
                        [NSPredicate predicateWithFormat:@"length > 0"]];
        if (tok.count < 3 || ![tok[0] isEqualToString:@"#define"])
            continue;
        if ([tok[1] isEqualToString:want])
            off = strtol([tok[2] UTF8String], NULL, 0);
        else if ([tok[1] isEqualToString:wantIdx])
            idx = strtol([tok[2] UTF8String], NULL, 0);
    }
    if (off < 0) {
        fprintf(stderr, "no register named %s in the 3.1.2 header\n", name);
        return NO;
    }
    if (idx < 0 || idx > 4) {
        fprintf(stderr, "%s has no BASE_IDX 0..4 in the header\n", name);
        return NO;
    }
    *dw_out = kBases[idx] + (uint32_t)off;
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
    return resolveName(arg, dw_out);
}

static unsigned long long pack(unsigned long long op, uint32_t dw, uint32_t val)
{
    return op | ((unsigned long long)dw << 8) | ((unsigned long long)val << 32);
}

static BOOL send(io_service_t peer, unsigned long long packed)
{
    NSDictionary *set = @{ @"RBGPUPoke": @(packed) };
    kern_return_t kr = IORegistryEntrySetCFProperties(peer, (__bridge CFTypeRef)set);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "IORegistryEntrySetCFProperties returned %#x\n", kr);
        return NO;
    }
    sleep(2);   /* the plugin publishes on the refresh thread (rule 31) */
    return YES;
}

/* Reads poke_verdict, and returns the value the plugin published in poke_val. */
static void report(io_service_t peer, const char *label, uint32_t dw, uint32_t *verdict,
                   unsigned long long *val, unsigned long long *prev)
{
    NSDictionary *dg = diagDict(peer);
    BOOL p = NO;
    if (!dg) { printf("%s: RBGPUDiag unreadable\n", label); return; }
    *verdict = (uint32_t)keyValue(dg, @"poke_verdict", &p);
    if (!p) { printf("%s: poke_verdict ABSENT (rule 14)\n", label); return; }
    *val  = keyValue(dg, @"poke_val", &p);
    *prev = keyValue(dg, @"poke_prev", &p);
    printf("  %s dw %#x -> %s\n", label, dw, verdictName(*verdict));
}

static int doRead(io_service_t peer, const char *arg)
{
    uint32_t dw = 0, verdict = 0;
    unsigned long long val = 0, prev = 0;
    if (!parseDw(arg, &dw)) return 2;
    if (!send(peer, pack(OP_READ, dw, 0))) return 1;
    report(peer, "read", dw, &verdict, &val, &prev);
    if (verdict == 10u)
        printf("  value %#llx (%llu)\n", val, val);
    return verdict == 10u ? 0 : 1;
}

static int doWrite(io_service_t peer, const char *arg, const char *valArg)
{
    uint32_t dw = 0, verdict = 0;
    unsigned long long val = 0, prev = 0;
    unsigned long v = strtoul(valArg, NULL, 0);
    if (!parseDw(arg, &dw)) return 2;
    if (v > 0xffffffffUL) {
        fprintf(stderr, "refused here: value %s is past 32 bits\n", valArg);
        return 2;
    }
    if (!send(peer, pack(OP_WRITE, dw, (uint32_t)v))) return 1;
    report(peer, "write", dw, &verdict, &val, &prev);
    if (verdict == 11u)
        printf("  before %#llx  wrote %#lx  after %#llx\n", prev, v, val);
    return verdict == 11u ? 0 : 1;
}

static void usage(void)
{
    fprintf(stderr, "usage: rbpoke r NAME|0xDW [NAME|0xDW ...]\n"
                    "       rbpoke w NAME|0xDW 0xVAL\n");
}

int main(int argc, char **argv)
{
    if (argc < 3) { usage(); return 2; }
    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) {
        fprintf(stderr, "no RembrandtGPUPeer - is the accelerator armed?\n");
        return 1;
    }
    int rc = 0;
    if (strcmp(argv[1], "r") == 0) {
        for (int i = 2; i < argc; i++) {
            int r = doRead(peer, argv[i]);
            if (r > rc) rc = r;
        }
    } else if (strcmp(argv[1], "w") == 0 && argc == 4) {
        rc = doWrite(peer, argv[2], argv[3]);
    } else {
        usage();
        rc = 2;
    }
    IOObjectRelease(peer);
    return rc;
}
