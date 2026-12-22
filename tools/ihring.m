/* SPDX-License-Identifier: MIT */
/* 3bnd-ft: ihring off|dry|trial|norearm|reg|on|state - RBGPUIhRing, needs root.  Apple's interrupt
 * ring: dry turns the ring on with its interrupt off; trial turns both on and the
 * plugin cuts them off within 5 s (src/common/rb_ihpass.h); norearm is the trial
 * without RPTR_REARM, reg the trial with Apple reading WPTR from the chip.
 * on is reg left running, job interrupts enabled with it, until off.
 * ih_rc is 0, or why the dial did nothing (rbgpu_ih_dial_body). */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    const char *verb = argc == 2 ? argv[1] : "";
    int v = !strcmp(verb, "trial") ? 2 : !strcmp(verb, "dry") ? 1 : !strcmp(verb, "off") ? 0
          : !strcmp(verb, "state") ? 3 : !strcmp(verb, "norearm") ? 4
          : !strcmp(verb, "reg") ? 5 : !strcmp(verb, "on") ? 6 : -1;
    if (v < 0) { fprintf(stderr, "usage: ihring off|dry|trial|norearm|reg|on|state\n"); return 2; }
    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) { fprintf(stderr, "no RembrandtGPUPeer\n"); return 1; }
    kern_return_t kr = IORegistryEntrySetCFProperties(
        peer, (__bridge CFDictionaryRef)@{ @"RBGPUIhRing": @(v) });
    printf("RBGPUIhRing %d -> 0x%x\n", v, kr);
    /* A refusal still prints: ih_rc says why. */
    /* The diag snapshot drops refreshes closer than 250 ms: ask once more. */
    usleep(400000);
    IORegistryEntrySetCFProperties(
        peer, (__bridge CFDictionaryRef)@{ @"RBGPUIhRing": @3 });
    usleep(600000);
    NSDictionary *d = CFBridgingRelease(IORegistryEntryCreateCFProperty(
        peer, CFSTR("RBGPUDiag"), kCFAllocatorDefault, 0));
    for (NSString *k in [[d allKeys] sortedArrayUsingSelector:@selector(compare:)]) {
        if ([k hasPrefix:@"ih_"]) {
            printf("  %-12s 0x%llx\n", k.UTF8String,
                   [(NSNumber *)d[k] unsignedLongLongValue]);
        }
    }
    IOObjectRelease(peer);
    return kr == KERN_SUCCESS ? 0 : 1;
}
