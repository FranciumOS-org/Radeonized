/* 3bnd-ft: watch Apple's interrupt ring in memory while tools/ihwatch.sh turns
 * it on.  Offsets: AmdInterruptManager+0x28 irqlib, +0x10 lib, +0x4488 hw; ring 0
 * at hw+0x10 (base +0, entries +0x2c, write-back pointer +0x48).  An entry is 32
 * bytes: dword 0 = client | source << 8 | ring << 16. */
#pragma D option quiet
#pragma D option bufsize=4m

BEGIN { printf("READY\n"); }

fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptManager14wakeInterrupts*:entry
{
    lib = *(uint64_t *)(*(uint64_t *)(arg0 + 0x28) + 0x10);
    hw = *(uint64_t *)(lib + 0x4488);
    base = *(uint64_t *)(hw + 0x10);
    wb = *(uint64_t *)(hw + 0x58);
    seen = 0;
    printf("wake: ring %p phys %x entries %d\n", base, *(uint64_t *)(hw + 0x18), *(uint32_t *)(hw + 0x3c));
}
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptManager7handler*:entry { @n["MSI handler"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptEvent15callbackHandler*:entry { @n["event callback"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*timeStampInterruptCallback*:entry { @n["ring timestamp callback"] = count(); }

tick-200ms
/base && seen < 40 && *(uint32_t *)(base + seen * 32)/
{
    this->d = *(uint32_t *)(base + seen * 32);
    printf("entry %d: client %x source %x ring %x  (%x)\n", seen, this->d & 0xff,
           (this->d >> 8) & 0xff, (this->d >> 16) & 0xff, this->d);
    seen++;
}
tick-1s /base/ { printf("write-back pointer %x\n", *(uint32_t *)wb); printa("  %-26s %@d\n", @n); }
