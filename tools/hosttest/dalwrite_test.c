/* rb_dalwrite.h: DAL write safety wall & surgical AUX2 pass-through (3daw).
 *
 * Tests every wall boundary (PHY, DMCUB, SMU, Panel Pipe 0), every AUX2 boundary,
 * zero overlap between AUX2 and walls, all 6 decision outcomes across dword/byte/
 * aux2/pass_all/remap modes, state counters, and publish cadence.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dalwrite.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dalwrite: %s\n", what); fails++; }
}

static void case_wall_boundaries(void) {
    /* PHY wedge band [0x5de8..0x624e] */
    ck(rb_daw_wall_reason(0x5de7u) == RB_DAW_WALL_NONE, "PHY -1 open");
    ck(rb_daw_wall_reason(0x5de8u) == RB_DAW_WALL_PHY,  "PHY lo blocked");
    ck(rb_daw_wall_reason(0x5deeu) == RB_DAW_WALL_PHY,  "DPCSTX0_DEBUG_CONFIG blocked");
    ck(rb_daw_wall_reason(0x5ec6u) == RB_DAW_WALL_PHY,  "DPCSTX1_DEBUG_CONFIG blocked");
    ck(rb_daw_wall_reason(0x5fb6u) == RB_DAW_WALL_PHY,  "RDPCSTX2_PHY_CNTL6 write blocked");
    ck(rb_daw_wall_reason(0x624eu) == RB_DAW_WALL_PHY,  "PHY hi blocked");
    ck(rb_daw_wall_reason(0x624fu) == RB_DAW_WALL_NONE, "PHY +1 open");

    /* DMCUB [0x3638..0x36ff] */
    ck(rb_daw_wall_reason(0x3637u) == RB_DAW_WALL_NONE,  "DMCUB -1 open");
    ck(rb_daw_wall_reason(0x3638u) == RB_DAW_WALL_DMCUB, "DMCUB lo blocked");
    ck(rb_daw_wall_reason(0x3658u) == RB_DAW_WALL_DMCUB, "DMCUB RB0_BASE blocked");
    ck(rb_daw_wall_reason(0x36d4u) == RB_DAW_WALL_DMCUB, "DMCUB scratch blocked");
    ck(rb_daw_wall_reason(0x36ffu) == RB_DAW_WALL_DMCUB, "DMCUB hi blocked");
    ck(rb_daw_wall_reason(0x3700u) == RB_DAW_WALL_NONE,  "DMCUB +1 open");

    /* Navi SMU11 mailbox (0x16273/0x16274/0x1628a) */
    ck(rb_daw_wall_reason(0x16272u) == RB_DAW_WALL_NONE, "SMU 0x16273-1 open");
    ck(rb_daw_wall_reason(0x16273u) == RB_DAW_WALL_SMU,  "SMU 0x16273 blocked");
    ck(rb_daw_wall_reason(0x16274u) == RB_DAW_WALL_SMU,  "SMU 0x16274 blocked");
    ck(rb_daw_wall_reason(0x16275u) == RB_DAW_WALL_NONE, "SMU 0x16274+1 open");
    ck(rb_daw_wall_reason(0x16289u) == RB_DAW_WALL_NONE, "SMU 0x1628a-1 open");
    ck(rb_daw_wall_reason(0x1628au) == RB_DAW_WALL_SMU,  "SMU 0x1628a blocked");
    ck(rb_daw_wall_reason(0x1628bu) == RB_DAW_WALL_NONE, "SMU 0x1628a+1 open");

    /* Pipe 0 / Panel boundaries & non-panel neighbors */
    ck(rb_daw_wall_reason(0x540fu) == RB_DAW_WALL_NONE,  "AUX0 -1 open");
    ck(rb_daw_wall_reason(0x5410u) == RB_DAW_WALL_PANEL, "AUX0 lo blocked");
    ck(rb_daw_wall_reason(0x542bu) == RB_DAW_WALL_PANEL, "AUX0 hi blocked");
    ck(rb_daw_wall_reason(0x542cu) == RB_DAW_WALL_NONE,  "AUX1 lo open");
    ck(rb_daw_wall_reason(0x5448u) == RB_DAW_WALL_NONE,  "AUX2 lo open");

    ck(rb_daw_wall_reason(0x4fffu) == RB_DAW_WALL_NONE,  "OTG0 -1 open");
    ck(rb_daw_wall_reason(0x5000u) == RB_DAW_WALL_PANEL, "OTG0 lo blocked");
    ck(rb_daw_wall_reason(0x501cu) == RB_DAW_WALL_PANEL, "OTG0_MASTER_EN blocked");
    ck(rb_daw_wall_reason(0x506fu) == RB_DAW_WALL_PANEL, "OTG0 hi blocked");
    ck(rb_daw_wall_reason(0x5070u) == RB_DAW_WALL_NONE,  "OTG0 +1 open");
    ck(rb_daw_wall_reason(0x5081u) == RB_DAW_WALL_NONE,  "OTG1 open");
    ck(rb_daw_wall_reason(0x013fu) == RB_DAW_WALL_NONE,  "OTG0 b1 -1 open");
    ck(rb_daw_wall_reason(0x0140u) == RB_DAW_WALL_PANEL, "OTG0 b1 lo blocked");
    ck(rb_daw_wall_reason(0x0143u) == RB_DAW_WALL_PANEL, "OTG0 b1 hi blocked");
    ck(rb_daw_wall_reason(0x0144u) == RB_DAW_WALL_NONE,  "OTG1 b1 open");

    ck(rb_daw_wall_reason(0x3a9fu) == RB_DAW_WALL_NONE,  "HUBP0 -1 open");
    ck(rb_daw_wall_reason(0x3aa0u) == RB_DAW_WALL_PANEL, "HUBP0 lo blocked");
    ck(rb_daw_wall_reason(0x3b3fu) == RB_DAW_WALL_PANEL, "HUBP0 hi blocked");
    ck(rb_daw_wall_reason(0x3b40u) == RB_DAW_WALL_NONE,  "HUBP0 +1 open");
    ck(rb_daw_wall_reason(0x3b81u) == RB_DAW_WALL_NONE,  "HUBP1 open");

    ck(rb_daw_wall_reason(0x553fu) == RB_DAW_WALL_NONE,  "DIG0 -1 open");
    ck(rb_daw_wall_reason(0x5540u) == RB_DAW_WALL_PANEL, "DIG0 lo blocked");
    ck(rb_daw_wall_reason(0x563fu) == RB_DAW_WALL_PANEL, "DP0 hi blocked");
    ck(rb_daw_wall_reason(0x564bu) == RB_DAW_WALL_NONE,  "DIG1 open");
    ck(rb_daw_wall_reason(0x574bu) == RB_DAW_WALL_NONE,  "DIG2 open");

    ck(rb_daw_wall_reason(0x63cfu) == RB_DAW_WALL_NONE,  "PWRSEQ0 -1 open");
    ck(rb_daw_wall_reason(0x63d0u) == RB_DAW_WALL_PANEL, "PWRSEQ0 lo blocked");
    ck(rb_daw_wall_reason(0x63efu) == RB_DAW_WALL_PANEL, "PWRSEQ0 hi blocked");
    ck(rb_daw_wall_reason(0x63f0u) == RB_DAW_WALL_NONE,  "PWRSEQ0 +1 open");

    ck(rb_daw_wall_reason(0x5d47u) == RB_DAW_WALL_NONE,  "BL_PWM -1 open");
    ck(rb_daw_wall_reason(0x5d48u) == RB_DAW_WALL_PANEL, "BL_PWM lo blocked");
    ck(rb_daw_wall_reason(0x5d4bu) == RB_DAW_WALL_PANEL, "BL_PWM hi blocked");
    ck(rb_daw_wall_reason(0x5d4cu) == RB_DAW_WALL_NONE,  "BL_PWM +1 open");

    ck(rb_daw_wall_reason(0x5d8fu) == RB_DAW_WALL_NONE,  "DDC1 -1 open");
    ck(rb_daw_wall_reason(0x5d90u) == RB_DAW_WALL_PANEL, "DDC1 lo blocked");
    ck(rb_daw_wall_reason(0x5d93u) == RB_DAW_WALL_PANEL, "DDC1 hi blocked");
    ck(rb_daw_wall_reason(0x5d94u) == RB_DAW_WALL_NONE,  "DDC1 +1 open");
    ck(rb_daw_wall_reason(0x5dd5u) == RB_DAW_WALL_NONE,  "AUX_CTRL_0 -1 open");
    ck(rb_daw_wall_reason(0x5dd6u) == RB_DAW_WALL_PANEL, "AUX_CTRL_0 blocked");
    ck(rb_daw_wall_reason(0x5dd7u) == RB_DAW_WALL_NONE,  "AUX_CTRL_1 open");
}

