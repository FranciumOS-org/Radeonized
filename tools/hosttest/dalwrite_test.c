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

    /* 3bnd-u: the OTG0 block is 0x4fea..0x5062 (header). OTG1 H/V (0x506a..0x506f)
     * is no longer a source wall; it is pipe-only (rb_daw_pipe_only). */
    ck(rb_daw_wall_reason(0x4fe9u) == RB_DAW_WALL_NONE,  "OTG0 -1 open");
    ck(rb_daw_wall_reason(0x4feau) == RB_DAW_WALL_PANEL, "OTG0_OTG_H_TOTAL blocked");
    ck(rb_daw_wall_reason(0x4fffu) == RB_DAW_WALL_PANEL, "OTG0 0x4fff blocked");
    ck(rb_daw_wall_reason(0x5000u) == RB_DAW_WALL_PANEL, "OTG0 lo blocked");
    ck(rb_daw_wall_reason(0x501cu) == RB_DAW_WALL_PANEL, "OTG0_MASTER_EN blocked");
    ck(rb_daw_wall_reason(0x5062u) == RB_DAW_WALL_PANEL, "OTG0_SPARE_REGISTER blocked");
    ck(rb_daw_wall_reason(0x5063u) == RB_DAW_WALL_NONE,  "OTG0 +1 open (no register)");
    ck(rb_daw_wall_reason(0x3615u) == RB_DAW_WALL_NONE,  "OTG0_INTERRUPT_DEST -1 open");
    ck(rb_daw_wall_reason(0x3616u) == RB_DAW_WALL_PANEL, "OTG0_INTERRUPT_DEST blocked");
    ck(rb_daw_wall_reason(0x3617u) == RB_DAW_WALL_NONE,  "OTG1_INTERRUPT_DEST open");
    ck(rb_daw_wall_reason(0x506au) == RB_DAW_WALL_NONE,  "OTG1_OTG_H_TOTAL not source-walled");
    ck(rb_daw_wall_reason(0x506fu) == RB_DAW_WALL_NONE,  "OTG1_OTG_V_TOTAL not source-walled");
    ck(rb_daw_wall_reason(0x5070u) == RB_DAW_WALL_NONE,  "OTG1 +1 open");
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

/* 3bnd-d: -rbgpudaldmub. Offsets are BASE_IDX 2 offsets from
 * third_party/linux-ref/dcn_3_1_2_offset.h; abs = 0x34c0 + offset. */
