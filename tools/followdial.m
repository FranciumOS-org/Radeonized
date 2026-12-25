/* SPDX-License-Identifier: MIT */
/* 3bnd-dr: the -rbgpufollow runtime dial, sent to RembrandtGPUPeer, and its readout.
 *
 *   followdial state        print the fo_* diag keys (ABSENT when a key is missing, rule 14)
 *   followdial off          RBGPUFollow 0: HUBP1 stops following (it keeps its last address)
 *   followdial on           RBGPUFollow 1: re-arms the follow (refused unless the complete hook is routed)
 *   followdial sel <n>      RBGPUFollowSel (3bnd-ep): 0 = newest; k = the k-th newest distinct accepted
 *                           candidate (distinct by segment address). 0..8; 9 and up are refused.
 *   followdial fmt auto|l10r|bgra
 *                           RBGPUFollowFmt (3bnd-ep): filter the candidates by format. auto keeps
 *                           the default (at 1920x1080, sel 0 prefers an accepted 'l10r' over 'BGRA').
 *   followdial flip on|off  RBGPUFollowFlip (3bnd-ev): on (default) writes the HUBP1 format word with
 *                           the vertical flip (0x608 BGRA, 0x60a l10r); off writes 0x8 / 0xa.
 *
 *   followdial pace on|off  RBGPUExtPace (3bnd-fm): on (default) paces external flips from scanout,
 *                           off is the old 20 ms timer (50 fps cap). Readout ext_pace.
 *
 * The sel and fmt dials act on the next refresh (one pipe-1 pass); fo_sel_now, fo_fmt_dial,
 * fo_sel_lo / fo_sel_hi (decimal segment address), fo_sel_oob, fo_cand_n_l10r and fo_cand_n_bgra
 * show the result. The DAL's own HUBP1 address (dal_p1_lo, dal_p1_hi, dal_p1_valid) is read once.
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
        @"p1_stage", @"p1_why", @"p1_hact", @"p1_vact",
        @"fo_sel_now", @"fo_fmt_dial", @"fo_cand_n_l10r", @"fo_cand_n_bgra", @"fo_sel_lo",
        @"fo_sel_hi", @"fo_sel_oob", @"dal_p1_lo", @"dal_p1_hi", @"dal_p1_valid",
        @"fo_flip", @"fo_fmt_hubp", @"fo_fmt_dpp",
        @"ext_pace", @"ext_paced", @"ext_vbltmo", @"ext_unread"
    };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        id v = diag[keys[i]];
        printf("  %-16s %s\n", [keys[i] UTF8String], v ? [[v description] UTF8String] : "ABSENT");
    }
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        if (argc != 2 && argc != 3) {
            fprintf(stderr, "usage: followdial state | off | on | sel <n> | fmt auto|l10r|bgra | flip on|off | pace on|off | vcnpower on|off\n");
            return 2;
        }
        NSString *verb = [NSString stringWithUTF8String:argv[1]];
        NSDictionary *set = nil;
        NSString *label = verb;
        if ([verb isEqualToString:@"off"] && argc == 2)
            set = @{ @"RBGPUFollow": @(0) };
        else if ([verb isEqualToString:@"on"] && argc == 2)
            set = @{ @"RBGPUFollow": @(1) };
        else if ([verb isEqualToString:@"state"] && argc == 2)
            set = nil;
        else if ([verb isEqualToString:@"pace"] && argc == 3 &&
                 (!strcmp(argv[2], "on") || !strcmp(argv[2], "off"))) {
            set = @{ @"RBGPUExtPace": @((uint32_t)(!strcmp(argv[2], "on"))) };
            label = [NSString stringWithFormat:@"pace %s", argv[2]];
        }
        else if ([verb isEqualToString:@"vcnpower"] && argc == 3 &&
                 (!strcmp(argv[2], "on") || !strcmp(argv[2], "off"))) {
            set = @{ @"RBGPUVcnPower": @((uint32_t)(!strcmp(argv[2], "on"))) };
            label = [NSString stringWithFormat:@"vcnpower %s", argv[2]];
        }
        else if ([verb isEqualToString:@"sel"] && argc == 3) {
            char *end = NULL;
            unsigned long n = strtoul(argv[2], &end, 10);
            if (end == argv[2] || *end != '\0' || n > 8) {
                fprintf(stderr, "sel takes 0..8 (0 newest, k the k-th newest accepted)\n");
                return 2;
            }
            set = @{ @"RBGPUFollowSel": @((uint32_t)n) };
            label = [NSString stringWithFormat:@"sel %lu", n];
        }
        else if ([verb isEqualToString:@"fmt"] && argc == 3) {
            NSString *f = [NSString stringWithUTF8String:argv[2]];
            uint32_t v;
            if ([f isEqualToString:@"auto"])      v = 0;
            else if ([f isEqualToString:@"l10r"]) v = 1;
            else if ([f isEqualToString:@"bgra"]) v = 2;
            else {
                fprintf(stderr, "fmt takes auto, l10r or bgra\n");
                return 2;
            }
            set = @{ @"RBGPUFollowFmt": @(v) };
            label = [NSString stringWithFormat:@"fmt %@", f];
        }
        else if ([verb isEqualToString:@"flip"] && argc == 3) {
            NSString *f = [NSString stringWithUTF8String:argv[2]];
            uint32_t v;
            if ([f isEqualToString:@"on"])       v = 1;
            else if ([f isEqualToString:@"off"]) v = 0;
            else {
                fprintf(stderr, "flip takes on or off\n");
                return 2;
            }
            set = @{ @"RBGPUFollowFlip": @(v) };
            label = [NSString stringWithFormat:@"flip %@", f];
        }
        else if (![verb isEqualToString:@"off"] && ![verb isEqualToString:@"on"] &&
                 ![verb isEqualToString:@"state"] && ![verb isEqualToString:@"sel"] &&
                 ![verb isEqualToString:@"fmt"] && ![verb isEqualToString:@"flip"]) {
            fprintf(stderr, "bad arguments\n");
            return 2;
        }
        else {
            fprintf(stderr, "bad arguments\n");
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
            printf("sent %s: IORegistryEntrySetCFProperties returned %#x\n", [label UTF8String], kr);
            sleep(2);
        }
        printState(peer);
        IOObjectRelease(peer);
    }
    return 0;
}
