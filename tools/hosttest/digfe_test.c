/* 3bnd-ae: -rbgpudigfe DIG2 front-end bring-up (src/common/rb_digfe.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * Pins: the only targets are SYMCLKC_CLOCK_ENABLE (0x162) and DIG2_DIG_BE_CNTL
 * (0x5770); the value never clears a bit outside its field; the read-back is
 * judged on the mask bits only.
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_digfe.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL digfe: %s\n", what); fails++; }
}

/* G1: targets. Only the two DIG2-side registers are writable. */
static void case_target(void) {
    ck(rb_digfe_target_ok(0x0162u), "G1 SYMCLKC_CLOCK_ENABLE (0x162) is a target");
    ck(rb_digfe_target_ok(0x5770u), "G1 DIG2_DIG_BE_CNTL (0x5770) is a target");
    ck(!rb_digfe_target_ok(0x0160u), "G1 SYMCLKA (0x160) refused");
    ck(!rb_digfe_target_ok(0x0161u), "G1 SYMCLKB (0x161) refused");
    ck(!rb_digfe_target_ok(0x0163u), "G1 SYMCLKD (0x163) refused");
    ck(!rb_digfe_target_ok(0x5570u), "G1 DIG0_DIG_BE_CNTL (0x5570) refused");
    ck(!rb_digfe_target_ok(0x5670u), "G1 DIG1_DIG_BE_CNTL (0x5670) refused");
    ck(!rb_digfe_target_ok(0x5771u), "G1 DIG2_DIG_BE_EN_CNTL (0x5771, 3bnd-y) refused");
    ck(!rb_digfe_target_ok(0x57d8u), "G1 DP2 TPS trigger (0x57d8) refused");
    ck(!rb_digfe_target_ok(0x5571u), "G1 DIG0_DIG_BE_EN_CNTL (0x5571) refused");
}

/* G2: the SYMCLKC value. Linux's 0x221 on the bits it names, FE_FORCE_SRC set to
 * DIG2, every other bit kept. */
static void case_symclk_value(void) {
    ck(rb_digfe_symclk_value(0x200u) == 0x221u,
       "G2 our training value 0x200 becomes Linux 0x221");
    ck(rb_digfe_symclk_value(0x221u) == 0x221u, "G2 0x221 is a fixed point");
    ck(rb_digfe_symclk_value(0x0u) == 0x221u, "G2 zero becomes 0x221");
    ck(rb_digfe_symclk_value(0x300u) == 0x221u,
       "G2 another FE_FORCE_SRC (3) is replaced by DIG2 (2)");
    ck(rb_digfe_symclk_value(0x1000u) == 0x1221u,
       "G2 an unrelated bit (12) is kept");
    ck(rb_digfe_symclk_value(0x80000000u) == 0x80000221u,
       "G2 bit 31 is kept");
    ck(rb_digfe_symclk_value(0x10u) == 0x231u,
       "G2 FE_FORCE_EN (bit 4) is kept as it was read, not cleared");

    /* Invariant over samples: nothing outside the mask changes. */
    static const uint32_t samples[] = { 0u, 0x200u, 0x221u, 0x300u, 0x700u,
                                        0xffffffffu, 0xdeadbeefu, 0x12345678u,
                                        0xfffff8ffu, 0x00000420u };
    int bad = 0;
    for (unsigned i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        const uint32_t c = samples[i];
        const uint32_t v = rb_digfe_symclk_value(c);
        if ((v & ~RB_DIGFE_SYMCLKC_MASK) != (c & ~RB_DIGFE_SYMCLKC_MASK))
            bad++;
        if ((v & RB_DIGFE_SYMCLKC_SRC) != RB_DIGFE_SYMCLKC_SRC2)
            bad++;
        if ((v & 0x1u) == 0u)
            bad++;
    }
    ck(bad == 0, "G2 over samples: outside 0x721 unchanged, FE source is DIG2, clock enable set");
}

/* G3: the DIG2 BE value. Adds bit 10 and nothing else. */
static void case_be_value(void) {
    ck(rb_digfe_be_value(0x0u) == 0x400u, "G3 zero becomes FE 2 selected");
    ck(rb_digfe_be_value(0x400u) == 0x400u, "G3 0x400 is a fixed point");
    ck(rb_digfe_be_value(0x20000000u) == 0x20000400u,
       "G3 bit 29 (Linux's running value has it) is kept");
    ck(rb_digfe_be_value(0x100u) == 0x500u,
       "G3 bit 8 (another FE) is kept: the add is an OR");
    static const uint32_t samples[] = { 0u, 0x100u, 0x400u, 0xffffffffu, 0xdeadbeefu };
    int bad = 0;
    for (unsigned i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        const uint32_t c = samples[i];
        const uint32_t v = rb_digfe_be_value(c);
        if ((v & c) != c) bad++;          /* never clears */
        if ((v ^ c) & ~RB_DIGFE_BE_MASK) bad++;  /* only bit 10 changes */
    }
    ck(bad == 0, "G3 over samples: no bit cleared, only bit 10 changes");
}

