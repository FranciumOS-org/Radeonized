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
    static const uint32_t safe_phys[6] = {
        0x5e06u, 0x5edeu, 0x5fb6u, 0x608eu, 0x6166u, 0x6233u
    };
    static const uint32_t blocked_phys[10] = {
        0x5dee, 0x5ec6, 0x5f9e, 0x6076, 0x614e, /* DPCSTX0..4_DEBUG_CONFIG */
        0x5df0, 0x5ec8, 0x5fa0, 0x6078, 0x6150  /* RDPCSTX0..4_RDPCSTX_CNTL */
    };

    ck(rb_dpg_should_block(0u, 0x5deeu) == 0, "disarmed never blocks killer 0x5dee");
    ck(rb_dpg_should_block(0u, 0x5de8u) == 0, "disarmed never blocks low boundary");
    ck(rb_dpg_should_block(1u, 0x5de8u) == 1, "armed blocks low boundary 0x5de8");
    ck(rb_dpg_should_block(1u, 0x624eu) == 1, "armed blocks high boundary 0x624e");
    ck(rb_dpg_should_block(1u, 0x501cu) == 0, "armed allows canary 0x501c");

    for (unsigned i = 0; i < 6u; i++) {
        ck(rb_dpg_is_safe_phy_read(safe_phys[i]) == 1, "safe PHY_CNTL6 allowlisted");
        ck(rb_dpg_in_wedge(safe_phys[i]) == 1, "safe PHY_CNTL6 still inside wedge band");
        ck(rb_dpg_should_block(1u, safe_phys[i]) == 0, "armed allows safe PHY_CNTL6 read");
        ck(rb_dpg_is_safe_phy_read(safe_phys[i] - 1u) == 0, "safe neighbor -1 refused");
        ck(rb_dpg_is_safe_phy_read(safe_phys[i] + 1u) == 0, "safe neighbor +1 refused");
    }
    for (unsigned i = 0; i < 10u; i++) {
        ck(rb_dpg_is_safe_phy_read(blocked_phys[i]) == 0, "blocked DPCS/CNTL not allowlisted");
        ck(rb_dpg_should_block(1u, blocked_phys[i]) == 1, "armed blocks DPCS/CNTL reads");
    }
}

static void case_note_pass(void) {
    rb_dpg_state_t st;
    memset(&st, 0, sizeof(st));

    ck(rb_dpg_note_pass(NULL) == 0, "NULL state refused on note_pass");
    ck(rb_dpg_note_pass(&st) == 1 && st.phy_pass == 1u, "first pass publishes");
    ck(rb_dpg_note_pass(&st) == 0 && st.phy_pass == 2u, "second pass does not publish");
    for (uint32_t i = 3u; i < 256u; i++) {
        ck(rb_dpg_note_pass(&st) == 0, "intermediate passes do not publish");
    }
    ck(rb_dpg_note_pass(&st) == 1 && st.phy_pass == 256u, "256th pass publishes");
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

static void case_remap_phy_read(void) {
    static const uint32_t untouched[] = {
        0x5e06u, 0x5edeu, 0x6166u,
        0x5fb5u, 0x5fb7u,
        0x608du, 0x608fu,
        0x5deeu, 0x501cu,
    };

    ck(rb_dpg_remap_phy_read(0u, 0x5fb6u) == 0x5fb6u, "disarmed does not remap 0x5fb6");
    ck(rb_dpg_remap_phy_read(0u, 0x608eu) == 0x608eu, "disarmed does not remap 0x608e");

    ck(rb_dpg_remap_phy_read(1u, 0x5fb6u) == 0x6233u, "armed remaps RDPCSTX2 0x5fb6 -> RDPCSPIPE0 0x6233");
    ck(rb_dpg_remap_phy_read(1u, 0x608eu) == 0x630bu, "armed remaps RDPCSTX3 0x608e -> RDPCSPIPE1 0x630b");

    ck(rb_dpg_remap_phy_read(1u, 0x6233u) == 0x6233u, "remap is idempotent on 0x6233");
    ck(rb_dpg_remap_phy_read(1u, 0x630bu) == 0x630bu, "remap is idempotent on 0x630b");

    ck(rb_dpg_should_block(1u, 0x6233u) == 0, "remapped target 0x6233 passes wedge guard");
    ck(rb_dpg_should_block(1u, 0x630bu) == 0, "remapped target 0x630b passes wedge guard");

    for (unsigned i = 0; i < sizeof(untouched) / sizeof(untouched[0]); i++) {
        ck(rb_dpg_remap_phy_read(1u, untouched[i]) == untouched[i],
           "untouched register stays unchanged on remap");
    }
}

static void case_note_remap(void) {
    rb_dpg_state_t st;
    memset(&st, 0, sizeof(st));

    ck(rb_dpg_note_remap(NULL) == 0, "NULL state refused on note_remap");
    ck(rb_dpg_note_remap(&st) == 1 && st.phy_remap == 1u, "first remap publishes");
    ck(rb_dpg_note_remap(&st) == 0 && st.phy_remap == 2u, "second remap does not publish");
    for (uint32_t i = 3u; i < 256u; i++) {
        ck(rb_dpg_note_remap(&st) == 0, "intermediate remaps do not publish");
    }
    ck(rb_dpg_note_remap(&st) == 1 && st.phy_remap == 256u, "256th remap publishes");
}

int dalphy_tests(void) {
    fails = 0;
    case_in_wedge();
    case_should_block();
    case_note_pass();
    case_note_and_saturation();
    case_publish_due();
    case_remap_phy_read();
    case_note_remap();
    if (fails == 0)
        printf("dalphy: ok\n");
    return fails;
}
