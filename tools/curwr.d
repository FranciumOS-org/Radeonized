/* 3bnd-gp: every register the DAL writes while the external pointer moves
 * (our hooks' args: self, encoded register, value).
 *   sudo dtrace -s tools/curwr.d         (move the pointer for 10 s) */
#pragma D option quiet
#pragma D option zdefs
#pragma D option dynvarsize=8m

uint64_t last[uint32_t];

dtrace:::BEGIN { printf("MOVE THE POINTER ON THE EXTERNAL SCREEN for 10 seconds...\n"); }

fbt::*hooked_dal_w?_2ph*:entry, fbt::*hooked_dal_atomw_2pj*:entry
{
    @probe[probefunc] = count();
    @reg[(uint32_t)arg1] = count();
}
/* the pointer position (dword 0x3c18) and cursor lock (0x9518), either encoding */
fbt::*hooked_dal_w?_2ph*:entry, fbt::*hooked_dal_atomw_2pj*:entry
/(uint32_t)arg1 == 0x3c18 || (uint32_t)arg1 == 0xf060/
{
    @gap = quantize(last[1] ? (timestamp - last[1]) / 1000000 : 0);
    last[1] = timestamp;
}
fbt::*hooked_dal_w?_2ph*:entry, fbt::*hooked_dal_atomw_2pj*:entry
/(uint32_t)arg1 == 0x9518 || (uint32_t)arg1 == 0x25460/
{ @lock[(uint32_t)arg2] = count(); }

fbt::*setCursorState*:entry { @calls = count(); }

tick-10s { exit(0); }

dtrace:::END
{
    printf("\n== setCursorState calls"); printa(@calls);
    printf("\n== hook calls\n"); printa("%@8d  %s\n", @probe);
    printf("\n== gap between position writes, ms\n"); printa(@gap);
    printf("\n== cursor lock values written\n"); printa("%@8d  val %x\n", @lock);
    trunc(@reg, 40);
    printf("\n== registers written (count, encoded register)\n"); printa("%@8d  %x\n", @reg);
}
