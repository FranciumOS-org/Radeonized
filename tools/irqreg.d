#!/usr/sbin/dtrace -s
/*
 * Who is asked to register the job-finished (timestamp) interrupt, and what
 * answer comes back? Registration runs at power-on, so sleep and wake the Mac
 * inside the window. Read-only.  sudo sh tools/irqtrace.sh irqreg
 */
#pragma D option quiet
/* only to switch off the deadman, which would abort across a sleep */
#pragma D option destructive

BEGIN { printf("READY\n"); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDHardware16enableInterrupts*:entry
{ printf("C enableInterrupts\n"); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDHWChannel*TimestampInterrupt*:entry
{ @n[probefunc] = count(); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDGraphicsAccelerator17registerInterrupt*:entry
{ self->src = (uint32_t)arg1; }

fbt:com.apple.kext.AMDRadeonX6000:*AMDGraphicsAccelerator17registerInterrupt*:return
{ printf("C accel registerInterrupt source=0x%x returned 0x%x\n", self->src, (uint32_t)arg1); }

fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdRadeonFramebuffer24registerForInterruptType*:entry
{ self->t = (uint32_t)arg1; }

fbt:com.apple.kext.AMDRadeonX6000Framebuffer:*AmdRadeonFramebuffer24registerForInterruptType*:return
{ printf("C AMD framebuffer register type=0x%x returned 0x%x\n", self->t, (uint32_t)arg1); }

tick-150s { exit(0); }

END { printa("C %@d called %s\n", @n); }
