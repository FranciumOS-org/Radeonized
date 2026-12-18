/* SPDX-License-Identifier: MIT */
/* 3dls: the -rbgpudallinkset runtime dials, sent to RembrandtGPUPeer.
 *
 *   linkset state                   print the dls_* state from RBGPUDiag
 *   linkset list                    read every DC link's verified cap and preference;
 *                                   forces nothing. Use it to find the external port.
 *   linkset set <link> <lanes> <rate>
 *                                   ask the DC to retrain <link> at <lanes> (1, 2 or 4)
 *                                   and <rate> (6 = RBR, 0xa = HBR, 0x14 = HBR2).
 *                                   Numbers take any C base, so 0xa and 10 are the same.
 *   linkset clear <link>            Apple's clear path: drop the preference on <link>.
 *
 * Every verb is followed by a two-second wait and the state, so the reader sees
 * what the plugin did, not what the call returned. The verdict is read from the diag
 * table (rule 13). An absent key prints ABSENT, not zero (rule 14).
 *
 * Needs root for IORegistryEntrySetCFProperties. The plugin must be armed with
 * -rbgpudal -rbgpudallinkset, and a link index must come from `list` first.
 * The plugin refuses set and clear on any link whose signal is not DP, so the
 * internal panel (sig 0x80) is refused: dls_verdict 25 = panel, 26 = not DP.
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
    if (v) { printf("  %-16s %llu (%#llx)\n", [key UTF8String],
                    [v unsignedLongLongValue], [v unsignedLongLongValue]); }
    else   { printf("  %-16s ABSENT\n", [key UTF8String]); }
}

static void printState(io_service_t peer)
{
    NSDictionary *dg = diagDict(peer);
    if (!dg) { printf("RBGPUDiag unreadable\n"); return; }
    NSArray *head = @[ @"dls_armed", @"dls_os_ok", @"dls_routed", @"dls_fn_ok",
                       @"dls_src", @"dls_src_mask", @"dls_src_conflict", @"dls_ctrl_n",
                       @"dls_cs", @"dls_dc_ok", @"dls_count", @"dls_op",
                       @"dls_idx", @"dls_lanes", @"dls_rate", @"dls_calls",
                       @"dls_verdict", @"dls_rc", @"dls_svc", @"dls_rej_n", @"dls_rej_src",
                       @"dls_raw_ptr", @"dls_ctrl", @"dls_vt1", @"dls_f1", @"dls_x",
                       @"dls_vt2", @"dls_f2", @"dls_srv", @"dls_svt", @"dls_slot", @"dls_dc",
                       @"pend_drop_own", @"num_drop" ];
    for (NSString *k in head) { printKey(dg, k); }
    /* 3bnd-aj: name the chain stage reached, so the readout says where it stopped. */
    static const char *stageNames[] = { "ok (chain good)", "ctrl vtable outside kext band",
        "ctrl->vt[0x950] not kext text", "X = ctrl->getDal() not a pointer",
        "X vtable outside kext band", "X->vt[0x120] not kext text",
        "srv = X->getDal() not a pointer", "not reached this boot" };
    NSNumber *cs = dg[@"dls_cs"];
    if (cs && [cs unsignedLongValue] < sizeof(stageNames) / sizeof(stageNames[0])) {
        printf("  chain stage:     %s\n", stageNames[[cs unsignedLongValue]]);
    } else {
        printf("  chain stage:     ABSENT or unknown\n");
    }
    for (unsigned i = 0; i < 8; i++) {
        NSArray *per = @[ @"raw", @"ptr", @"sig", @"type", @"lanes", @"rate", @"plane", @"prate" ];
        for (NSString *s in per) {
            printKey(dg, [NSString stringWithFormat:@"dls_l%u_%@", i, s]);
        }
    }
}

static void usage(void)
{
    fprintf(stderr, "usage: linkset state | list | set <link> <lanes 1|2|4> <rate 0x6|0xa|0x14> | clear <link>\n");
}

int main(int argc, char **argv)
{
    if (argc < 2) { usage(); return 2; }
    NSString *verb = [NSString stringWithUTF8String:argv[1]];
    NSDictionary *set = nil;

    if ([verb isEqualToString:@"list"] && argc == 2) {
        set = @{ @"RBGPULinkList": @(1) };
    } else if ([verb isEqualToString:@"set"] && argc == 5) {
        unsigned long link  = strtoul(argv[2], NULL, 0);
        unsigned long lanes = strtoul(argv[3], NULL, 0);
        unsigned long rate  = strtoul(argv[4], NULL, 0);
        if (link > 0xff || (lanes != 1 && lanes != 2 && lanes != 4) ||
            (rate != 0x6 && rate != 0xa && rate != 0x14)) {
            fprintf(stderr, "refused here: link 0..255, lanes 1|2|4, rate 0x6|0xa|0x14\n");
            return 2;
        }
        unsigned long packed = link | (lanes << 8) | (rate << 16);
        set = @{ @"RBGPULinkSet": @(packed) };
    } else if ([verb isEqualToString:@"clear"] && argc == 3) {
        unsigned long link = strtoul(argv[2], NULL, 0);
        if (link > 0xff) { fprintf(stderr, "refused here: link 0..255\n"); return 2; }
        set = @{ @"RBGPULinkClear": @(link) };
    } else if (!([verb isEqualToString:@"state"] && argc == 2)) {
        usage();
        return 2;
    }

    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) {
        fprintf(stderr, "no RembrandtGPUPeer - is the accelerator armed?\n");
        return 1;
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
