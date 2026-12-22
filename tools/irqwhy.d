/* 3bnd-fp: follow one refused registerInterrupt: which framebuffer is asked and
 * what each step returns.  Read-only.  sudo sh tools/irqwhy.sh */
#pragma D option quiet

BEGIN { printf("READY\n"); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDGraphicsAccelerator17registerInterrupt*:entry
/n < 3/
{
	n++;
	self->in = 1;
	printf("register source 0x%x displayMachine %p\n", (uint32_t)arg1,
	    *(uint64_t *)(arg0 + 0x378));
}

fbt:com.apple.iokit.IOAcceleratorFamily2::entry,
fbt:com.apple.kext.AMDRadeonX6000Framebuffer::entry,
fbt:com.apple.iokit.IOGraphicsFamily::entry
/self->in/
{ printf("  > %s`%s\n", probemod, probefunc); }

fbt:com.apple.iokit.IOAcceleratorFamily2::return,
fbt:com.apple.kext.AMDRadeonX6000Framebuffer::return,
fbt:com.apple.iokit.IOGraphicsFamily::return
/self->in/
{ printf("  < %s = 0x%llx\n", probefunc, (uint64_t)arg1); }

/* a returned kernel object: name its class by its vtable */
fbt:com.apple.iokit.IOAcceleratorFamily2::return
/self->in && (uint64_t)arg1 >= 0xffffff8000000000/
{ printf("    object, vtable %a\n", *(uint64_t *)arg1); }

fbt:com.apple.kext.AMDRadeonX6000:*AMDGraphicsAccelerator17registerInterrupt*:return
/self->in/
{
	printf("register returns 0x%x\n", (uint32_t)arg1);
	self->in = 0;
}

tick-8s { exit(0); }
