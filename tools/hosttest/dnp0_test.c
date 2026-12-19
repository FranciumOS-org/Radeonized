/* 3bnd-bk: -rbgpudalnopipe0, the CC_DC_PIPE_DIS bit 0 OR (src/common/rb_dnp0.h).
 *
 * Checks the target dword, the OR (bit 0 only, the rest of the value kept), the
 * disarmed pass-through, that other dwords are untouched, and the counters. The
 * read hook, the encoding switch and the arm guard live in the plugin.
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_dnp0.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dnp0: %s\n", what); fails++; }
}

int dnp0_tests(void);

int dnp0_tests(void) {
    rb_dnp0_t st = {0, 0, 0, 0};
    uint32_t out;

    ck(rb_dnp0_is_target(0x358au) == 1, "0x358a is the target");
    ck(rb_dnp0_is_target(0x358bu) == 0, "0x358b is not the target");
    ck(rb_dnp0_is_target(0x3589u) == 0, "0x3589 is not the target");
    ck(rb_dnp0_is_target(0xd628u) == 0, "byte address is not a dword target");
    ck(RB_DNP0_DW == 0x34c0u + 0xcau, "target = seg2 base + 0xca");

    /* disarmed: pass-through, nothing counted */
    out = rb_dnp0_read(&st, 0, 0x358au, 0x3eu);
    ck(out == 0x3eu, "disarmed read passes the value");
    ck(st.reads == 0u, "disarmed read is not counted");

    /* armed, bit 0 clear: bit 0 set, other bits kept */
    out = rb_dnp0_read(&st, 1, 0x358au, 0x3eu);
    ck(out == 0x3fu, "armed read ORs bit 0 into 0x3e");
    ck(st.reads == 1u, "armed read counted");
    ck(st.changed == 1u, "a clear bit 0 counts as changed");
    ck(st.last_orig == 0x3eu && st.last_sent == 0x3fu, "last_orig and last_sent hold the pair");

    /* armed, bit 0 already set: unchanged, still counted */
    out = rb_dnp0_read(&st, 1, 0x358au, 0x0fu);
    ck(out == 0x0fu, "bit 0 already set: value unchanged");
    ck(st.reads == 2u, "second read counted");
    ck(st.changed == 1u, "already-set bit 0 is not changed");

    /* other dwords: untouched, never counted */
    out = rb_dnp0_read(&st, 1, 0x358bu, 0x12345678u);
    ck(out == 0x12345678u, "neighbour dword passes unchanged");
    out = rb_dnp0_read(&st, 1, 0x34c0u, 0u);
    ck(out == 0u, "segment base passes unchanged");
    ck(st.reads == 2u, "other dwords are not counted");

    /* upper bits and zero survive the OR */
    out = rb_dnp0_read(&st, 1, 0x358au, 0xfffffffeu);
    ck(out == 0xffffffffu, "high bits kept, bit 0 set");

    /* counter saturation */
    st.reads = 0xffffffffu;
    (void)rb_dnp0_read(&st, 1, 0x358au, 0u);
    ck(st.reads == 0xffffffffu, "reads saturates");

    /* NULL state: value passes through */
    ck(rb_dnp0_read(NULL, 1, 0x358au, 0x20u) == 0x20u, "NULL state passes the value");

    printf("dnp0: %s\n", fails ? "FAILED" : "passed");
    return fails ? 1 : 0;
}
