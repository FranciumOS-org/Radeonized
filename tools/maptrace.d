#!/usr/sbin/dtrace -s
/*
 * Why does IOAccelResource2::map() return false for a window's depth buffer?
 * Prints every call made under a FAILED map(), nothing for good ones.
 * Read-only fbt probes.
 *   sudo dtrace -Z -s tools/maptrace.d -o build/maptrace.txt \
 *       -c "sudo -u $USER $PWD/build/out/gldraw 7"
 */
#pragma D option quiet
#pragma D option bufsize=16m
#pragma D option specsize=4m
#pragma D option nspec=8
#pragma D option flowindent

BEGIN
{
    shown = 0;
    good = 0;
}

fbt::_ZN16IOAccelResource23mapEv:entry
/execname == "gldraw" && shown < 3/
{
    self->spec = speculation();
    speculate(self->spec);
    printf("map res=%p type=0x%x index=%d flags=0x%x\n", (void *)arg0,
           *(uint8_t *)(arg0 + 0x14), *(int32_t *)(arg0 + 0x100),
           *(uint32_t *)(arg0 + 0x108));
}

fbt:com.apple.iokit.IOAcceleratorFamily2::entry,
fbt:com.apple.kext.AMDRadeonX6000::entry,
fbt:mach_kernel:*IOMemory*:entry,
fbt:mach_kernel:*IOAccel*:entry
/self->spec && probefunc != "_ZN16IOAccelResource23mapEv"/
{
    speculate(self->spec);
    printf("(%x, %x, %x, %x)\n", arg0, arg1, arg2, arg3);
}

fbt:com.apple.iokit.IOAcceleratorFamily2::return,
fbt:com.apple.kext.AMDRadeonX6000::return,
fbt:mach_kernel:*IOMemory*:return,
fbt:mach_kernel:*IOAccel*:return
/self->spec && probefunc != "_ZN16IOAccelResource23mapEv"/
{
    speculate(self->spec);
    printf("= %x (at +%x)\n", arg1, arg0);
}

fbt::_ZN16IOAccelResource23mapEv:return
/self->spec && (arg1 & 0xff) == 0/
{
    speculate(self->spec);
    printf("map FAILED\n");
}

fbt::_ZN16IOAccelResource23mapEv:return
/self->spec && (arg1 & 0xff) == 0/
{
    commit(self->spec);
    self->spec = 0;
    shown++;
}

fbt::_ZN16IOAccelResource23mapEv:return
/self->spec && (arg1 & 0xff) != 0/
{
    discard(self->spec);
    self->spec = 0;
    good++;
}

END
{
    printf("\nfailed maps shown %d, good maps %d\n", shown, good);
}
