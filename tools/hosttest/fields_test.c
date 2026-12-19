/* 3bnd-bp: -rbgpudalfields, field-layout translation for ODM1..3 and HUBPRET1..3
 * (src/common/rb_fields.h). Every guard has a case that only passes when that
 * guard is present (rule 48; break-it recorded in journal 3bnd-bp).
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_fields.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL fields: %s\n", what); fails++; }
}

/* F1: the dword map. Pipe 0 (ODM0 0x4f8b, HUBPRET0 0x3b2c) and the neighbours are
 * never targets. */
static void case_dwords(void) {
    ck(rb_fields_kind(0x4f9bu) == RB_FLD_KIND_ODM, "ODM1 OPTC_DATA_SOURCE_SELECT is dword 0x4f9b");
    ck(rb_fields_kind(0x4fabu) == RB_FLD_KIND_ODM, "ODM2 is dword 0x4fab");
    ck(rb_fields_kind(0x4fbbu) == RB_FLD_KIND_ODM, "ODM3 is dword 0x4fbb");
    ck(rb_fields_kind(0x3c08u) == RB_FLD_KIND_HUBPRET, "HUBPRET1 CONTROL is dword 0x3c08");
    ck(rb_fields_kind(0x3ce4u) == RB_FLD_KIND_HUBPRET, "HUBPRET2 CONTROL is dword 0x3ce4");
    ck(rb_fields_kind(0x3dc0u) == RB_FLD_KIND_HUBPRET, "HUBPRET3 CONTROL is dword 0x3dc0");
    ck(rb_fields_kind(0x4f8bu) == RB_FLD_KIND_NONE, "ODM0 (pipe 0, 0x4f8b) is not a target");
    ck(rb_fields_kind(0x3b2cu) == RB_FLD_KIND_NONE, "HUBPRET0 (pipe 0, 0x3b2c) is not a target");
    ck(rb_fields_kind(0x4f9au) == RB_FLD_KIND_NONE && rb_fields_kind(0x4f9cu) == RB_FLD_KIND_NONE,
       "ODM1 neighbours are not targets");
    ck(rb_fields_kind(0x3c07u) == RB_FLD_KIND_NONE && rb_fields_kind(0x3c09u) == RB_FLD_KIND_NONE,
       "HUBPRET1 neighbours are not targets");
    ck(rb_fields_dword(0x4f9bu * 4u, 1) == 0x4f9bu, "byte 4 * dword encodes to the dword");
    ck(rb_fields_dword(0x4f9bu * 4u + 1u, 1) == 0xffffffffu, "misaligned byte address is refused");
}

/* F2: disarmed passes everything through and counts nothing. */
static void case_disarmed(void) {
    rb_fields_t st = {0};
    ck(rb_fields_wr(&st, 0x4f9bu, 0x00ff0100u) == 0x00ff0100u, "disarmed: write passes through");
    ck(rb_fields_rd(&st, 0x4f9bu, 0xff010000u) == 0xff010000u, "disarmed: read passes through");
    ck(st.wr == 0u && st.rd == 0u && st.last_reg == 0u, "disarmed: no counter moves");
}

/* F3: the proven boot value. The DAL writes 3.0.2 0x00ff0100 (SEG0 = 1, SEG2 =
 * SEG3 = 0xf). The chip must see SEG0 = 1 at the 3.1.2 mask 0xf0000. */
static void case_proven(void) {
    rb_fields_t st = {0};
    uint32_t out;
    st.armed = 1u;
    out = rb_fields_wr(&st, 0x4f9bu, 0x00ff0100u);
    ck(out == 0xff010000u, "00ff0100 (3.0.2) becomes 0xff010000 (3.1.2)");
    ck(((out & 0x000f0000u) >> 16) == 1u, "SEG0 = 1 at 3.1.2 mask 0xf0000");
    ck(((out & 0x00000300u) >> 8) == 0u, "NUM_OF_OUTPUT_SEGMENT is 0 (3.0.2 field was 0)");
    ck(st.wr == 1u && st.last_reg == 0x4f9bu && st.last_in == 0x00ff0100u && st.last_out == out,
       "write counters and last_* staged");
    out = rb_fields_rd(&st, 0x4f9bu, 0xff010000u);
    ck(out == 0x00ff0100u, "read of 0xff010000 (3.1.2) gives 00ff0100 (3.0.2) back");
    ck(st.rd == 1u, "read counter moves");
}

/* F4: round trip over every combination of the ODM fields, with the unmoved
 * OPTC_NUM_OF_INPUT_SEGMENT bits set, both directions. */
