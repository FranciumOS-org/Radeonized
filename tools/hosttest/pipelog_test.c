/* 3bnd-cu: -rbgpudalbind framebufferIndex record (src/common/rb_pipelog.h).
 *
 * Checks the pure logic only: the arm decision, the entry-prologue guard, the
 * pointer floors, the bounded metaclass copy, and the call record (order, cap,
 * saturation, the framebuffer and name flags, NULL state). The route, the hook and
 * the publish are in the plugin and are checked by the build and the kmutil step.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>

#include "../../src/common/rb_pipelog.h"

static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL pipelog: %s (line %d)\n", #c, __LINE__); fails++; } } while (0)

int pipelog_tests(void);

int pipelog_tests(void)
{
    static rb_pipelog_t st;
    static const uint8_t good[6] = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    static const uint8_t branch5[6] = { 0x55, 0x48, 0x89, 0xe5, 0x74, 0x0a };
    static const uint8_t branch0[6] = { 0xe9, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    static const uint8_t wrong4[6] = { 0x55, 0x48, 0x89, 0xe5, 0x40, 0x57 };
    char name[RB_PIPELOG_CLS_BYTES];
    uint32_t n, i;
    const char *fbname = "AMDRadeonX6000_AmdRadeonFramebuffer";
    const char *longname =
        "AMDRadeonX6000_AmdRadeonFramebuffer_AMDRadeonX6000_AmdRadeonFramebuffer_xx";
    uint32_t before;

    /* ---- layout: the blob the refresh thread publishes ---- */
    CK(sizeof(rb_pipelog_call_t) == 72);
    CK(offsetof(rb_pipelog_call_t, fb_id) == 16);
    CK(offsetof(rb_pipelog_call_t, cls) == 24);
    CK(sizeof(rb_pipelog_t) == 32u + RB_PIPELOG_CAP * 72u);
    CK(offsetof(rb_pipelog_t, call) == 32);

    /* ---- arm decision: -rbgpudalbind on, -rbgpunopipelog off ---- */
    CK(rb_pipelog_armed(1, 0) == 1u);
    CK(rb_pipelog_armed(0, 0) == 0u);
    CK(rb_pipelog_armed(1, 1) == 0u);
    CK(rb_pipelog_armed(0, 1) == 0u);

    /* ---- prologue guard (rule 2) ---- */
    CK(rb_pipelog_prologue_ok(good, 5) == 1);
    CK(rb_pipelog_prologue_ok(branch5, 5) == 0);   /* a branch as the 5th byte */
    CK(rb_pipelog_prologue_ok(branch0, 5) == 0);   /* a jump as the 1st byte */
    CK(rb_pipelog_prologue_ok(wrong4, 5) == 0);    /* 5th byte not 0x41 */
    CK(rb_pipelog_prologue_ok(good, 4) == 0);      /* too few bytes */
    CK(rb_pipelog_prologue_ok(0, 5) == 0);         /* NULL */

    /* ---- pointer floors (rule 19) ---- */
    /* the kalloc floor the plugin passes for the framebuffer (RB_FBSTUBS_HEAP_FLOOR) */
    CK(rb_pipelog_ptr_ok(0xffffff8000100000ULL, 0xffffff8000000000ULL) == 1);
    CK(rb_pipelog_ptr_ok(0xffffff7fffffffffULL, 0xffffff8000000000ULL) == 0);
    CK(rb_pipelog_ptr_ok(0xffffff7f80001000ULL, RB_PIPELOG_KEXT_FLOOR) == 1);
    CK(rb_pipelog_ptr_ok(0xffffff7f7fffffffULL, RB_PIPELOG_KEXT_FLOOR) == 0);
    CK(rb_pipelog_ptr_ok(0x1000ULL, RB_PIPELOG_KEXT_FLOOR) == 0);
    CK(rb_pipelog_ptr_ok(0ULL, RB_PIPELOG_KEXT_FLOOR) == 0);

    /* ---- bounded metaclass copy ---- */
    memset(name, 0x5a, sizeof(name));
    n = rb_pipelog_cls_copy(name, RB_PIPELOG_CLS_BYTES, fbname);
    CK(n == strlen(fbname));
    CK(strcmp(name, fbname) == 0);
    n = rb_pipelog_cls_copy(name, RB_PIPELOG_CLS_BYTES, longname);
    CK(n == RB_PIPELOG_CLS_BYTES - 1u);            /* truncated, room for the NUL */
    CK(name[RB_PIPELOG_CLS_BYTES - 1u] == 0);
    CK(rb_pipelog_cls_copy(name, RB_PIPELOG_CLS_BYTES, 0) == 0u);
    CK(name[0] == 0);
    CK(rb_pipelog_cls_copy(name, RB_PIPELOG_CLS_BYTES, "") == 0u);
    CK(name[0] == 0);

    /* ---- NULL state: nothing happens, no crash ---- */
    CK(rb_pipelog_offer(0, 0, 1, 1, 0x1000000000ULL, 1, fbname) == 0);

    /* ---- call record: order, index, ret, flags ---- */
    rb_pipelog_init(&st, 1u, 1u, RB_PIPELOG_WHY_OK);
    CK(st.ver == RB_PIPELOG_VER);
    CK(st.armed == 1u && st.routed == 1u && st.why == RB_PIPELOG_WHY_OK);
    CK(st.total == 0u && st.kept == 0u && st.dropped == 0u);

    CK(rb_pipelog_offer(&st, 1u, 0x01u, 1, 0x1000005d3ULL, 1, fbname) == 1);
    CK(st.total == 1u && st.kept == 1u);
    CK(st.call[0].seq == 1u);
    CK(st.call[0].index == 1u);
    CK(st.call[0].ret == 1u);
    CK(st.call[0].fb_id == 0x1000005d3ULL);
    CK(st.call[0].flags == (RB_PIPELOG_F_FB | RB_PIPELOG_F_CLS));
    CK(strcmp(st.call[0].cls, fbname) == 0);

    /* ret keeps the low byte only; a 0 return is recorded as 0 */
    CK(rb_pipelog_offer(&st, 0u, 0x100u, 1, 0x1000005d1ULL, 1, fbname) == 1);
    CK(st.call[1].index == 0u);
    CK(st.call[1].ret == 0u);
    CK(st.call[1].seq == 2u);

    /* framebuffer not read: fb_id is 0 and the FB flag is clear, the rest stays */
    CK(rb_pipelog_offer(&st, 2u, 0x01u, 0, 0x1000005d5ULL, 1, fbname) == 1);
    CK(st.call[2].fb_id == 0u);
    CK((st.call[2].flags & RB_PIPELOG_F_FB) == 0u);
    CK((st.call[2].flags & RB_PIPELOG_F_CLS) != 0u);
    CK(st.call[2].index == 2u);

    /* name not read: cls empty, the CLS flag clear */
    CK(rb_pipelog_offer(&st, 3u, 0x01u, 1, 0x1000005d7ULL, 0, fbname) == 1);
    CK(st.call[3].cls[0] == 0);
    CK((st.call[3].flags & RB_PIPELOG_F_CLS) == 0u);
    CK((st.call[3].flags & RB_PIPELOG_F_FB) != 0u);

    /* ---- cap: 16 kept in order, the rest counted in dropped ---- */
    for (i = 4u; i < 20u; i++) {
        CK(rb_pipelog_offer(&st, i, 0x01u, 1, 0x1000005d0ULL + i, 1, fbname) == 1);
    }
    CK(st.total == 20u);
    CK(st.kept == RB_PIPELOG_CAP);
    CK(st.dropped == 4u);
    CK(st.call[RB_PIPELOG_CAP - 1u].index == 15u);
    CK(st.call[RB_PIPELOG_CAP - 1u].seq == 16u);

    /* ---- saturation of total and dropped ---- */
    st.total = 0xfffffffeu;
    st.dropped = 0xffffffffu;
    CK(rb_pipelog_offer(&st, 99u, 0x01u, 1, 1ULL, 1, fbname) == 1);
    CK(st.total == 0xffffffffu);
    CK(st.dropped == 0xffffffffu);
    CK(rb_pipelog_offer(&st, 99u, 0x01u, 1, 1ULL, 1, fbname) == 1);
    CK(st.total == 0xffffffffu);
    CK(st.dropped == 0xffffffffu);

    /* ---- init resets every field, so a re-arm starts from zero ---- */
    before = st.total;
    rb_pipelog_init(&st, 0u, 0u, RB_PIPELOG_WHY_DISARMED);
    CK(before == 0xffffffffu);
    CK(st.total == 0u && st.kept == 0u && st.dropped == 0u);
    CK(st.armed == 0u && st.routed == 0u && st.why == RB_PIPELOG_WHY_DISARMED);

    if (fails == 0) printf("pipelog: all checks passed\n");
    return fails;
}