static void case_dmub_allowlist(void) {
    const uint32_t b = 0x34c0u;
    /* Window edges. */
    ck(rb_daw_is_dmub_window(0x3637u) == 0, "DMCUB window -1 outside");
    ck(rb_daw_is_dmub_window(0x3638u) == 1, "DMCUB window lo inside");
    ck(rb_daw_is_dmub_window(0x36ffu) == 1, "DMCUB window hi inside");
    ck(rb_daw_is_dmub_window(0x3700u) == 0, "DMCUB window +1 outside");

    /* Named DMCUB_* offsets that must pass, and the boundaries of each range. */
    ck(rb_daw_dmub_allowed(b + 0x17au), "DMCUB_RBBMIF_SEC_CNTL allowed");
    ck(rb_daw_dmub_allowed(b + 0x18eu), "DMCUB_REGION0_OFFSET lo allowed");
    ck(rb_daw_dmub_allowed(b + 0x193u), "DMCUB_REGION2_OFFSET_HIGH hi allowed");
    ck(rb_daw_dmub_allowed(b + 0x196u), "DMCUB_REGION4_OFFSET lo allowed");
    ck(rb_daw_dmub_allowed(b + 0x1f2u), "DMCUB_SCRATCH15 hi allowed");
    ck(rb_daw_dmub_allowed(b + 0x1f6u), "DMCUB_CNTL allowed");
    ck(rb_daw_dmub_allowed(b + 0x1f8u), "DMCUB_GPINT_DATAIN1 allowed");
    ck(rb_daw_dmub_allowed(b + 0x1fdu), "DMCUB_TIMER_CURRENT allowed");
    ck(rb_daw_dmub_allowed(b + 0x1ffu), "DMCUB_PROC_ID allowed");
    ck(rb_daw_dmub_allowed(b + 0x200u), "DMCUB_CNTL2 allowed");
    ck(rb_daw_dmub_allowed(0x36b6u) && rb_daw_dmub_allowed(RB_DMUB_CNTL_ABS),
       "DMCUB_CNTL abs constant matches");
    ck(rb_daw_dmub_allowed(0x36c0u) && rb_daw_dmub_allowed(RB_DMUB_CNTL2_ABS),
       "DMCUB_CNTL2 abs constant matches");
    ck(rb_daw_dmub_allowed(RB_DMUB_SCRATCH0_ABS), "DMCUB_SCRATCH0 allowed");
    ck(rb_daw_dmub_allowed(RB_DMUB_INBOX1_WPTR_ABS), "DMCUB_INBOX1_WPTR allowed");
    ck(rb_daw_dmub_allowed(RB_DMUB_INBOX1_RPTR_ABS), "DMCUB_INBOX1_RPTR allowed");

    /* Denied: RBBMIF_* (not DMCUB_), the holes, and the MPCC/DP offsets. */
    ck(!rb_daw_dmub_allowed(b + 0x179u), "0x179 outside range denied");
    ck(!rb_daw_dmub_allowed(b + 0x17bu), "0x17b hole denied");
    ck(!rb_daw_dmub_allowed(b + 0x17fu), "RBBMIF_TIMEOUT denied");
    ck(!rb_daw_dmub_allowed(b + 0x185u), "RBBMIF_STATUS_FLAG denied");
    ck(!rb_daw_dmub_allowed(b + 0x186u), "hole 0x186 denied");
    ck(!rb_daw_dmub_allowed(b + 0x18du), "hole 0x18d denied");
    ck(!rb_daw_dmub_allowed(b + 0x194u), "hole 0x194 denied");
    ck(!rb_daw_dmub_allowed(b + 0x195u), "hole 0x195 denied");
    ck(!rb_daw_dmub_allowed(b + 0x1f3u), "hole 0x1f3 denied");
    ck(!rb_daw_dmub_allowed(b + 0x1f5u), "hole 0x1f5 denied");
    ck(!rb_daw_dmub_allowed(b + 0x1feu), "hole 0x1fe denied");
    ck(!rb_daw_dmub_allowed(b + 0x201u), "0x201 (MPCC block) denied");
    ck(!rb_daw_dmub_allowed(0x36d4u), "DP_DPHY_SYM32_SAT_VC_STATUS3 0x36d4 denied");
    ck(!rb_daw_dmub_allowed(0x36ffu), "window hi (0x23f MPCC) denied");
    ck(!rb_daw_dmub_allowed(0x3637u), "outside window denied");
    ck(!rb_daw_dmub_allowed(0x5410u), "DP_AUX0 denied");

    /* Exact count: 1 + 6 + 93 + 8 + 2 named DMCUB_* registers at BASE_IDX 2. */
    uint32_t n = 0;
    for (uint32_t dw = 0x3638u; dw <= 0x36ffu; dw++)
        if (rb_daw_dmub_allowed(dw)) n++;
    ck(n == 110u, "exactly 110 DMCUB_* registers allowed");
}