/* G4: the plan and the read-back. A read of all-ones is never written; an equal
 * value is never written; a read-back missing a mask bit is a failure. */
static void case_plan(void) {
    uint32_t already = 0, reads_bad = 0, before = 0, after = 0, sets = 0, fail = 0;

    ck(rb_digfe_plan(&already, &reads_bad, &before, &after, RB_DIGEN_NO_READ, 0x221u) == 0u,
       "G4 an all-ones read is not written");
    ck(reads_bad == 1u && before == RB_DIGEN_NO_READ, "G4 all-ones read counted as reads_bad");

    ck(rb_digfe_plan(&already, &reads_bad, &before, &after, 0x221u, 0x221u) == 0u,
       "G4 a value already wanted is not written");
    ck(already == 1u && after == 0x221u, "G4 already-set counted, after = read");

    ck(rb_digfe_plan(&already, &reads_bad, &before, &after, 0x200u, 0x221u) == 1u,
       "G4 a differing value is written");
    ck(before == 0x200u, "G4 before is the read");

    rb_digfe_note_set(&sets, &fail, &after, 0x221u, RB_DIGFE_SYMCLKC_MASK, 0x221u);
    ck(sets == 1u && fail == 0u && after == 0x221u, "G4 a good read-back is not a failure");

    rb_digfe_note_set(&sets, &fail, &after, 0x221u, RB_DIGFE_SYMCLKC_MASK, 0x200u);
    ck(sets == 2u && fail == 1u, "G4 a read-back missing bit 0 is a failure (still a set)");

    rb_digfe_note_set(&sets, &fail, &after, 0x221u, RB_DIGFE_SYMCLKC_MASK, RB_DIGEN_NO_READ);
    ck(fail == 2u, "G4 an all-ones read-back is a failure");

    /* Bits outside the mask do not fail the read-back. */
    rb_digfe_note_set(&sets, &fail, &after, 0x221u, RB_DIGFE_SYMCLKC_MASK, 0x80000221u);
    ck(fail == 2u, "G4 a read-back differing only outside the mask is not a failure");

    /* BE: bit 10 must read back. */
    uint32_t bsets = 0, bfail = 0;
    rb_digfe_note_set(&bsets, &bfail, &after, 0x400u, RB_DIGFE_BE_MASK, 0x0u);
    ck(bfail == 1u, "G4 BE read-back without bit 10 is a failure");
    rb_digfe_note_set(&bsets, &bfail, &after, 0x400u, RB_DIGFE_BE_MASK, 0x20000400u);
    ck(bfail == 1u, "G4 BE read-back with bit 10 is not a failure");
}

/* G5: the gate, shared with 3bnd-y. Disarmed, a non-trigger, no encoding, or no
 * DAL self pointer never reaches a read. */
static void case_gate(void) {
    ck(rb_digen_gate(RB_DIGEN_TPS_DW, 1u, RB_DCN_ENC_DWORD, 1u) == RB_DIGEN_GATE_READ,
       "G5 DP2 TPS trigger armed with self: read");
    ck(rb_digen_gate(RB_DIGEN_TPS_DW, 0u, RB_DCN_ENC_DWORD, 1u) == RB_DIGEN_GATE_NO,
       "G5 disarmed is NO");
    ck(rb_digen_gate(0x5770u, 1u, RB_DCN_ENC_DWORD, 1u) == RB_DIGEN_GATE_NO,
       "G5 a write to BE_CNTL is not itself a trigger");
    ck(rb_digen_gate(RB_DIGEN_TPS_DW, 1u, RB_DCN_ENC_NONE, 1u) == RB_DIGEN_GATE_NO,
       "G5 no encoding is NO");
    ck(rb_digen_gate(RB_DIGEN_TPS_DW, 1u, RB_DCN_ENC_DWORD, 0u) == RB_DIGEN_GATE_NOSELF,
       "G5 a trigger with no self is NOSELF");
}

/* G6: the noself counter. */
static void case_noself(void) {
    rb_digfe_t st = {0};
    rb_digfe_note_noself(&st);
    ck(st.noself == 1u, "G6 a trigger with no self is counted");
}

int digfe_tests(void) {
    int before = fails;
    case_target();
    case_symclk_value();
    case_be_value();
    case_plan();
    case_gate();
    case_noself();
    printf("digfe: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef DIGFE_TEST_MAIN
int main(void) {
    int n = digfe_tests();
    return n != 0;
}
#endif
