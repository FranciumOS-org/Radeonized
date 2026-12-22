/* 3bnd-fv: what stalls when the windows come back (tools/animwatch.sh).
 * T lines: per 100 ms.  W: WindowServer off the CPU over 8 ms, total ms by the
 * kernel stack it slept in.  S: GPU-driver waits over 4 ms. */
#pragma D option quiet
#pragma D option bufsize=8m
#pragma D option aggsize=16m
#pragma D option dynvarsize=16m
#pragma D option aggsortkey

BEGIN { start = timestamp; printf("READY\n"); }

profile-997 /execname == "WindowServer"/
{
    @t[(timestamp - start) / 100000000, "ws_cpu"] = count();
    @wsk[stack(12)] = count();
    @wsu[ustack(10)] = count();
}
profile-997 /pid != 0/ { @cpu[execname] = count(); }

sched:::off-cpu /execname == "WindowServer"/ { self->off = timestamp; }
sched:::on-cpu /self->off && timestamp - self->off > 8000000/
{
    @w[stack(16)] = sum((timestamp - self->off) / 1000000);
    @wn[stack(16)] = count();
    @t[(timestamp - start) / 100000000, "ws_sleep>8ms"] = count();
}
sched:::on-cpu /self->off/ { self->off = 0; }

fbt:com.apple.iokit.IOAcceleratorFamily2:*wait*:entry,
fbt:com.apple.iokit.IOAcceleratorFamily2:*finish*:entry,
fbt:com.apple.kext.AMDRadeonX6000:*wait*:entry,
fbt:com.apple.kext.AMDRadeonX6000:*finish*:entry
{ self->in[probefunc] = timestamp; }
fbt:com.apple.iokit.IOAcceleratorFamily2:*wait*:return,
fbt:com.apple.iokit.IOAcceleratorFamily2:*finish*:return,
fbt:com.apple.kext.AMDRadeonX6000:*wait*:return,
fbt:com.apple.kext.AMDRadeonX6000:*finish*:return
/self->in[probefunc] && timestamp - self->in[probefunc] > 4000000/
{
    @sn[probefunc, execname] = count();
    @sm[probefunc, execname] = max((timestamp - self->in[probefunc]) / 1000000);
    @t[(timestamp - start) / 100000000, "drv_wait>4ms"] = count();
}
fbt:com.apple.iokit.IOAcceleratorFamily2:*wait*:return,
fbt:com.apple.iokit.IOAcceleratorFamily2:*finish*:return,
fbt:com.apple.kext.AMDRadeonX6000:*wait*:return,
fbt:com.apple.kext.AMDRadeonX6000:*finish*:return
/self->in[probefunc]/ { self->in[probefunc] = 0; }

/* which display-pipe and memory calls happen at all */
fbt:com.apple.iokit.IOAcceleratorFamily2:*DisplayPipe*:entry { @p[probefunc] = count(); }
fbt:com.apple.iokit.IOAcceleratorFamily2:*submit*:entry { @t[(timestamp - start) / 100000000, "submit"] = count(); }
fbt:com.apple.iokit.IOAcceleratorFamily2:*newResource*:entry,
fbt:com.apple.iokit.IOAcceleratorFamily2:*new_resource*:entry { @t[(timestamp - start) / 100000000, "new_resource"] = count(); }
fbt:com.apple.iokit.IOAcceleratorFamily2:*pageoff*:entry { @t[(timestamp - start) / 100000000, "pageoff"] = count(); }
fbt:com.apple.kext.AMDRadeonX6000:*timeStampInterruptCallback*:entry { @t[(timestamp - start) / 100000000, "gpu_done_irq"] = count(); }

tick-30s { exit(0); }

END
{
    printf("== timeline (100 ms bucket, what, count)\n");
    printa("T %4d %-14s %@d\n", @t);
    printf("== driver waits over 4 ms (function, process, count / max ms)\n");
    printa("S %-60s %-20s %@d %@d\n", @sn, @sm);
    trunc(@w, 10); trunc(@wsk, 10); trunc(@wsu, 14); trunc(@cpu, 12); trunc(@p, 30);
    printf("== WindowServer sleeps over 8 ms, total ms by stack\n");
    printa(@w);
    printf("== WindowServer kernel stacks on CPU\n");
    printa(@wsk);
    printf("== WindowServer user stacks on CPU\n");
    printa(@wsu);
    printf("== CPU samples by process\n");
    printa("C %-24s %@d\n", @cpu);
    printf("== display pipe calls\n");
    printa("P %-90s %@d\n", @p);
}
