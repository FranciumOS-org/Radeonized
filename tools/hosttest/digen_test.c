/* 3bnd-y: -rbgpudaldig2 DIG2 enable (src/common/rb_digen.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * The break-it copies (one guard removed each) are run by hand and recorded in
 * journal 3bnd-y. Pins: the one write target is DIG2 BE_EN_CNTL (0x5771), never
 * the DIG0 (0x5571) or DIG1 (0x5671) instance, and the value never clears a bit.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_digen.h"
#include "../../src/common/rb_digbe.h"
#include "../../src/common/rb_dpalt.h"
#include "../../src/common/rb_trainlog.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL digen: %s\n", what); fails++; }
}

/* G1: the gate. Only a DIG2 trigger, armed, with a DAL self, reads. */
static void case_gate(void) {
    ck(rb_digen_gate(RB_DIGEN_TPS_DW, 1u, RB_DCN_ENC_DWORD, 1u) == RB_DIGEN_GATE_READ,
       "G1 TRAINING_PATTERN_SEL trigger, armed, self ok: read");
    ck(rb_digen_gate(RB_DIGEN_VID_DW, 1u, RB_DCN_ENC_BYTE, 1u) == RB_DIGEN_GATE_READ,
       "G1 VID_STREAM_CNTL trigger, byte units, armed: read");
    ck(rb_digen_gate(RB_DIGEN_TPS_DW, 0u, RB_DCN_ENC_DWORD, 1u) == RB_DIGEN_GATE_NO,
       "G1 disarmed is NO whatever the write");
    ck(rb_digen_gate(RB_DIGEN_TPS_DW, 1u, RB_DCN_ENC_NONE, 1u) == RB_DIGEN_GATE_NO,
       "G1 undeclared units is NO");
    ck(rb_digen_gate(RB_DIGEN_TPS_DW, 1u, RB_DCN_ENC_DWORD, 0u) == RB_DIGEN_GATE_NOSELF,
       "G1 a trigger with no DAL self is NOSELF, not a read");
    ck(rb_digen_gate(0x57d7u, 1u, RB_DCN_ENC_DWORD, 1u) == RB_DIGEN_GATE_NO,
       "G1 a non-trigger DIG2 register is NO");
    ck(rb_digen_gate(RB_DIGEN_BE_EN_DW, 1u, RB_DCN_ENC_DWORD, 1u) == RB_DIGEN_GATE_NO,
       "G1 BE_EN itself is not a trigger (no recursion)");
}

/* G2: only DIG2 is ever a target. */
static void case_target(void) {
    ck(rb_digen_target_ok(0x5771u), "G2 DIG2 BE_EN is the target");
    ck(!rb_digen_target_ok(0x5571u), "G2 DIG0 BE_EN (0x5571) is refused");
    ck(!rb_digen_target_ok(0x5671u), "G2 DIG1 BE_EN (0x5671) is refused");
    ck(!rb_digen_target_ok(0x5770u), "G2 DIG2 BE_CNTL (0x5770) is refused");
    ck(!rb_digen_target_ok(RB_DIGEN_TPS_DW), "G2 a trigger is not a target");
    /* The constants agree with the offsets the other headers use. */
    ck(RB_DIGEN_BE_EN_DW == RB_DIGEN_BASE + rb_digbe_en_dw(2u),
       "G2 DIG2 BE_EN = base + the DIG2 instance of rb_digbe.h (0x22b1)");
    ck(RB_DIGEN_BE_EN_DW == rb_train_snap_dw(10u),
       "G2 DIG2 BE_EN is the training-log snapshot slot 10");
    ck(RB_DIGEN_TPS_DW == RB_DIGEN_BASE + 0x2318u, "G2 TPS_SEL is base + 0x2318");
    ck(RB_DIGEN_VID_DW == RB_DIGEN_BASE + 0x230cu, "G2 VID_STREAM is base + 0x230c");
    ck(rb_dpalt_dw(2u) + RB_DIGEN_BASE == rb_train_snap_dw(16u),
       "G2 RDPCSTX2 PHY_CNTL6 snapshot slot 16 is the rb_dpalt.h address");
    ck(rb_digbe_en_dw(0u) + RB_DIGEN_BASE == rb_train_snap_dw(17u),
       "G2 DIG0 BE_EN snapshot slot 17 is the rb_digbe.h address");
    {
        /* Every DIG instance's BE_EN is some dword, and only instance 2 is ours. */
        uint32_t i;
        for (i = 0u; i < RB_DIGBE_COUNT; i++) {
            const uint32_t dw = RB_DIGEN_BASE + rb_digbe_en_dw(i);
            ck((rb_digen_target_ok(dw) != 0) == (i == 2u),
               "G2 only instance 2 of the five BE_EN registers is the target");
        }
    }
}

