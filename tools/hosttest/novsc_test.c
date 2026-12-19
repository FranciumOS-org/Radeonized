/* 3bnd-bs: -rbgpudalnovsc, clear MSA_MISC bit 0x40 on DP1..3 (src/common/rb_novsc.h).
 * Every guard has a case that only passes when that guard is present (rule 48;
 * break-it recorded in journal 3bnd-bs).
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_novsc.h"
#include "../../src/common/rb_dig2_allow.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL novsc: %s\n", what); fails++; }
}

static int in_dig2_allow(uint32_t dw) {
    uint32_t i;
    for (i = 0u; i < RB_DIG2_ALLOW_COUNT; i++)
        if (rb_dig2_allow_tbl[i] == dw)
            return 1;
    return 0;
}

/* N1: the dword map. DP1..3 MSA_MISC is base 0x220e/0x230e/0x240e + 0x34c0. */
static void case_dwords(void) {
    ck(RB_NOVSC_DP1_MSA_MISC == 0x56ceu, "DP1 MSA_MISC is dword 0x56ce");
    ck(RB_NOVSC_DP2_MSA_MISC == 0x57ceu, "DP2 MSA_MISC is dword 0x57ce");
    ck(RB_NOVSC_DP3_MSA_MISC == 0x58ceu, "DP3 MSA_MISC is dword 0x58ce");
    ck(RB_NOVSC_BIT == 0x40u, "bit is 0x40 (MSA_MISC1 bit 6)");
}

/* N2: DP0 (panel, 0x55ce) and the neighbours are not targets. */
static void case_not_targets(void) {
    ck(!rb_novsc_is_target(0x55ceu), "DP0 MSA_MISC (panel) is not a target");
    ck(!rb_novsc_is_target(0x57cdu) && !rb_novsc_is_target(0x57cfu), "DP2 neighbours are not targets");
    ck(!rb_novsc_is_target(0x57c9u), "DP2_DP_PIXEL_FORMAT is not a target");
    ck(!rb_novsc_is_target(0x57cau), "DP2_DP_MSA_COLORIMETRY is not a target");
}

/* N3: disarmed, everything passes through, counters stay 0. */
static void case_disarmed(void) {
    rb_novsc_t st = {0};
    ck(rb_novsc_write(&st, RB_NOVSC_DP2_MSA_MISC, 0x40u) == 0x40u, "disarmed passes 0x40");
    ck(st.seen == 0u && st.hits == 0u, "disarmed counts nothing");
}

/* N4: armed, DP2 0x40 becomes 0; the counters move. */
static void case_armed_dp2(void) {
    rb_novsc_t st = {0};
    st.armed = 1u;
    ck(rb_novsc_write(&st, RB_NOVSC_DP2_MSA_MISC, 0x40u) == 0u, "DP2 0x40 -> 0");
    ck(st.hits == 1u && st.seen == 1u, "one seen, one hit");
    ck(st.last_reg == RB_NOVSC_DP2_MSA_MISC && st.last_in == 0x40u && st.last_out == 0u,
       "last_reg / last_in / last_out recorded");
}

/* N5: DP1 and DP3 get the same treatment. */
static void case_armed_dp1_dp3(void) {
    rb_novsc_t st = {0};
    st.armed = 1u;
    ck(rb_novsc_write(&st, RB_NOVSC_DP1_MSA_MISC, 0x40u) == 0u, "DP1 0x40 -> 0");
    ck(rb_novsc_write(&st, RB_NOVSC_DP3_MSA_MISC, 0x40u) == 0u, "DP3 0x40 -> 0");
    ck(st.hits == 2u && st.seen == 2u, "two hits on DP1 and DP3");
}

/* N6: only bit 0x40 changes. Other bits, and a value without the bit, pass. */
static void case_other_bits(void) {
    rb_novsc_t st = {0};
    st.armed = 1u;
    ck(rb_novsc_write(&st, RB_NOVSC_DP2_MSA_MISC, 0x60u) == 0x20u, "0x60 -> 0x20 (bit 0x20 kept)");
    ck(rb_novsc_write(&st, RB_NOVSC_DP2_MSA_MISC, 0x140u) == 0x100u, "0x140 -> 0x100 (bit 0x100 kept)");
    ck(rb_novsc_write(&st, RB_NOVSC_DP2_MSA_MISC, 0x00u) == 0x00u, "0x00 passes");
    ck(rb_novsc_write(&st, RB_NOVSC_DP2_MSA_MISC, 0x80u) == 0x80u, "0x80 (bit 7, not 6) passes");
    ck(rb_novsc_write(&st, RB_NOVSC_DP2_MSA_MISC, 0x20u) == 0x20u, "0x20 passes");
    ck(st.seen == 5u, "five target writes seen");
    ck(st.hits == 2u, "only the two writes with bit 0x40 are hits");
}

/* N7: DP0 is never touched, even with 0x40 set and armed. */
static void case_dp0(void) {
    rb_novsc_t st = {0};
    st.armed = 1u;
    ck(rb_novsc_write(&st, 0x55ceu, 0x40u) == 0x40u, "DP0 MSA_MISC 0x40 passes");
    ck(st.seen == 0u && st.hits == 0u, "DP0 counts nothing");
}

/* N8: byte-addressed DP2 MSA_MISC (byte 0x57ce * 4) is the same dword; a
 * misaligned byte address is not. */
static void case_byte_enc(void) {
    rb_novsc_t st = {0};
    uint32_t dw;
    st.armed = 1u;
    dw = rb_novsc_dword(RB_NOVSC_DP2_MSA_MISC * 4u, 1);
    ck(rb_novsc_write(&st, dw, 0x40u) == 0u, "byte-encoded DP2 MSA_MISC substituted");
    dw = rb_novsc_dword(RB_NOVSC_DP2_MSA_MISC * 4u + 1u, 1);
    ck(!rb_novsc_is_target(dw), "misaligned byte address is not a target");
    ck(rb_novsc_write(&st, dw, 0x40u) == 0x40u, "misaligned byte address passes");
    ck(rb_novsc_dword(0x57ceu, 0) == 0x57ceu, "dword encoding passes the dword through");
}

/* N9: the allow list covers DP2 MSA_MISC, so the DAL write reaches the hook. */
static void case_allow(void) {
    ck(in_dig2_allow(RB_NOVSC_DP2_MSA_MISC), "DP2 MSA_MISC is in the DIG2 allow list");
}

/* N10: NULL state passes through. */
static void case_null(void) {
    ck(rb_novsc_write(0, RB_NOVSC_DP2_MSA_MISC, 0x40u) == 0x40u, "NULL state passes through");
}

int novsc_tests(void) {
    int before = fails;
    case_dwords();
    case_not_targets();
    case_disarmed();
    case_armed_dp2();
    case_armed_dp1_dp3();
    case_other_bits();
    case_dp0();
    case_byte_enc();
    case_allow();
    case_null();
    if (fails == before) printf("novsc: all guards pass\n");
    return fails - before;
}