static void case_aux2_boundaries_and_disjoint(void) {
    ck(rb_daw_is_aux2(0x5447u) == 0, "AUX2 -1 outside");
    ck(rb_daw_is_aux2(0x5448u) == 1, "AUX2 lo inside");
    ck(rb_daw_is_aux2(0x544eu) == 1, "AUX2 SW_DATA inside");
    ck(rb_daw_is_aux2(0x545fu) == 1, "AUX2 hi inside");
    ck(rb_daw_is_aux2(0x5460u) == 0, "AUX2 +1 outside");

    ck(rb_daw_is_aux2(0x5d97u) == 0, "DDC3 -1 outside");
    ck(rb_daw_is_aux2(0x5d98u) == 1, "DDC3 lo inside");
    ck(rb_daw_is_aux2(0x5d9bu) == 1, "DDC3 hi inside");
    ck(rb_daw_is_aux2(0x5d9cu) == 0, "DDC3 +1 outside");

    ck(rb_daw_is_aux2(0x5dd7u) == 0, "AUX_CTRL_2 -1 outside");
    ck(rb_daw_is_aux2(0x5dd8u) == 1, "AUX_CTRL_2 inside");
    ck(rb_daw_is_aux2(0x5dd9u) == 0, "AUX_CTRL_2 +1 outside");

    /* Sweep [0..0x20000]: ZERO overlap between AUX2 and any wall,
     * and every AUX2 address must PASS in rb_dcn_dal_action. */
    uint32_t aux2_cnt = 0;
    for (uint32_t dw = 0; dw <= 0x20000u; dw++) {
        if (rb_daw_is_aux2(dw)) {
            uint32_t out = 0;
            aux2_cnt++;
            ck(rb_daw_wall_reason(dw) == RB_DAW_WALL_NONE, "AUX2 never walled");
            ck(rb_dcn_dal_action(dw, &out) == RB_DCN_ACT_PASS, "AUX2 passes DCN map");
        }
    }
    ck(aux2_cnt == (24u + 4u + 1u), "exact AUX2 register count is 29");
}

