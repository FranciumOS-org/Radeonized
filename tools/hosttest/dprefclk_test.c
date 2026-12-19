/* 3bnd-bo: -rbgpudaldprefclk, DP DTO 1..3 modulo 730000000 -> 600000000
 * (src/common/rb_dprefclk.h). Every guard has a case that only passes when that
 * guard is present (rule 48; break-it recorded in journal 3bnd-bo).
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_dprefclk.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dprefclk: %s\n", what); fails++; }
}

/* D1: the dword map is the one 3bnd-bn and rb_pipe_allow.h use. */
static void case_dwords(void) {
    ck(RB_DPREF_DTO1_MOD == 0x146u, "DTO1 modulo is dword 0x146");
    ck(RB_DPREF_DTO2_MOD == 0x14au, "DTO2 modulo is dword 0x14a");
    ck(RB_DPREF_DTO3_MOD == 0x14eu, "DTO3 modulo is dword 0x14e");
    ck(!rb_dprefclk_is_target(0x142u), "DTO0 (panel, 0x142) is not a target");
    ck(!rb_dprefclk_is_target(0x145u) && !rb_dprefclk_is_target(0x147u), "DTO1 phase and neighbours are not targets");
    ck(!rb_dprefclk_is_target(0x149u) && !rb_dprefclk_is_target(0x14bu), "DTO2 phase and neighbours are not targets");
    ck(!rb_dprefclk_is_target(0x14du) && !rb_dprefclk_is_target(0x14fu), "DTO3 phase and neighbours are not targets");
}

/* D2: disarmed passes everything through and counts nothing. */
static void case_disarmed(void) {
    rb_dprefclk_t st = {0};
    uint32_t out = rb_dprefclk_write(&st, RB_DPREF_DTO1_MOD, RB_DPREF_FROM);
    ck(out == RB_DPREF_FROM, "disarmed: 730000000 passes through");
    ck(st.hits == 0u && st.last_reg == 0u, "disarmed: no counter moves");
}

/* D3: armed, each of DTO1..3 at 730000000 becomes 600000000, counted. */
static void case_armed_targets(void) {
    rb_dprefclk_t st = {0};
    st.armed = 1u;
    ck(rb_dprefclk_write(&st, RB_DPREF_DTO1_MOD, RB_DPREF_FROM) == RB_DPREF_TO, "DTO1 730000000 -> 600000000");
    ck(rb_dprefclk_write(&st, RB_DPREF_DTO2_MOD, RB_DPREF_FROM) == RB_DPREF_TO, "DTO2 730000000 -> 600000000");
    ck(rb_dprefclk_write(&st, RB_DPREF_DTO3_MOD, RB_DPREF_FROM) == RB_DPREF_TO, "DTO3 730000000 -> 600000000");
    ck(st.hits == 3u, "three substitutions counted");
    ck(st.last_reg == RB_DPREF_DTO3_MOD, "last_reg is the last target dword");
}

/* D4: DTO0 (the panel) is never changed, whatever the value. */
static void case_dto0(void) {
    rb_dprefclk_t st = {0};
    st.armed = 1u;
    ck(rb_dprefclk_write(&st, 0x142u, RB_DPREF_FROM) == RB_DPREF_FROM, "DTO0 730000000 passes through");
    ck(st.hits == 0u && st.last_reg == 0u, "DTO0 counts nothing");
}

/* D5: exact value only. Near misses and the other value pass through. */
static void case_value(void) {
    rb_dprefclk_t st = {0};
    st.armed = 1u;
    ck(rb_dprefclk_write(&st, RB_DPREF_DTO1_MOD, RB_DPREF_TO) == RB_DPREF_TO, "600000000 passes through");
    ck(rb_dprefclk_write(&st, RB_DPREF_DTO1_MOD, 730000001u) == 730000001u, "730000001 passes through");
    ck(rb_dprefclk_write(&st, RB_DPREF_DTO1_MOD, 729999999u) == 729999999u, "729999999 passes through");
    ck(rb_dprefclk_write(&st, RB_DPREF_DTO1_MOD, 0u) == 0u, "zero passes through");
    ck(st.hits == 0u, "no substitution for a non-730000000 value");
    ck(st.last_reg == RB_DPREF_DTO1_MOD, "last_reg still set for a non-730000000 write");
}

/* D6: the neighbouring dwords are never changed. */
static void case_neighbours(void) {
    rb_dprefclk_t st = {0};
    st.armed = 1u;
    ck(rb_dprefclk_write(&st, 0x145u, RB_DPREF_FROM) == RB_DPREF_FROM, "DTO1 phase passes through");
    ck(rb_dprefclk_write(&st, 0x147u, RB_DPREF_FROM) == RB_DPREF_FROM, "dword 0x147 passes through");
    ck(rb_dprefclk_write(&st, 0x149u, RB_DPREF_FROM) == RB_DPREF_FROM, "DTO2 phase passes through");
    ck(rb_dprefclk_write(&st, 0x14du, RB_DPREF_FROM) == RB_DPREF_FROM, "DTO3 phase passes through");
    ck(st.hits == 0u, "neighbours count nothing");
}

/* D7: byte encoding. The byte address is 4 * dword; a misaligned address is refused. */
static void case_byte_enc(void) {
    rb_dprefclk_t st = {0};
    uint32_t dw;
    st.armed = 1u;
    dw = rb_dprefclk_dword(RB_DPREF_DTO2_MOD * 4u, 1);
    ck(dw == RB_DPREF_DTO2_MOD, "byte 0x528 is dword 0x14a");
    ck(rb_dprefclk_write(&st, dw, RB_DPREF_FROM) == RB_DPREF_TO, "byte-encoded DTO2 substituted");
    dw = rb_dprefclk_dword(RB_DPREF_DTO2_MOD * 4u + 1u, 1);
    ck(!rb_dprefclk_is_target(dw), "misaligned byte address is not a target");
    ck(rb_dprefclk_write(&st, dw, RB_DPREF_FROM) == RB_DPREF_FROM, "misaligned byte address passes through");
    ck(rb_dprefclk_dword(0x146u, 0) == 0x146u, "dword encoding passes the dword through");
    ck(st.hits == 1u, "one substitution counted under byte encoding");
}

/* D8: a NULL state is harmless. */
static void case_null(void) {
    ck(rb_dprefclk_write(0, RB_DPREF_DTO1_MOD, RB_DPREF_FROM) == RB_DPREF_FROM, "NULL state passes through");
}

int dprefclk_tests(void) {
    int before = fails;
    case_dwords();
    case_disarmed();
    case_armed_targets();
    case_dto0();
    case_value();
    case_neighbours();
    case_byte_enc();
    case_null();
    if (fails == before) printf("dprefclk: all guards pass\n");
    return fails - before;
}
