/* 3bnd-gp: why does the external pointer stutter? Per framebuffer: how often
 * setCursorState runs, the gap between runs, and how long each takes.
 *   sudo dtrace -s tools/curtrace.d      (move the pointer for 10 s) */
#pragma D option quiet
#pragma D option zdefs
#pragma D option dynvarsize=8m

uint64_t last[uintptr_t];
self uint64_t t;

dtrace:::BEGIN { printf("MOVE THE POINTER ON THE EXTERNAL SCREEN for 10 seconds...\n"); }

fbt::*setCursorState*:entry
{
    self->t = timestamp;
    @n[probemod, probefunc, arg0] = count();
}
fbt::*setCursorState*:entry /last[arg0]/
{
    @gap[probemod, arg0] = quantize((timestamp - last[arg0]) / 1000000);
}
fbt::*setCursorState*:entry { last[arg0] = timestamp; }
fbt::*setCursorState*:return /self->t/
{
    @dur[probemod] = quantize((timestamp - self->t) / 1000);
    self->t = 0;
}
fbt::*oveCursor*:entry, fbt::*cursor_lock*:entry, fbt::*set_cursor_position*:entry
{
    @other[probemod, probefunc] = count();
}

tick-10s { exit(0); }

dtrace:::END
{
    printf("\n== calls (module, function, object)\n"); printa("%@8d  %s %s %x\n", @n);
    printf("\n== gap between calls, ms\n"); printa(@gap);
    printf("\n== time per call, us\n"); printa(@dur);
    printf("\n== related\n"); printa("%@8d  %s %s\n", @other);
}