/* G3: the units. A byte address is the dword it names; misaligned is never a trigger. */
static void case_units(void) {
    ck(rb_digen_dw(RB_DIGEN_TPS_DW, RB_DCN_ENC_DWORD) == RB_DIGEN_TPS_DW,
       "G3 dword units are the dword");
    ck(rb_digen_dw(RB_DIGEN_TPS_DW * 4u, RB_DCN_ENC_BYTE) == RB_DIGEN_TPS_DW,
       "G3 byte units divide by four");
    ck(rb_digen_dw(RB_DIGEN_TPS_DW * 4u + 1u, RB_DCN_ENC_BYTE) == RB_DIGEN_NO_READ,
       "G3 a misaligned byte address is NO_READ, never a trigger");
    ck(rb_digen_dw(RB_DIGEN_TPS_DW, RB_DCN_ENC_NONE) == RB_DIGEN_NO_READ,
       "G3 undeclared units are NO_READ");
    ck(!rb_digen_is_trigger(rb_digen_dw(RB_DIGEN_TPS_DW * 4u + 1u, RB_DCN_ENC_BYTE)),
       "G3 misaligned is not a trigger");
}

/* G4: the value never clears a bit, and always sets bit 0. */
static void case_value(void) {
    uint32_t x = 0u, k;
    int bad_set = 0, bad_clear = 0;
    for (k = 0u; k < 200000u; k++) {
        /* A sweep of small values, all-ones neighbours and an LCG. */
        if (k < 70000u) x = k;
        else if (k < 70010u) x = 0xffffffffu - (k - 70000u);
        else x = x * 1664525u + 1013904223u;
        {
            const uint32_t v = rb_digen_value(x);
            if ((v & 1u) != 1u) bad_set++;
            if ((v & x) != x) bad_clear++;
        }
    }
    ck(bad_set == 0, "G4 the written value always has bit 0 set");
    ck(bad_clear == 0, "G4 the written value keeps every bit of the read (never clears)");
    ck(rb_digen_value(0x100u) == 0x101u, "G4 0x100 -> 0x101 (the boot-688 value)");
}

/* G5: the plan. Counters move as the cases describe. */
static void case_plan(void) {
    rb_digen_t st;
    uint32_t wr;
    memset(&st, 0, sizeof st);

    /* Clear at first check: write. */
    wr = rb_digen_plan(&st, RB_DIGEN_TPS_DW, 0x100u, 1000u);
    ck(wr == 1u, "G5 a clear bit 0 is written");
    ck(st.checks == 1u && st.before == 0x100u && st.last_trig == RB_DIGEN_TPS_DW &&
       st.last_ms == 1000u, "G5 checks, before, last trigger and ms recorded");
    rb_digen_note_set(&st, 0x101u);
    ck(st.sets == 1u && st.after == 0x101u && st.was_set == 1u && st.set_fail == 0u,
       "G5 a set that reads back set is counted, not a failure");

    /* Later check finds it cleared again: cleared_again, then a write. */
    wr = rb_digen_plan(&st, RB_DIGEN_VID_DW, 0x100u, 2000u);
    ck(wr == 1u && st.cleared_again == 1u,
       "G5 a later check that finds bit 0 clear after a set counts cleared_again");
    rb_digen_note_set(&st, 0x101u);
    ck(st.sets == 2u, "G5 the second set is counted");

    /* Already set: no write, counted as already. */
    wr = rb_digen_plan(&st, RB_DIGEN_TPS_DW, 0x101u, 3000u);
    ck(wr == 0u && st.already == 1u, "G5 a set bit 0 is not written");
    ck(st.cleared_again == 1u, "G5 a set bit 0 does not count as cleared");

    /* All-ones read: no write, counted apart from already. */
    wr = rb_digen_plan(&st, RB_DIGEN_TPS_DW, RB_DIGEN_NO_READ, 4000u);
    ck(wr == 0u && st.reads_bad == 1u, "G5 an all-ones read is not written");
    ck(st.already == 1u && st.cleared_again == 1u,
       "G5 an all-ones read is not counted as already or cleared");

    /* A set that does not read back: set_fail. */
    wr = rb_digen_plan(&st, RB_DIGEN_TPS_DW, 0x100u, 5000u);
    rb_digen_note_set(&st, 0x100u);
    ck(st.set_fail == 1u, "G5 a set whose read-back is still clear is set_fail");
    ck(st.sets == 3u, "G5 a failed set is still a set (changed beside applied)");

    /* The noself path. */
    rb_digen_note_noself(&st);
    ck(st.noself == 1u, "G5 a trigger with no self is counted");
}

int digen_tests(void) {
    int before = fails;
    case_gate();
    case_target();
    case_units();
    case_value();
    case_plan();
    printf("digen: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef DIGEN_TEST_MAIN
int main(void) {
    int n = digen_tests();
    return n != 0;
}
#endif
