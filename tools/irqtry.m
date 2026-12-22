/* SPDX-License-Identifier: MIT */
/* 3bnd-fp: irqtry on|off|state - RBGPUIrqTry, needs root.  Per ring: why (0 ok,
 * see rb_irqtry.h), source, registered before, enable result, registered now. */
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    const char *verb = argc == 2 ? argv[1] : "";
    int v = !strcmp(verb, "on") ? 1 : !strcmp(verb, "off") ? 0
          : !strcmp(verb, "state") ? 2 : -1;
    if (v < 0) { fprintf(stderr, "usage: irqtry on|off|state\n"); return 2; }
    io_service_t peer = IOServiceGetMatchingService(
        kIOMainPortDefault, IOServiceMatching("RembrandtGPUPeer"));
    if (!peer) { fprintf(stderr, "no RembrandtGPUPeer\n"); return 1; }
    kern_return_t kr = IORegistryEntrySetCFProperties(
        peer, (__bridge CFDictionaryRef)@{ @"RBGPUIrqTry": @(v) });
    printf("RBGPUIrqTry %d -> 0x%x\n", v, kr);
    if (kr != KERN_SUCCESS) { return 1; }
    /* The diag snapshot drops refreshes closer than 250 ms: ask once more. */
    usleep(400000);
    IORegistryEntrySetCFProperties(
        peer, (__bridge CFDictionaryRef)@{ @"RBGPUIrqTry": @2 });
    usleep(600000);
    NSDictionary *d = CFBridgingRelease(IORegistryEntryCreateCFProperty(
        peer, CFSTR("RBGPUDiag"), kCFAllocatorDefault, 0));
    for (NSString *k in [[d allKeys] sortedArrayUsingSelector:@selector(compare:)]) {
        if ([k hasPrefix:@"irq"]) {
            printf("  %-12s 0x%llx\n", k.UTF8String,
                   [(NSNumber *)d[k] unsignedLongLongValue]);
        }
    }
    IOObjectRelease(peer);
    return 0;
}
