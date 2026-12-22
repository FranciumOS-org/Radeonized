#!/usr/sbin/dtrace -s
/*
 * Does any GPU interrupt function run at all? Read-only fbt counts.
 *   sudo dtrace -Z -s tools/irqtrace.d -o build/irqtrace.txt -c <load program>
 * The kernel's own dispatch for the GPU's event sources is the positive control.
 */
#pragma D option quiet

fbt:com.apple.kext.AMDSupport:*nterrupt*:entry,
fbt:com.apple.kext.AMDSupport:*IRQ*:entry,
fbt:com.apple.kext.AMDRadeonX6000:*nterrupt*:entry,
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*nterrupt*:entry,
fbt:com.apple.kext.AMDRadeonX6800HWLibs:*nterrupt*:entry
{
    @n[probemod, probefunc] = count();
}

BEGIN { printf("READY\n"); }

fbt::*AMDSWScheduler*submitCommandBuffer*:entry { @c["control: jobs submitted"] = count(); }

fbt::*IOInterruptEventSource*checkForWork*:entry { @c["control: event source dispatch"] = count(); }

tick-30s { exit(0); }

END
{
    printa("C %@d %s %s\n", @n);
    printa("C %@d %s\n", @c);
}
