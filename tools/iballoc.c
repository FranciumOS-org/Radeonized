/* iballoc.c - 3bnd-gs: log each IOAccelResourceCreate (args, return, callers)
 * of one process, to see how Metal allocates its command buffers.
 *   clang -dynamiclib -undefined dynamic_lookup tools/iballoc.c -o build/out/iballoc.dylib
 *   DYLD_INSERT_LIBRARIES=build/out/iballoc.dylib build/out/ibwhere */
#include <execinfo.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int IOAccelResourceCreate(void *, void *, unsigned long, void *, void *, void *);

static void *log_create(void *a, const uint32_t *args, unsigned long len, void *d, void *e, void *f) {
    void *(*real)(void *, const uint32_t *, unsigned long, void *, void *, void *) =
        (void *)IOAccelResourceCreate;
    fprintf(stderr, "CREATE len=%lu args:", len);
    for (unsigned i = 0; args && i < len / 4; i++) if (args[i]) fprintf(stderr, " %x:%x", i * 4, args[i]);
    /* experiment: IBALLOC_SET=byteoffset:value rewrites one arg byte */
    static uint8_t copy[4096];
    const char *set = getenv("IBALLOC_SET");
    unsigned off, val;
    if (set && args && len <= sizeof copy && sscanf(set, "%x:%x", &off, &val) == 2 && off < len) {
        memcpy(copy, args, len);
        fprintf(stderr, " [set %x %x->%x]", off, copy[off], val);
        copy[off] = (uint8_t)val;
        args = (const uint32_t *)copy;
    }
    void *r = real(a, args, len, d, e, f);
    fprintf(stderr, "\n  -> %p\n", r);
    void *bt[10];
    int n = backtrace(bt, 10);
    char **s = backtrace_symbols(bt, n);
    for (int i = 1; s && i < n; i++) fprintf(stderr, "  %s\n", s[i]);
    free(s);
    return r;
}
__attribute__((used, section("__DATA,__interpose"))) static struct { const void *n, *o; }
    interpose = { (const void *)log_create, (const void *)IOAccelResourceCreate };