static void case_odm_roundtrip(void) {
    rb_fields_t st = {0};
    uint32_t a, b, c, d, e, in, w, r, bad = 0u;
    st.armed = 1u;
    for (a = 0u; a < 16u; a++)
    for (b = 0u; b < 16u; b++)
    for (c = 0u; c < 16u; c++)
    for (d = 0u; d < 16u; d++)
    for (e = 0u; e < 4u; e++) {
        in = (a << 8) | (b << 12) | (c << 16) | (d << 20) | (e << 2) | 0x3u;
        w = rb_fields_wr(&st, 0x4fabu, in);
        r = rb_fields_rd(&st, 0x4fabu, w);
        if (r != in)
            bad++;
        if (((w & 0x000f0000u) >> 16) != a || ((w & 0x00f00000u) >> 20) != b ||
            ((w & 0x0f000000u) >> 24) != c || ((w & 0xf0000000u) >> 28) != d ||
            ((w & 0x00000300u) >> 8) != e)
            bad++;
    }
    ck(bad == 0u, "ODM2 3.0.2 -> 3.1.2 -> 3.0.2 round trip, all segment combinations");
}

/* F5: unmoved bits. OPTC_NUM_OF_INPUT_SEGMENT (0x3) and anything outside the moved
 * fields pass through; bits that were moved do not leak into their old place. */
static void case_unmoved(void) {
    rb_fields_t st = {0};
    st.armed = 1u;
    ck((rb_fields_wr(&st, 0x4f9bu, 0x3u) & 0x3u) == 0x3u, "ODM NUM_OF_INPUT_SEGMENT is kept");
    ck(rb_fields_wr(&st, 0x4f9bu, 0x00000000u) == 0u, "all-zero ODM write stays zero");
    ck(rb_fields_wr(&st, 0x4f9bu, 0x00000f00u) == 0x000f0000u, "SEG0 = 0xf moves to bits 16..19");
    ck(rb_fields_rd(&st, 0x4f9bu, 0x00000010u) == 0x00000010u, "bit 4, covered by no field, passes through");
    ck(rb_fields_wr(&st, 0x4f9bu, 0x00000010u) == 0x00000010u, "write: bit 4, covered by no field, passes through");
}

/* F6: HUBPRET_CONTROL. DET_BUF moves 0xfff@0 -> 0x1ff0@4, PACK moves 0x1000@12 ->
 * 0x8000@15. CROSSBAR (0x30000 .. 0xc00000) and SPARE (0xff000000) stay put. */
static void case_hubpret(void) {
    rb_fields_t st = {0};
    uint32_t out;
    st.armed = 1u;
    out = rb_fields_wr(&st, 0x3c08u, 0x1000u | 0x1ffu);
    ck(out == 0x9ff0u, "DET 0x1ff and PACK map to 0x9ff0");
    out = rb_fields_wr(&st, 0x3c08u, 0x20000u | 0x1ffu);
    ck(out == 0x21ff0u, "CROSSBAR_SRC_ALPHA (0x20000) stays put, DET moves");
    out = rb_fields_wr(&st, 0x3c08u, 0x80000000u);
    ck(out == 0x80000000u, "SPARE bits (0xff000000) stay put");
    out = rb_fields_rd(&st, 0x3ce4u, 0x9ff0u);
    ck(out == 0x11ffu, "read of 0x9ff0 (3.1.2) gives DET 0x1ff and PACK 1 in 3.0.2 layout");
    ck(rb_fields_wr(&st, 0x3dc0u, 0x0u) == 0x0u, "HUBPRET3 zero stays zero");
    /* Documented loss: 3.0.2 DET_BUF is 12 bits, the 3.1.2 field is 9 bits. */
    out = rb_fields_wr(&st, 0x3c08u, 0x400u);
    ck((out & 0x1ff0u) == 0u, "DET 0x400 does not fit the 9-bit 3.1.2 field (dropped)");
}

/* F7: write and read counters are separate, last_reg follows the dword. */
static void case_counters(void) {
    rb_fields_t st = {0};
    st.armed = 1u;
    (void)rb_fields_wr(&st, 0x4fbbu, 0x0u);
    (void)rb_fields_wr(&st, 0x3dc0u, 0x0u);
    (void)rb_fields_rd(&st, 0x4fbbu, 0x0u);
    ck(st.wr == 2u && st.rd == 1u, "wr and rd counted separately");
    ck(st.last_reg == 0x4fbbu, "last_reg is the last translated dword");
    (void)rb_fields_wr(&st, 0x4f8bu, 0x00ff0100u);   /* pipe 0 */
    ck(st.wr == 2u && st.last_reg == 0x4fbbu, "pipe 0 counts nothing");
}

/* F8: NULL state is harmless. */
static void case_null(void) {
    ck(rb_fields_wr(0, 0x4f9bu, 0x00ff0100u) == 0x00ff0100u, "NULL state passes writes through");
    ck(rb_fields_rd(0, 0x4f9bu, 0x00ff0100u) == 0x00ff0100u, "NULL state passes reads through");
}

int fields_tests(void) {
    int before = fails;
    case_dwords();
    case_disarmed();
    case_proven();
    case_odm_roundtrip();
    case_unmoved();
    case_hubpret();
    case_counters();
    case_null();
    if (fails == before) printf("fields: all guards pass\n");
    return fails - before;
}
