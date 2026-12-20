/* 3bnd-dz: hardening predicates for the dial and diagnostic surfaces (pure C; shared
 * by the plugin, the framebuffer kext and hosttest).
 *
 *   rb_dial_key_owned(k)  a setProperties key this kext takes as a dial. Every dial
 *                         key starts "RB". A dictionary holding one is refused unless
 *                         the caller holds the administrator privilege; any other key
 *                         is left to the framework exactly as before.
 *
 *   rb_kptr_num(v)        a 64-bit value in the kernel virtual band. Staged diagnostic
 *                         numbers in this band are published as 0 by default.
 *
 *   rb_kptr_text_scrub(s) replaces kernel-address-shaped hex (an optional "0x", then a
 *                         run of at least 14 hex digits starting "ffffff") with
 *                         "<kptr>", in place. Output is never longer than input.
 *
 * All three are switched off together by the debug boot-arg -rbgpudbgptr, which the
 * callers read and this header does not. Hooks run these under a spin lock, so they
 * neither allocate nor block. */
#ifndef RB_AUTHZ_H
#define RB_AUTHZ_H

#include <stddef.h>
#include <stdint.h>

#define RB_KPTR_FLOOR 0xffffff0000000000ull   /* kernel virtual band, rule 19 */
#define RB_KPTR_CEIL  0xffffffff00000000ull   /* below the 32-bit sentinels */

static inline int rb_dial_key_owned(const char *k)
{
    return k != NULL && k[0] == 'R' && k[1] == 'B';
}

static inline int rb_kptr_num(uint64_t v)
{
    return v >= RB_KPTR_FLOOR && v < RB_KPTR_CEIL;
}

static inline int rb_kptr_hexch(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static inline int rb_kptr_isff(char c)
{
    return c == 'f' || c == 'F';
}

/* Scrubs in place. Returns the number of addresses replaced. */
static inline unsigned rb_kptr_text_scrub(char *s)
{
    char *w = s;
    const char *r = s;
    unsigned hits = 0;

    if (s == NULL) { return 0u; }
    while (*r != '\0') {
        const char *p = r;
        size_t run = 0;
        int ok = 0;

        if (r[0] == '0' && (r[1] == 'x' || r[1] == 'X')) { p = r + 2; }
        if (rb_kptr_isff(p[0]) && rb_kptr_isff(p[1]) && rb_kptr_isff(p[2]) &&
            rb_kptr_isff(p[3]) && rb_kptr_isff(p[4]) && rb_kptr_isff(p[5])) {
            ok = 1;
        }
        if (ok) {
            while (rb_kptr_hexch(p[run])) { run++; }
            ok = run >= 14u;
        }
        if (ok) {
            const char *tag = "<kptr>";
            while (*tag) { *w++ = *tag++; }
            r = p + run;
            hits++;
            continue;
        }
        *w++ = *r++;
    }
    *w = '\0';
    return hits;
}

#endif /* RB_AUTHZ_H */
