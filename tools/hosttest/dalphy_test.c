/* rb_dalphy.h: the RDPCS/DPCS wedge-band read guard (3dpg).
 *
 * Pins every boundary of the absolute BAR5 dword band [0x5de8..0x624e],
 * the arming gate, distinct-register deduplication & saturation (16 slots),
 * NULL safety, and publish cadence.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dalphy.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dalphy: %s\n", what); fails++; }
}

static void case_in_wedge(void) {
    ck(rb_dpg_in_wedge(0x5de7u) == 0, "one below low boundary is outside");
    ck(rb_dpg_in_wedge(0x5de8u) == 1, "low boundary 0x5de8 is inside");
    ck(rb_dpg_in_wedge(0x5deeu) == 1, "killer DPCSTX_DEBUG_CONFIG 0x5dee is inside");
    ck(rb_dpg_in_wedge(0x624eu) == 1, "high boundary 0x624e is inside");
    ck(rb_dpg_in_wedge(0x624fu) == 0, "one above high boundary is outside");
    ck(rb_dpg_in_wedge(0x5001u) == 0, "OTG0_CONTROL 0x5001 is outside");
    ck(rb_dpg_in_wedge(0x501cu) == 0, "OTG0_MASTER_EN 0x501c is outside");
    ck(rb_dpg_in_wedge(0x292eu) == 0, "relative offset 0x292e is outside");
    ck(rb_dpg_in_wedge(0u) == 0, "0 is outside");
    ck(rb_dpg_in_wedge(0xffffffffu) == 0, "0xffffffff is outside");
}

static void case_should_block(void) {
    ck(rb_dpg_should_block(0u, 0x5deeu) == 0, "disarmed never blocks killer 0x5dee");
    ck(rb_dpg_should_block(0u, 0x5de8u) == 0, "disarmed never blocks low boundary");
    ck(rb_dpg_should_block(1u, 0x5deeu) == 1, "armed blocks killer 0x5dee");
    ck(rb_dpg_should_block(1u, 0x501cu) == 0, "armed allows canary 0x501c");
}

static void case_note_and_saturation(void) {
    rb_dpg_state_t st;
    memset(&st, 0, sizeof(st));

    ck(rb_dpg_note(NULL, 0x5deeu) == 0, "NULL state is refused safely");

    ck(rb_dpg_note(&st, 0x5deeu) == 1, "first hit is recorded as new");
    ck(st.hits == 1u && st.first_reg == 0x5deeu && st.distinct == 1u && st.regs[0] == 0x5deeu,
       "first hit populates hits, first_reg, distinct, regs[0]");

    ck(rb_dpg_note(&st, 0x5deeu) == 0, "repeat hit on same register is not new");
    ck(st.hits == 2u && st.distinct == 1u, "repeat hit increments hits without adding slot");

    ck(rb_dpg_note(&st, 0x5df0u) == 1, "second distinct hit is new");
    ck(st.hits == 3u && st.first_reg == 0x5deeu && st.distinct == 2u && st.regs[1] == 0x5df0u,
       "second distinct hit preserves first_reg and appends regs[1]");

    for (uint32_t i = 2u; i < RB_DPG_REC_N; i++) {
        ck(rb_dpg_note(&st, 0x5df0u + i) == 1, "slots up to RB_DPG_REC_N record as new");
    }
    ck(st.distinct == RB_DPG_REC_N, "distinct reaches RB_DPG_REC_N (16)");

    const uint32_t lastBefore = st.regs[RB_DPG_REC_N - 1u];
    const uint64_t hitsBefore = st.hits;
    ck(rb_dpg_note(&st, 0x6200u) == 0, "17th distinct register saturates cleanly");
    ck(st.distinct == RB_DPG_REC_N && st.regs[RB_DPG_REC_N - 1u] == lastBefore && st.hits == hitsBefore + 1u,
       "saturation keeps regs[15] intact and still increments hits");
}

static void case_publish_due(void) {
    ck(rb_dpg_publish_due(1u, 0) == 1, "publish due on hits == 1");
    ck(rb_dpg_publish_due(2u, 0) == 0, "not due on hits == 2 without new");
    ck(rb_dpg_publish_due(2u, 1) == 1, "due on new distinct hit");
    ck(rb_dpg_publish_due(128u, 0) == 0, "not due on hits == 128 without new");
    ck(rb_dpg_publish_due(255u, 0) == 0, "not due on hits == 255 without new");
    ck(rb_dpg_publish_due(256u, 0) == 1, "due on hits == 256");
    ck(rb_dpg_publish_due(257u, 0) == 0, "not due on hits == 257 without new");
}

int dalphy_tests(void) {
    fails = 0;
    case_in_wedge();
    case_should_block();
    case_note_and_saturation();
    case_publish_due();
    if (fails == 0)
        printf("dalphy: ok\n");
    return fails;
}