static void case_decide_matrix(void) {
    uint32_t out = 0xdeadu, wr = 99u;

    /* Disarmed: always DROP even for AUX2 */
    ck(rb_daw_decide(0x5448u, RB_DCN_ENC_DWORD, 0u, 0u, 1u, &out, &wr) == RB_DAW_DEC_DROP,
       "disarmed drops AUX2");
    ck(out == 0x5448u && wr == RB_DAW_WALL_NONE, "DROP keeps input & WALL_NONE");

    /* Scoped AUX2 mode */
    ck(rb_daw_decide(0x5448u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_PASS,
       "AUX2 mode passes DP_AUX2_CONTROL");
    ck(out == 0x5448u && wr == RB_DAW_WALL_NONE, "AUX2 mode keeps DP_AUX2_CONTROL unchanged");
    ck(rb_daw_decide(0x5d98u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_PASS,
       "AUX2 mode passes DDC3");
    ck(rb_daw_decide(0x5dd8u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_PASS,
       "AUX2 mode passes AUX_CTRL_2");
    ck(rb_daw_decide(0x574bu, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_DROP,
       "AUX2 mode drops DIG2");
    ck(rb_daw_decide(0x5deeu, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_WALL && wr == RB_DAW_WALL_PHY,
       "AUX2 mode walls PHY");
    ck(rb_daw_decide(0x3658u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_WALL && wr == RB_DAW_WALL_DMCUB,
       "AUX2 mode walls DMCUB");
    ck(rb_daw_decide(0x16273u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_WALL && wr == RB_DAW_WALL_SMU,
       "AUX2 mode walls SMU");
    ck(rb_daw_decide(0x5410u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_WALL && wr == RB_DAW_WALL_PANEL,
       "AUX2 mode walls panel AUX0");
    ck(rb_daw_decide(0x5001u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_WALL && wr == RB_DAW_WALL_PANEL,
       "AUX2 mode walls panel OTG0");

    /* Full pass-through + remap */
    ck(rb_daw_decide(0x3561u, RB_DCN_ENC_DWORD, 1u, 0u, 1u, &out, &wr) == RB_DAW_DEC_REDIRECT,
       "full+remap redirects 0x3561");
    ck(out == 0x3549u && wr == RB_DAW_WALL_NONE, "full+remap redirects 0x3561->0x3549");
    ck(rb_daw_decide(0x3549u, RB_DCN_ENC_DWORD, 1u, 0u, 1u, &out, &wr) == RB_DAW_DEC_BLOCK,
       "full+remap blocks 0x3549");
    ck(out == 0x3549u, "full+remap blocks dangerous unmoved 0x3549");
    ck(rb_daw_decide(0x574bu, RB_DCN_ENC_DWORD, 1u, 0u, 1u, &out, &wr) == RB_DAW_DEC_PASS,
       "full+remap passes DIG2");
    ck(rb_daw_decide(0x5001u, RB_DCN_ENC_DWORD, 1u, 0u, 1u, &out, &wr) == RB_DAW_DEC_WALL && wr == RB_DAW_WALL_PANEL,
       "full+remap walls panel OTG0");

    /* Full pass-through deny-only (remap == 0): 0x3549 is in absdeny */
    ck(rb_daw_decide(0x3549u, RB_DCN_ENC_DWORD, 1u, 0u, 0u, &out, &wr) == RB_DAW_DEC_BLOCK,
       "deny-only blocks 0x3549");
    ck(rb_daw_decide(0x5448u, RB_DCN_ENC_DWORD, 1u, 0u, 0u, &out, &wr) == RB_DAW_DEC_PASS,
       "deny-only passes AUX2");

    /* Byte-encoded paths (e.g. AmdBiosParserHelper::writeReg32) */
    ck(rb_daw_decide(0x5448u << 2, RB_DCN_ENC_BYTE, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_PASS,
       "byte AUX2 passes");
    ck(out == (0x5448u << 2), "byte-encoded AUX2 passes unchanged");
    ck(rb_daw_decide(0x3561u << 2, RB_DCN_ENC_BYTE, 1u, 0u, 1u, &out, &wr) == RB_DAW_DEC_REDIRECT,
       "byte redirect matches");
    ck(out == (0x3549u << 2), "byte-encoded redirect re-encodes destination");
    ck(rb_daw_decide((0x3561u << 2) | 1u, RB_DCN_ENC_BYTE, 1u, 0u, 1u, &out, &wr) == RB_DAW_DEC_UNTRANSLATABLE,
       "misaligned byte address untranslatable (full+remap)");
    ck(out == ((0x3561u << 2) | 1u), "misaligned byte address refused");
    ck(rb_daw_decide((0x5448u << 2) | 2u, RB_DCN_ENC_BYTE, 0u, 1u, 0u, &out, &wr) == RB_DAW_DEC_UNTRANSLATABLE,
       "misaligned byte address untranslatable (aux2)");
    ck(out == ((0x5448u << 2) | 2u), "misaligned AUX2 byte address refused unchanged");
    ck(rb_daw_decide((0x5448u << 2) | 3u, RB_DCN_ENC_BYTE, 1u, 0u, 0u, &out, &wr) == RB_DAW_DEC_UNTRANSLATABLE,
       "misaligned byte address untranslatable (deny-only)");
    ck(rb_daw_decide(0x5448u, RB_DCN_ENC_NONE, 0u, 1u, 1u, &out, &wr) == RB_DAW_DEC_UNTRANSLATABLE,
       "enc=NONE untranslatable");
}

static void case_state_and_publish(void) {
    rb_daw_state_t st;
    memset(&st, 0, sizeof(st));

    ck(rb_daw_note_aux2(NULL, 0x5448u) == 0, "NULL aux2 safe");
    ck(rb_daw_note_wall(NULL, 0x5deeu, RB_DAW_WALL_PHY) == 0, "NULL wall safe");

    ck(rb_daw_note_aux2(&st, 0x5448u) == 1, "first aux2 write publishes");
    ck(rb_daw_note_aux2(&st, 0x544eu) == 0, "second aux2 write does not publish");
    ck(st.aux2_w == 2u && st.aux2_first == 0x5448u && st.aux2_last == 0x544eu,
       "aux2 first/last/count tracked");

    ck(rb_daw_note_wall(&st, 0x5deeu, RB_DAW_WALL_PHY) == 1, "first wall publishes");
    ck(rb_daw_note_wall(&st, 0x3658u, RB_DAW_WALL_DMCUB) == 0, "dmcub counted");
    ck(rb_daw_note_wall(&st, 0x16273u, RB_DAW_WALL_SMU) == 0, "smu counted");
    ck(rb_daw_note_wall(&st, 0x5410u, RB_DAW_WALL_PANEL) == 0, "panel counted");
    ck(st.wall_blk == 4u && st.wall_first == 0x5deeu &&
       st.wall_phy == 1u && st.wall_dmcub == 1u &&
       st.wall_smu == 1u && st.wall_panel == 1u,
       "all wall reason counters match");

    ck(rb_daw_publish_due(1u) == 1 && rb_daw_publish_due(2u) == 0 &&
       rb_daw_publish_due(255u) == 0 && rb_daw_publish_due(256u) == 1,
       "publish_due cadence 1 and every 256");

    ck(rb_daw_note_wait(NULL, 0x544cu, 1) == 0, "NULL note_wait safe");
    ck(rb_daw_note_aux2_read(NULL, 0x544cu, 0x7000001u) == 0, "NULL note_aux2_read safe");
    ck(rb_daw_note_wait(&st, 0x544au, 1) == 1, "first passed wait publishes");
    ck(rb_daw_note_wait(&st, 0x544cu, 1) == 0, "second passed wait does not publish");
    ck(rb_daw_note_wait(&st, 0x5fb6u, 0) == 1, "first skipped wait publishes");
    ck(st.wait_pass == 2u && st.wait_skip == 1u &&
       st.wait_first == 0x544au && st.wait_last == 0x544cu,
       "wait counters and first/last tracked");

    ck(rb_daw_note_aux2_read(&st, 0x5fb6u, 0x63333u) == 0, "non-AUX2 read ignored");
    ck(rb_daw_note_aux2_read(&st, 0x544cu, 0u) == 1, "first AUX2 read publishes");
    ck(rb_daw_note_aux2_read(&st, 0x544cu, 0x7000001u) == 1,
       "AUX_SW_DONE status read always publishes");
    ck(rb_daw_note_aux2_read(&st, 0x544eu, 0x120a8400u) == 0,
       "subsequent AUX2 data read uses cadence");
    ck(st.aux2_r == 3u && st.aux2_stat_last == 0x7000001u,
       "AUX2 read count and last status tracked");
}

static void case_selective_wait(void) {
    uint32_t dw = 0xdeadu;

    ck(rb_daw_need_wait_route(0u, 0u, 1u, RB_DCN_ENC_DWORD) == 0,
       "disarmed nowait never needs wait route");
    ck(rb_daw_need_wait_route(1u, 0u, 0u, RB_DCN_ENC_DWORD) == 0,
       "neither pass_all nor pass_aux2 needs wait route");
    ck(rb_daw_need_wait_route(1u, 0u, 1u, RB_DCN_ENC_NONE) == 0,
       "unknown enc refuses wait route");
    ck(rb_daw_need_wait_route(1u, 0u, 1u, RB_DCN_ENC_DWORD) == 1,
       "nowait + aux2 + enc needs wait route");
    ck(rb_daw_need_wait_route(1u, 1u, 0u, RB_DCN_ENC_BYTE) == 1,
       "nowait + pass_all + byte enc needs wait route");

    ck(rb_daw_should_wait(0x544cu, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &dw) == 1 && dw == 0x544cu,
       "AUX2 mode waits on DP_AUX2_SW_STATUS 0x544c");
    ck(rb_daw_should_wait(0x544au, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &dw) == 1 && dw == 0x544au,
       "AUX2 mode waits on DP_AUX2_ARB_CONTROL 0x544a");
    ck(rb_daw_should_wait(0x5414u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &dw) == 0 && dw == 0x5414u,
       "AUX2 mode skips walled panel AUX0_SW_STATUS");
    ck(rb_daw_should_wait(0x5fb6u, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &dw) == 0 && dw == 0x5fb6u,
       "AUX2 mode skips walled PHY register 0x5fb6");
    ck(rb_daw_should_wait(0x574bu, RB_DCN_ENC_DWORD, 0u, 1u, 1u, &dw) == 0 && dw == 0x574bu,
       "AUX2 mode skips dropped DIG2 register");
    ck(rb_daw_should_wait(0x3658u, RB_DCN_ENC_DWORD, 1u, 0u, 1u, &dw) == 0,
       "full+remap mode skips walled DMCUB wait");
    ck(rb_daw_should_wait(0x3561u, RB_DCN_ENC_DWORD, 1u, 0u, 1u, &dw) == 1 && dw == 0x3561u,
       "full+remap waits on redirectable register");
    ck(rb_daw_should_wait(0x3549u, RB_DCN_ENC_DWORD, 1u, 0u, 1u, &dw) == 0,
       "full+remap skips blocked unmoved register");
    ck(rb_daw_should_wait(0x544cu << 2, RB_DCN_ENC_BYTE, 0u, 1u, 1u, &dw) == 1 && dw == 0x544cu,
       "byte-encoded AUX2 wait translates");
    ck(rb_daw_should_wait((0x544cu << 2) | 1u, RB_DCN_ENC_BYTE, 0u, 1u, 1u, &dw) == 0,
       "misaligned byte wait refused");
    ck(rb_daw_should_wait(0x544cu, RB_DCN_ENC_NONE, 0u, 1u, 1u, &dw) == 0,
       "enc=NONE wait refused");
}

int dalwrite_tests(void) {
    fails = 0;
    case_wall_boundaries();
    case_aux2_boundaries_and_disjoint();
    case_decide_matrix();
    case_state_and_publish();
    case_selective_wait();
    if (fails == 0)
        printf("dalwrite: ok\n");
    return fails;
}
