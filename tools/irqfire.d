/* 3bnd-fr: do the ring interrupts fire, and do they reach the scheduler?
 * sudo sh tools/irqfire.sh */
#pragma D option quiet
dtrace:::BEGIN { printf("READY\n"); }
fbt:com.apple.kext.AMDRadeonX6000:*timeStampInterruptCallback*:entry { @n["ring interrupt handler"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*timestampUpdated*:entry { @n["timestampUpdated"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*AMDSWScheduler*deferredCallback*:entry { @n["scheduler deferredCallback"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*AMDSWScheduler*checkTimestamps*:entry { @n["scheduler checkTimestamps"] = count(); }
/* AmdInterruptEvent +0x18 -> InterruptInfo; u32 type at 0. */
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptEvent8doEnable*:entry {
    @on[*(uint32_t *)*(uintptr_t *)(arg0 + 0x18)] = count(); }
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptEvent9doDisable*:entry {
    @off[*(uint32_t *)*(uintptr_t *)(arg0 + 0x18)] = count(); }
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptEvent*notifyCallback*:entry {
    @f[*(uint32_t *)*(uintptr_t *)(arg0 + 0x18)] = count(); }
/* the PCI MSI handler itself, and every event it dispatches */
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptManager7handler*:entry { @n["MSI handler (any GPU interrupt)"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptEvent15callbackHandler*:entry { @n["event callbackHandler"] = count(); }
profile:::tick-20s { exit(0); }
dtrace:::END {
    printa("%-36s %@d\n", @n);
    printa("hardware enable  type %#10x  x%@d\n", @on);
    printa("hardware disable type %#10x  x%@d\n", @off);
    printa("interrupt fired  type %#10x  x%@d\n", @f);
}
