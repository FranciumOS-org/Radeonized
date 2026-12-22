/* 3bnd-gv: does a plug or unplug reach Apple's driver?
 *   sudo dtrace -Z -s tools/hpdtrace.d -o build/hpdtrace.txt
 * Then plug the monitor in, wait 5 s, unplug it, wait 5 s. Ends after 40 s.
 * setCursorState is the positive control: move the pointer. */
#pragma D option quiet
#pragma D option zdefs

uint64_t t0;

fbt::*Hotplug*:entry, fbt::*HotPlug*:entry, fbt::*detectLink*:entry,
fbt::*hpd*:entry, fbt::*Hpd*:entry, fbt::*setCursorState*:entry
{
    @n[probefunc] = count();
}

fbt::*AmdHotplugInterrupt6handle*:entry, fbt::*handleHotPlug*:entry, fbt::*detectLink*:entry
{
    printf("%d ms  %s\n", (timestamp - t0) / 1000000, probefunc);
}

BEGIN { t0 = timestamp; }
profile:::tick-40s { exit(0); }
END { printa("%@8d  %s\n", @n); }
