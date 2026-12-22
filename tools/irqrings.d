/* 3bnd-fp: read each scheduler ring's channel: what irqtry would call.
   sudo dtrace -s tools/irqrings.d -o build/irqrings.txt ; read-only. */
#pragma D option quiet

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
{
	this->a = *(uint64_t *)(arg0 + 0x58);
	this->n = *(uint64_t *)(arg0 + 0x60);
	printf("rings %d\n", (int)this->n);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 0/
{
	this->c = *(uint64_t *)(this->a + 0 * 0x98 + 8);
	printf("ring 0 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 0 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 1/
{
	this->c = *(uint64_t *)(this->a + 1 * 0x98 + 8);
	printf("ring 1 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 1 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 2/
{
	this->c = *(uint64_t *)(this->a + 2 * 0x98 + 8);
	printf("ring 2 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 2 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 3/
{
	this->c = *(uint64_t *)(this->a + 3 * 0x98 + 8);
	printf("ring 3 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 3 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 4/
{
	this->c = *(uint64_t *)(this->a + 4 * 0x98 + 8);
	printf("ring 4 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 4 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 5/
{
	this->c = *(uint64_t *)(this->a + 5 * 0x98 + 8);
	printf("ring 5 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 5 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 6/
{
	this->c = *(uint64_t *)(this->a + 6 * 0x98 + 8);
	printf("ring 6 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 6 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 7/
{
	this->c = *(uint64_t *)(this->a + 7 * 0x98 + 8);
	printf("ring 7 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 7 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
{
	exit(0);
}

tick-5s
{
	printf("no checkTimestamps in 5 s\n");
	exit(1);
}
