/* SPDX-License-Identifier: MIT */
/* 3bnd-dr: the -rbgpufollow runtime dial, sent to RembrandtGPUPeer, and its readout.
 *
 *   followdial state        print the fo_* diag keys (ABSENT when a key is missing, rule 14)
 *   followdial off          RBGPUFollow 0: HUBP1 stops following (it keeps its last address)
 *   followdial on           RBGPUFollow 1: re-arms the follow (refused unless the complete hook is routed)
 *
 * Needs root for IORegistryEntrySetCFProperties. The verdict is read from the diag table
 * (fo_why, fo_ok, fo_flips, fo_match), not from the call. Nothing is written unless off or on.
 */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>

static void printState(io_service_t peer)
{
    CFTypeRef d = IORegistryEntryCreateCFProperty(peer, CFSTR("RBGPUDiag"), kCFAllocatorDefault, 0);
    NSDictionary *diag = nil;
    if (d && CFGetTypeID(d) == CFDictionaryGetTypeID())
        diag = [(__bridge NSDictionary *)d copy];
    if (d) { CFRelease(d); }
    static NSString *const keys[] = {
        @"fo_want", @"fo_routed", @"fo_boot_why", @"fo_armed", @"fo_disarm", @"fo_why",
        @"fo_ok", @"fo_nok", @"fo_writes", @"fo_flips", @"fo_stale", @"fo_cands", @"fo_hits",
        @"fo_newest", @"fo_seq", @"fo_match", @"fo_src_lo", @"fo_src_hi", @"fo_tile_assumed",
        @"p1_stage", @"p1_why", @"p1_hact", @"p1_vact"
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        id v = diag[keys[i]];
        printf("  %-16s %s\n", [keys[i] UTF8String], v ? [[v description] UTF8String] : "ABSENT");
    }
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        if (argc != 2) {
            fprintf(stderr, "usage: followdial state | off | on\n");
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
        if ([verb isEqualToString:@"off"])
            set = @{ @"RBGPUFollow": @(0) };
        else if ([verb isEqualToString:@"on"])
            set = @{ @"RBGPUFollow": @(1) };
        else if (![verb isEqualToString:@"state"]) {
            fprintf(stderr, "bad arguments\n");
            IOObjectRelease(peer);
            return 2;
        }
        if (set) {
            kern_return_t kr = IORegistryEntrySetCFProperties(peer, (__bridge CFTypeRef)set);
            printf("sent %s: IORegistryEntrySetCFProperties returned %#x\n", [verb UTF8String], kr);
            sleep(2);
        }
        printState(peer);
        IOObjectRelease(peer);
    }
    return 0;
}
