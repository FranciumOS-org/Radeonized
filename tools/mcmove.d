/* What is glrdAMD_RenderVertexArray copying, and what makes it slow?
 * Entry probes and a sampler only: memmove's return probe never fires.
 *   sudo dtrace -p <java pid> -s tools/mcmove.d -o build/mcmove.txt */
#pragma D option quiet
#pragma D option dynvarsize=64m
#pragma D option aggsize=8m
pid$target:AMDRadeonX6000GLDriver:glrdAMD_RenderVertexArray:entry { self->r = 1; self->n = 0; @draws = count(); }
pid$target:AMDRadeonX6000GLDriver:glrdAMD_RenderVertexArray:return { self->r = 0; }
pid$target:libsystem_platform.dylib:*memmove*:entry /self->r/
{
    self->d = arg0; self->s = arg1; self->n = arg2;
    @copies = count(); @bytes = sum(arg2); @size = quantize(arg2);
    @site[ucaller] = count();
    @srcb[arg1 >> 16] = sum(arg2); @dstb[arg0 >> 16] = sum(arg2);
}
/* where the time goes; len/src/dst are of the latest copy */
profile-1999 /pid == $target && self->r/
{
    @where[umod(arg1)] = count();
    @tsite[umod(arg1), self->n, self->s >> 16, self->d >> 16] = count();
    @stk[ustack(2)] = count();
}
tick-5s { exit(0); }
END {
    printa("draws %@d\n", @draws); printa("copies %@d\n", @copies); printa("bytes %@d\n", @bytes);
    printa(@size);
    printa("in %A samples %@d\n", @where);
    trunc(@site, 8); printa("copy called from %A count %@d\n", @site);
    trunc(@tsite, 12); printa("in %A lastlen %d src 0x%x0000 dst 0x%x0000 samples %@d\n", @tsite);
    trunc(@stk, 8); printa(@stk);
    trunc(@srcb, 8); trunc(@dstb, 8);
    printa("src 0x%x0000 bytes %@d\n", @srcb); printa("dst 0x%x0000 bytes %@d\n", @dstb);
}
