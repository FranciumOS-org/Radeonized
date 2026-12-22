#!/usr/sbin/dtrace -s
/*
 * Does the driver try to register its job-finished (timestamp) interrupt, and
 * what answer does it get? Read-only fbt probes. Run via tools/irqtrace.sh irqreg.
 */
#pragma D option quiet

BEGIN { printf("READY\n"); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDHWChannel*TimestampInterrupt*:entry
{ @n[probefunc] = count(); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDHWChannel*TimestampInterrupt*:return
{ @r[probefunc, (uint32_t)arg1 & 0xff] = count(); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDGraphicsAccelerator17registerInterrupt*:entry
{ @s[(uint32_t)arg1] = count(); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDGraphicsAccelerator17registerInterrupt*:return
{ @ret[(uint32_t)arg1] = count(); }

fbt::*HWChannel*submitCommandBuffer*:entry { @c["control: ring submits"] = count(); }

tick-30s { exit(0); }

END
{
    printa("C %@d called %s\n", @n);
    printa("C %@d %s returned %d\n", @r);
    printa("C %@d registerInterrupt source 0x%x\n", @s);
    printa("C %@d registerInterrupt returned 0x%x\n", @ret);
    printa("C %@d %s\n", @c);
}
