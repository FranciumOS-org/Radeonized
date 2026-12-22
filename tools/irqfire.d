/* 3bnd-fr: do the ring interrupts fire, and do they reach the scheduler?
 * sudo sh tools/irqfire.sh */
#pragma D option quiet
dtrace:::BEGIN { printf("READY\n"); }
fbt:com.apple.kext.AMDRadeonX6000:*timeStampInterruptCallback*:entry { @n["ring interrupt handler"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*AMDSWScheduler*deferredCallback*:entry { @n["scheduler deferredCallback"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*AMDSWScheduler*checkTimestamps*:entry { @n["scheduler checkTimestamps"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*AMDSWScheduler*submitCommandBuffer*:entry { @n["submit"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*useTimestampInterrupts*:return { @u["useTimestampInterrupts returns", arg1 & 0xff] = count(); }
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptEvent*occurred*:entry { @n["AMD interrupt occurred (any source)"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdInterruptEvent*notifyCallback*:entry { @n["AMD interrupt notify"] = count(); }
profile:::tick-10s { exit(0); }
dtrace:::END { printa("%-36s %@d\n", @n); printa("%-36s %d  x%@d\n", @u); }
