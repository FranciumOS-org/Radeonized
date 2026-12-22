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
/this->n > 8/
{
	this->c = *(uint64_t *)(this->a + 8 * 0x98 + 8);
	printf("ring 8 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 8 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 9/
{
	this->c = *(uint64_t *)(this->a + 9 * 0x98 + 8);
	printf("ring 9 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 9 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 10/
{
	this->c = *(uint64_t *)(this->a + 10 * 0x98 + 8);
	printf("ring 10 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 10 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 11/
{
	this->c = *(uint64_t *)(this->a + 11 * 0x98 + 8);
	printf("ring 11 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 11 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 12/
{
	this->c = *(uint64_t *)(this->a + 12 * 0x98 + 8);
	printf("ring 12 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 12 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 13/
{
	this->c = *(uint64_t *)(this->a + 13 * 0x98 + 8);
	printf("ring 13 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 13 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 14/
{
	this->c = *(uint64_t *)(this->a + 14 * 0x98 + 8);
	printf("ring 14 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 14 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 15/
{
	this->c = *(uint64_t *)(this->a + 15 * 0x98 + 8);
	printf("ring 15 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 15 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 16/
{
	this->c = *(uint64_t *)(this->a + 16 * 0x98 + 8);
	printf("ring 16 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 16 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 17/
{
	this->c = *(uint64_t *)(this->a + 17 * 0x98 + 8);
	printf("ring 17 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 17 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 18/
{
	this->c = *(uint64_t *)(this->a + 18 * 0x98 + 8);
	printf("ring 18 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 18 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 19/
{
	this->c = *(uint64_t *)(this->a + 19 * 0x98 + 8);
	printf("ring 19 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 19 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 20/
{
	this->c = *(uint64_t *)(this->a + 20 * 0x98 + 8);
	printf("ring 20 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 20 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 21/
{
	this->c = *(uint64_t *)(this->a + 21 * 0x98 + 8);
	printf("ring 21 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 21 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 22/
{
	this->c = *(uint64_t *)(this->a + 22 * 0x98 + 8);
	printf("ring 22 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 22 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 23/
{
	this->c = *(uint64_t *)(this->a + 23 * 0x98 + 8);
	printf("ring 23 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 23 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 24/
{
	this->c = *(uint64_t *)(this->a + 24 * 0x98 + 8);
	printf("ring 24 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 24 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 25/
{
	this->c = *(uint64_t *)(this->a + 25 * 0x98 + 8);
	printf("ring 25 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 25 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 26/
{
	this->c = *(uint64_t *)(this->a + 26 * 0x98 + 8);
	printf("ring 26 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 26 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 27/
{
	this->c = *(uint64_t *)(this->a + 27 * 0x98 + 8);
	printf("ring 27 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 27 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 28/
{
	this->c = *(uint64_t *)(this->a + 28 * 0x98 + 8);
	printf("ring 28 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 28 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 29/
{
	this->c = *(uint64_t *)(this->a + 29 * 0x98 + 8);
	printf("ring 29 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 29 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 30/
{
	this->c = *(uint64_t *)(this->a + 30 * 0x98 + 8);
	printf("ring 30 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 30 && this->c >= 0xffffff7f80000000/
{
	this->v = *(uint64_t *)this->c;
	printf("  source 0x%x registered %d enables %d\n", *(uint32_t *)(this->c + 0xa8), *(uint8_t *)(this->c + 0x88), *(uint32_t *)(this->c + 0x98));
	printf("  vtable %a\n", this->v);
	printf("  0x220 %a\n  0x228 %a\n", *(uint64_t *)(this->v + 0x220), *(uint64_t *)(this->v + 0x228));
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 31/
{
	this->c = *(uint64_t *)(this->a + 31 * 0x98 + 8);
	printf("ring 31 ch %p\n", this->c);
}

fbt::_ZN29AMDRadeonX6000_AMDSWScheduler15checkTimestampsEv:entry
/this->n > 31 && this->c >= 0xffffff7f80000000/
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