static void case_dmub_decide(void) {
    uint32_t out = 0xdeadu, wr = 99u;
    const uint32_t D = RB_DCN_ENC_DWORD, Y = RB_DCN_ENC_BYTE;

    /* DMCUB arm alone: named register passes, the rest of the window drops
     * exactly as it does with no arm at all, and the other walls stay put. */
    ck(rb_daw_decide_dmub(0x36b6u, D, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_PASS &&
       out == 0x36b6u && wr == RB_DAW_WALL_NONE, "dmub-only: CNTL passes");
    ck(rb_daw_decide_dmub(0x36d4u, D, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP &&
       wr == RB_DAW_WALL_NONE, "dmub-only: DP_DPHY in window dropped, not walled");
    ck(rb_daw_decide_dmub(0x5410u, D, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "dmub-only: panel write dropped");
    ck(rb_daw_decide_dmub(0x5deeu, D, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "dmub-only: PHY write dropped");
    ck(rb_daw_decide_dmub(0x544cu, D, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "dmub-only: AUX2 write dropped (aux2 arm off)");
    ck(rb_daw_decide_dmub((0x36b6u << 2), Y, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_PASS,
       "dmub-only byte-encoded CNTL passes");
    ck(rb_daw_decide_dmub(((0x36b6u << 2) | 1u), Y, 0, 0, 1, 0, &out, &wr) ==
       RB_DAW_DEC_DROP, "dmub-only misaligned byte dropped (as with no arm)");
    ck(rb_daw_decide_dmub(0x36b6u, RB_DCN_ENC_NONE, 0, 0, 1, 0, &out, &wr) ==
       RB_DAW_DEC_DROP, "dmub-only enc NONE dropped");

    /* With the DMCUB arm off, every window write is still the wall. */
    ck(rb_daw_decide_dmub(0x36b6u, D, 1, 0, 0, 0, &out, &wr) == RB_DAW_DEC_WALL &&
       wr == RB_DAW_WALL_DMCUB, "dmub off: pass_all still walls CNTL");
    ck(rb_daw_decide(0x36b6u, D, 1, 0, 0, &out, &wr) == RB_DAW_DEC_WALL,
       "rb_daw_decide wrapper: CNTL still walled");
    ck(rb_daw_decide(0x36b6u, D, 0, 1, 0, &out, &wr) == RB_DAW_DEC_WALL,
       "rb_daw_decide wrapper: aux2 arm still walls CNTL");

    /* DMCUB arm with pass_all: allowed passes (no redirect), the rest walls. */
    ck(rb_daw_decide_dmub(0x36b6u, D, 1, 0, 1, 1, &out, &wr) == RB_DAW_DEC_PASS,
       "full+dmub: CNTL passes without remap");
    ck(rb_daw_decide_dmub(0x36d4u, D, 1, 0, 1, 1, &out, &wr) == RB_DAW_DEC_WALL &&
       wr == RB_DAW_WALL_DMCUB, "full+dmub: DP_DPHY still walled");
    ck(rb_daw_decide_dmub(0x5deeu, D, 1, 0, 1, 1, &out, &wr) == RB_DAW_DEC_WALL &&
       wr == RB_DAW_WALL_PHY, "full+dmub: PHY still walled");
    ck(rb_daw_decide_dmub(0x5410u, D, 1, 0, 1, 0, &out, &wr) == RB_DAW_DEC_WALL &&
       wr == RB_DAW_WALL_PANEL, "full+dmub: panel still walled");

    /* DMCUB arm with aux2: the window still walls for non-DMCUB_ names
     * (not dropped, since another arm is on), and AUX2 passes. */
    ck(rb_daw_decide_dmub(0x36d4u, D, 0, 1, 1, 0, &out, &wr) == RB_DAW_DEC_WALL &&
       wr == RB_DAW_WALL_DMCUB, "aux2+dmub: DP_DPHY walled");
    ck(rb_daw_decide_dmub(0x544cu, D, 0, 1, 1, 0, &out, &wr) == RB_DAW_DEC_PASS,
       "aux2+dmub: AUX2 passes");
    ck(rb_daw_decide_dmub(0x5410u, D, 0, 1, 1, 0, &out, &wr) == RB_DAW_DEC_WALL &&
       wr == RB_DAW_WALL_PANEL, "aux2+dmub: panel still walled");
    /* Outside the window, pass_dmub alone does not open anything. */
    ck(rb_daw_decide_dmub(0x3637u, D, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "dmub-only: register just below the window dropped");

    /* Waits are unchanged: the wrapper and should_wait never open DMCUB. */
    uint32_t dw = 0;
    ck(rb_daw_should_wait(0x36b6u, D, 1, 0, 1, &dw) == 0,
       "full+remap wait on DMCUB_CNTL stays short-circuited");
}

static void case_dmub_release(void) {
    uint32_t out = 0xdeadu;
    /* The first MMIO value Apple's DAL writes to DMCUB_CNTL (3bnd-c) carries
     * DMCUB_ENABLE; the second clears it. */
    ck(rb_dmub_enable_set(0x001b00c6u) == 1, "CNTL 0x1b00c6 has ENABLE");
    ck(rb_dmub_enable_set(0x001800c6u) == 0, "CNTL 0x1800c6 has no ENABLE");
    ck(rb_dmub_enable_set(0x00010000u) == 1, "ENABLE alone");
    ck(rb_dmub_enable_set(0x0000fffeu) == 0, "ENABLE bit 16 is not bit 15");
    ck(rb_dmub_enable_set(0u) == 0, "zero has no ENABLE");

    ck(rb_dmub_release_decide(1u, &out) == RB_DMUB_REL_CLEARED && out == 0u,
       "CNTL2 bit 0 set: cleared to 0");
    ck(rb_dmub_release_decide(0xffu, &out) == RB_DMUB_REL_CLEARED && out == 0xfeu,
       "CNTL2 0xff: only bit 0 cleared");
    ck(rb_dmub_release_decide(0u, &out) == RB_DMUB_REL_ALREADY && out == 0u,
       "CNTL2 0: no write");
    ck(rb_dmub_release_decide(0xfffffffeu, &out) == RB_DMUB_REL_ALREADY &&
       out == 0xfffffffeu, "CNTL2 bit 0 clear: no write, value kept");
    ck(rb_dmub_readback_ok(0u) == 1, "readback 0 ok");
    ck(rb_dmub_readback_ok(1u) == 0, "readback 1 is still set");
    ck(RB_DMUB_CNTL2_SOFT_RESET == 1u && RB_DMUB_CNTL_ENABLE == (1u << 16),
       "bit positions match sh_mask (CNTL2 bit 0, CNTL bit 16)");
}

/* 3bnd-f: the release on any route. Units, the self check, the retry bound and
 * the publish sentinel are all pure; the plugin only supplies the values. */
static void case_dmub_route_self(void) {
    /* Accessor units follow the gate, not the route that carried the write. */
    ck(rb_dmub_arg(0x36c0u, RB_DCN_ENC_DWORD) == 0x36c0u, "arg: dword unit is the dword");
    ck(rb_dmub_arg(0x36c0u, RB_DCN_ENC_BYTE) == 0xdb00u, "arg: byte unit is the dword x4 (0x36c0 -> 0xdb00)");
    ck(rb_dmub_arg(0x36c0u, RB_DCN_ENC_NONE) == RB_DMUB_ARG_BAD, "arg: no units is BAD, not a dword");
    ck(rb_dmub_arg(0x36c0u, 7u) == RB_DMUB_ARG_BAD, "arg: unknown units is BAD");

    /* Self: the floor, alignment and the kext band for the vtable word. */
    ck(rb_dmub_self_why(0u, 0u) == RB_DMUB_SELF_NULL, "self: NULL");
    ck(rb_dmub_self_why(0xffffff7f80001000ull, 0xffffff7f80002000ull) == RB_DMUB_SELF_HEAP,
       "self: below the kalloc floor");
    ck(rb_dmub_self_why(0xffffff8000001005ull, 0xffffff7f80002000ull) == RB_DMUB_SELF_HEAP,
       "self: misaligned");
    ck(rb_dmub_self_why(0xffffff8000001000ull, 0u) == RB_DMUB_SELF_VT,
       "self: vtable word zero is not a kext symbol");
    ck(rb_dmub_self_why(0xffffff8000001000ull, 0xffffff7f7fffffffull) == RB_DMUB_SELF_VT,
       "self: vtable just below the kext band");
    ck(rb_dmub_self_why(0xffffff8000001000ull, 0xffffff8000000000ull) == RB_DMUB_SELF_VT,
       "self: vtable at the band ceiling");
    ck(rb_dmub_self_why(0xffffff8000001000ull, 0xffffff7f80002000ull) == RB_DMUB_SELF_OK,
       "self: a valid object and vtable");
    ck(rb_dmub_self_still(0xffffff7f80002000ull, 0xffffff7f80002000ull) == 1,
       "self: unchanged vtable is still live");
    ck(rb_dmub_self_still(0xffffff7f80003000ull, 0xffffff7f80002000ull) == 0,
       "self: changed vtable is GONE");
    ck(rb_dmub_self_still(0u, 0u) == 0, "self: an uncaptured vtable never matches");

    /* CNTL2 publishes the sentinel unless it was read. */
    ck(rb_dmub_cntl2_publish(0u, 0u) == RB_DMUB_UNREAD, "cntl2: unread publishes 0xffffffff");
    ck(rb_dmub_cntl2_publish(0u, 1u) == RB_DMUB_UNREAD, "cntl2: unread ignores the seed");
    ck(rb_dmub_cntl2_publish(1u, 0u) == 0u, "cntl2: a read zero is a zero");
    ck(rb_dmub_cntl2_publish(1u, 5u) == 5u, "cntl2: a read value is kept");

    /* Retry: pending, ENABLE still last, a self, and under the bound. */
    ck(rb_dmub_retry_go(1u, 1u, 1u, 0u) == 1, "retry: all terms present");
    ck(rb_dmub_retry_go(1u, 1u, 1u, RB_DMUB_RETRY_MAX - 1u) == 1, "retry: last allowed attempt");
    ck(rb_dmub_retry_go(1u, 1u, 1u, RB_DMUB_RETRY_MAX) == 0, "retry: bound is a hard stop");
    ck(rb_dmub_retry_go(0u, 1u, 1u, 0u) == 0, "retry: not pending, no attempt");
    ck(rb_dmub_retry_go(1u, 0u, 1u, 0u) == 0, "retry: ENABLE not last, no attempt");
    ck(rb_dmub_retry_go(1u, 1u, 0u, 0u) == 0, "retry: no self, no attempt");

    /* Samples: the budget is a hard stop. */
    ck(rb_dmub_sample_due(0u) == 1 && rb_dmub_sample_due(RB_DMUB_SAMPLE_MAX - 1u) == 1,
       "sample: inside the budget");
    ck(rb_dmub_sample_due(RB_DMUB_SAMPLE_MAX) == 0, "sample: budget is a hard stop");

    /* 3bnd-l: the live sampler's inbox verdict. Three guards, one break each:
     * no previous sample -> not advanced (have_prev), equal -> not advanced
     * (changed, not merely read), different -> advanced. */
    ck(rb_dmub_live_advanced(0, 0x10u, 0x20u) == 0u, "live: no previous sample is not advanced");
    ck(rb_dmub_live_advanced(1, 0x10u, 0x10u) == 0u, "live: unchanged pointer is not advanced");
    ck(rb_dmub_live_advanced(1, 0x10u, 0x20u) == 1u, "live: moved pointer is advanced");
    ck(RB_DMUB_LIVE_MS == 2000u, "live: 2 s cadence");

    /* Route numbers are distinct, nonzero, and not the NONE sentinel. */
    ck(RB_DMUB_ROUTE_W2 != RB_DMUB_ROUTE_W4 && RB_DMUB_ROUTE_W4 != RB_DMUB_ROUTE_ATOM &&
       RB_DMUB_ROUTE_ATOM != RB_DMUB_ROUTE_BIOS && RB_DMUB_ROUTE_BIOS != RB_DMUB_ROUTE_W2,
       "routes: four distinct values");
    ck(RB_DMUB_ROUTE_NONE != RB_DMUB_ROUTE_W2 && RB_DMUB_ROUTE_NONE != RB_DMUB_ROUTE_BIOS,
       "routes: NONE is not a route");
}

static void case_dmub_counters(void) {
    rb_daw_state_t st;
    memset(&st, 0, sizeof st);
    ck(rb_daw_note_dmub_pass(&st) == 1 && st.dmub_pass == 1, "dmub pass first publishes");
    uint32_t pubs = 0;
    for (int i = 0; i < 255; i++)
        pubs += (uint32_t)rb_daw_note_dmub_pass(&st);
    ck(st.dmub_pass == 256u && pubs == 1u, "dmub pass publishes at 256, not between");
    ck(rb_daw_note_dmub_deny(&st) == 1 && st.dmub_deny == 1, "dmub deny first publishes");
    ck(rb_daw_note_dmub_pass(NULL) == 0 && rb_daw_note_dmub_deny(NULL) == 0,
       "NULL state publishes nothing");
}

/* 3bnd-d: the wait route and the wait decision under the DMCUB arm. An
 * allowed DMCUB_* wait must run for real; everything else is unchanged. */
static void case_dmub_wait(void) {
    uint32_t dw = 0;
    const uint32_t D = RB_DCN_ENC_DWORD;

    ck(rb_daw_need_wait_route_dmub(0u, 0u, 0u, 1u, D) == 1,
       "DMCUB arm alone wants the wait route");
    ck(rb_daw_need_wait_route_dmub(0u, 0u, 0u, 0u, D) == 0,
       "no arm: no wait route");
    ck(rb_daw_need_wait_route_dmub(1u, 0u, 0u, 0u, D) == 0,
       "nowait alone: route unchanged (no pass arm)");
    ck(rb_daw_need_wait_route_dmub(1u, 1u, 0u, 0u, D) == 1,
       "pass_all + nowait: route unchanged");
    ck(rb_daw_need_wait_route_dmub(1u, 0u, 0u, 1u, RB_DCN_ENC_NONE) == 0,
       "enc NONE: no route even with DMCUB arm");

    ck(rb_daw_should_wait_dmub(0x36b6u, D, 0u, 0u, 1u, 0u, &dw) == 1 && dw == 0x36b6u,
       "DMCUB arm alone: DMCUB_CNTL wait runs for real");
    ck(rb_daw_should_wait_dmub(0x36c0u, D, 0u, 0u, 1u, 1u, &dw) == 1,
       "DMCUB arm + remap: DMCUB_CNTL2 wait runs");
    ck(rb_daw_should_wait_dmub(0x3696u, D, 1u, 0u, 1u, 0u, &dw) == 1,
       "DMCUB arm + pass_all: INBOX1_WPTR wait runs");
    ck(rb_daw_should_wait_dmub(((0x36b6u) << 2), RB_DCN_ENC_BYTE, 0u, 0u, 1u, 0u, &dw) == 1
       && dw == 0x36b6u, "byte-encoded DMCUB wait translates and runs");
    ck(rb_daw_should_wait_dmub(((0x36b6u) << 2) | 1u, RB_DCN_ENC_BYTE, 0u, 0u, 1u, 0u, &dw) == 0,
       "misaligned byte DMCUB wait refused");

    ck(rb_daw_should_wait_dmub(0x36d4u, D, 0u, 0u, 1u, 0u, &dw) == 0,
       "DP_DPHY in window: wait stays short-circuited");
    ck(rb_daw_should_wait_dmub(0x36fcu, D, 0u, 0u, 1u, 0u, &dw) == 0,
       "MPCC offset in window: wait stays short-circuited");
    ck(rb_daw_should_wait_dmub(0x5410u, D, 0u, 0u, 1u, 0u, &dw) == 0,
       "panel wait: stays short-circuited under DMCUB arm");
    ck(rb_daw_should_wait_dmub(0x36b6u, D, 1u, 0u, 0u, 0u, &dw) == 0,
       "DMCUB arm off: walled wait unchanged");
    ck(rb_daw_should_wait(0x36b6u, D, 1u, 0u, 1u, &dw) == 0,
       "old wrapper: DMCUB wait still short-circuited");
}

/* Sweep: with the DMCUB arm OFF the new decision is the old one for every
 * offset, and with it ON the only change is the 110 allowed DMCUB_* dwords. */
static void case_dmub_wait_invariance(void) {
    uint32_t combo;
    for (combo = 0u; combo < 8u; combo++) {
        const uint32_t pa = combo & 1u, ax = (combo >> 1) & 1u, rm = (combo >> 2) & 1u;
        uint32_t changed = 0u;
        uint32_t dw;
        for (dw = 0u; dw <= 0x40000u; dw++) {
            uint32_t d1 = 0xffffu, d2 = 0xffffu, d3 = 0xffffu;
            const int oldv = rb_daw_should_wait(dw, RB_DCN_ENC_DWORD, pa, ax, rm, &d1);
            const int off0 = rb_daw_should_wait_dmub(dw, RB_DCN_ENC_DWORD, pa, ax, 0u, rm, &d2);
            const int on1  = rb_daw_should_wait_dmub(dw, RB_DCN_ENC_DWORD, pa, ax, 1u, rm, &d3);
            ck(oldv == off0 && d1 == d2, "DMCUB arm off: wait decision identical to old");
            if (on1 != oldv) {
                changed++;
                ck(on1 == 1 && rb_daw_dmub_allowed(dw),
                   "DMCUB arm on: only allowed DMCUB_* waits change");
            }
            ck(!(oldv == 1 && on1 == 0), "DMCUB arm on: never removes a wait that ran");
        }
        ck(changed == 110u, "DMCUB arm on: exactly 110 waits change in every combo");
    }
}

int dalwrite_tests(void) {
    fails = 0;
    case_wall_boundaries();
    case_aux2_boundaries_and_disjoint();
    case_decide_matrix();
    case_state_and_publish();
    case_selective_wait();
    case_dmub_allowlist();
    case_dmub_decide();
    case_dmub_release();
    case_dmub_route_self();
    case_dmub_counters();
    case_dmub_wait();
    case_dmub_wait_invariance();
    if (fails == 0)
        printf("dalwrite: ok\n");
    return fails;
}
