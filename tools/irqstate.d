#!/usr/sbin/dtrace -s
/*
 * Read each ring's interrupt state as it submits. Read-only.
 * AMDHWChannel: +0x88 registered, +0x90 handle, +0x98 enable count,
 * +0xa8 timestamp IRQ source.  sudo sh tools/irqtrace.sh irqstate
 */
#pragma D option quiet

BEGIN { printf("READY\n"); }

fbt::*HWChannel*submitCommandBuffer*:entry
{
    this->c = arg0;
    @n[probefunc, this->c,
       *(uint8_t *)(this->c + 0x88),
       *(uint64_t *)(this->c + 0x90) != 0,
       *(uint32_t *)(this->c + 0x98),
       *(uint32_t *)(this->c + 0xa8)] = count();
}

tick-30s { exit(0); }

END { printa("C %@d %s ch=%p registered=%d handle=%d enables=%u source=0x%x\n", @n); }
