/* tools/pipe1_src.d - 3bnd-dh: READ-ONLY recorder for the pipe-1 surface source.
 *
 * Run it against WindowServer (never attach lldb, never kill it):
 *     sudo dtrace -q -p "$(ps -axo pid,comm | awk '/WindowServer/ {print $1; exit}')" -s tools/pipe1_src.d
 * It runs for 5 s and prints, per (display connection, flip size), how many display-pipe
 * transactions WindowServer submitted through IOConnectCallStructMethod selector 8, and
 * per buffer slot. Transaction layout (measured, journal 3bnd-dh): the 280-byte input
 * holds, at byte 48, the width and height as two float32 (low = width). 1920x1080 is
 * 0x4487000044f00000 (the laptop, pipe 0). 1280x720 is 0x4434000044a00000 (the MSI).
 * Byte 32 is a slot word (values 1, 2 and 0xc were seen on the laptop; its meaning is not
 * established), byte 16 the transaction counter. A line with the MSI size appears only
 * if WindowServer ever flips to the MSI;
 * none did in journal 3bnd-dh, so an empty MSI line is the expected result there.
 *
 * It reads copyin() of the caller's input buffer and nothing else. No probe writes. */

#pragma D option quiet

pid$target:IOKit:IOConnectCallStructMethod:entry
/arg1 == 8 && arg3 >= 56 && arg2 != 0/
{
    @size[arg0, *(uint64_t *)copyin(arg2 + 48, 8)] = count();
    @slot[*(uint64_t *)copyin(arg2 + 32, 8)] = count();
}

pid$target:IOKit:IOConnectCallStructMethod:entry
/arg1 == 8 && arg3 >= 56 && arg2 != 0 && *(uint64_t *)copyin(arg2 + 48, 8) == 0x4434000044a00000/
{
    printf("MSI-SIZED flip conn=%x slot=%llx counter=%llx\n", arg0,
        *(uint64_t *)copyin(arg2 + 32, 8), *(uint64_t *)copyin(arg2 + 16, 8));
}

tick-5s
{
    printf("display-pipe transactions by connection and size (float bits; 4487000044f00000 = 1920x1080, 4434000044a00000 = 1280x720):\n");
    printa("  conn %x size %llx : %@d\n", @size);
    printf("buffer slot values:\n");
    printa("  slot %llx : %@d\n", @slot);
    exit(0);
}
