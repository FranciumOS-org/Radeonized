/* 3bnd-gp: Apple's framebuffer saves the pointer position and applies it later.
 * How often is it applied, and by whom?
 *   sudo dtrace -s tools/curcommit.d     (move the pointer for 10 s) */
#pragma D option quiet
#pragma D option zdefs

uint64_t last;

dtrace:::BEGIN { printf("MOVE THE POINTER ON THE EXTERNAL SCREEN for 10 seconds...\n"); }

fbt::*setCursorState*:entry, fbt::*saveCursorPosition*:entry,
fbt::*commitCursorUpdates*:entry, fbt::*deferredCursorUpdate*:entry
{ @n[probefunc] = count(); }

fbt::*AmdFbPresenter*:entry, fbt::*AmdFbFlip*:entry, fbt::*VBL*:entry, fbt::*Vsync*:entry, fbt::*VSync*:entry
{ @p[probefunc] = count(); }

fbt::*commitCursorUpdates*:entry
{
    @gap = quantize(last ? (timestamp - last) / 1000000 : 0);
    last = timestamp;
    @who[stack(5)] = count();
}

tick-10s { exit(0); }

dtrace:::END
{
    printf("\n== pointer calls\n"); printa("%@8d  %s\n", @n);
    printf("\n== gap between applies, ms\n"); printa(@gap);
    trunc(@who, 4);
    printf("\n== who applies\n"); printa(@who);
    trunc(@p, 30);
    printf("\n== flip and vblank functions\n"); printa("%@8d  %s\n", @p);
}
