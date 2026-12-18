/* SPDX-License-Identifier: MIT */
/* 3bnd-o: the -rbgpudmubwin runtime dials, sent to RembrandtGPUPeer.
 *
 *   dmubwdial state                 print the dmub_live_* and dmubw_* state
 *   dmubwdial high <0..0xff>        set the five OFFSET_HIGH words (CW3..6, REGION5)
 *   dmubwdial low <0..4> <value>    set one target's LOW word
 *   dmubwdial vram <offset>         read 16 dwords of VRAM at a 4-aligned offset
 *   dmubwdial allow <mask>          3bnd-p: RBDMUBWAllow, the INBOX1 class mask
 *                                   (bit 0 xmit, 1 enc, 2 pixclk, 3 query, 4 aux;
 *                                   default 0x1f). Bits above 4 are refused.
 *
 * Every set is followed by a two-second wait and then the state, so the reader
 * sees what the firmware did after the write, not what the call returned.
 * The verdict is read from the diag table (rule 13), never from the call.
 * A diag key that is absent is printed as ABSENT, not as zero (rule 14).
 *
 * Needs root for IORegistryEntrySetCFProperties. Nothing is written unless a set
 * verb is given. The plugin must be armed with -rbgpudaldmub -rbgpudmubwin.
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>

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

static void printKey(NSDictionary *dg, NSString *key)
{
    NSNumber *v = dg[key];
    if (v) { printf("  %-22s %llu (%#llx)\n", [key UTF8String],
                    [v unsignedLongLongValue], [v unsignedLongLongValue]); }
    else   { printf("  %-22s ABSENT\n", [key UTF8String]); }
}

static void printState(io_service_t peer)
{
    NSDictionary *dg = diagDict(peer);
    if (!dg) { printf("RBGPUDiag unreadable\n"); return; }
    NSArray *keys = @[ @"dmub_live_n", @"dmub_live_self", @"dmub_live_scratch0",
                       @"dmub_live_scratch7", @"dmub_live_rptr", @"dmub_live_wptr",
                       @"dmub_live_cntl", @"dmub_live_cntl2", @"dmubw_on",
                       @"dmubw_applied", @"dmubw_vram_rc", @"dmub_cmd0_w0",
                       @"dmub_cmd0_w1", @"dmub_cmd0_w2", @"dmub_cmd0_w3",
                       @"dmubw_dial_n", @"dmubw_dial_high_v", @"dmubw_dial_low_v",
                       @"dmubw_dial_low_back", @"dmubw_dial_vram_v",
                       @"dmubf_code", @"dmubf_n", @"dmubf_dial_v" ];
    for (NSString *k in keys) { printKey(dg, k); }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: dmubwdial state | high <0..0xff> | low <0..4> <value> | vram <offset> | allow <mask>\n");
        return 2;
    }
    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) {
        fprintf(stderr, "no RembrandtGPUPeer - is the accelerator armed?\n");
        return 1;
    }
    NSString *verb = [NSString stringWithUTF8String:argv[1]];
    NSDictionary *set = nil;

    if ([verb isEqualToString:@"high"] && argc == 3) {
        set = @{ @"RBDMUBWHigh": @(strtoul(argv[2], NULL, 0)) };
    } else if ([verb isEqualToString:@"low"] && argc == 4) {
        unsigned long idx = strtoul(argv[2], NULL, 0);
        NSString *key = [NSString stringWithFormat:@"RBDMUBWLow%lu", idx];
        set = @{ key: @(strtoul(argv[3], NULL, 0)) };
    } else if ([verb isEqualToString:@"vram"] && argc == 3) {
        set = @{ @"RBDMUBWVram": @(strtoull(argv[2], NULL, 0)) };
    } else if ([verb isEqualToString:@"allow"] && argc == 3) {
        set = @{ @"RBDMUBWAllow": @(strtoul(argv[2], NULL, 0)) };
    } else if (![verb isEqualToString:@"state"]) {
        fprintf(stderr, "bad arguments\n");
        IOObjectRelease(peer);
        return 2;
    }

    if (set) {
        kern_return_t kr = IORegistryEntrySetCFProperties(peer, (__bridge CFTypeRef)set);
        printf("sent %s: IORegistryEntrySetCFProperties returned %#x\n",
               [verb UTF8String], kr);
        sleep(2);
    }
    printState(peer);
    IOObjectRelease(peer);
    return 0;
}
