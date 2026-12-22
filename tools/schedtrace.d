#!/usr/sbin/dtrace -s
/*
 * What moves the GPU software scheduler, and when. Read-only fbt probes.
 *   sudo dtrace -Z -s tools/schedtrace.d -o build/schedtrace.txt -c <load program>
 */
#pragma D option quiet
#pragma D option bufsize=16m

fbt::*AMDSWScheduler*:entry,
fbt::*HWChannel*submitCommandBuffer*:entry,
fbt::*interruptHandler*:entry
{
    @who[probefunc, sym(caller)] = count();
}

fbt::*AMDSWScheduler*submitCommandBuffer*:entry /n++ < 6000/ { printf("T %d SWsubmit\n", timestamp / 1000); }
fbt::*HWChannel*submitCommandBuffer*:entry     /n++ < 6000/ { printf("T %d HWsubmit\n", timestamp / 1000); }
fbt::*AMDSWScheduler*advance*:entry            /n++ < 6000/ { printf("T %d advance\n", timestamp / 1000); }
fbt::*AMDSWScheduler*deferredCallback*:entry   /n++ < 6000/ { printf("T %d deferred\n", timestamp / 1000); }
fbt::*AMDSWScheduler*checkTimestamps*:entry    /n++ < 6000/ { printf("T %d checkTS\n", timestamp / 1000); }
fbt::*interruptHandler*:entry                  /n++ < 6000/ { printf("T %d irq %s\n", timestamp / 1000, probefunc); }

tick-30s { exit(0); }

END { printa("C %@d %s <- %a\n", @who); }
