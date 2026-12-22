/* 3bnd-ft: watch Apple's interrupt ring in memory while tools/ihwatch.sh turns
 * it on.  Offsets: AmdInterruptManager+0x28 irqlib, +0x10 lib, +0x4488 hw; ring 0
 * at hw+0x10 (base +0, entries +0x2c, write-back pointer +0x48).  An entry is 32
 * bytes: dword 0 = client | source << 8 | ring << 16.  One slot a tick, so up to
 * the first 4000; slots left over from an earlier run this boot count too. */
#pragma D option quiet
#pragma D option bufsize=4m

BEGIN { printf("READY\n"); }

fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptManager14wakeInterrupts*:entry
{
    lib = *(uint64_t *)(*(uint64_t *)(arg0 + 0x28) + 0x10);
    hw = *(uint64_t *)(lib + 0x4488);
    base = *(uint64_t *)(hw + 0x10);
    slots = *(uint32_t *)(hw + 0x3c);
    seen = 0;
    printf("wake: ring %p phys %x entries %d\n", base, *(uint64_t *)(hw + 0x18), slots);
}
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptEvent15callbackHandler*:entry { @n["event callback"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*timeStampInterruptCallback*:entry { @n["ring timestamp callback"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*checkTimestamps*:entry { @n["checkTimestamps (poll or interrupt)"] = count(); }

tick-1ms
/base && seen < slots && seen < 4000 && *(uint32_t *)(base + seen * 32)/
{
    this->d = *(uint32_t *)(base + seen * 32);
    @e[this->d & 0xff, (this->d >> 8) & 0xff] = count();
    seen++;
}

END
{
    printf("ring entries by client, source:\n");
    printa("  client %2x source %2x  %@d\n", @e);
    printf("calls:\n");
    printa("  %-36s %@d\n", @n);
}
