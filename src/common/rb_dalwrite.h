/* rb_dalwrite.h - 3daw: DAL write safety wall & scoped AUX2 pass-through.
 *
 * Pure freestanding C shared between the plugin and hosttest.
 * Every boundary and invariant is tested in tools/hosttest/dalwrite_test.c.
 */
#ifndef RB_DALWRITE_H
#define RB_DALWRITE_H

#include <stdint.h>
#include "rb_dcn_addr.h"

/* Always-on write safety wall reason codes. */
#define RB_DAW_WALL_NONE  0u
#define RB_DAW_WALL_PHY   1u  /* DPCS/RDPCS wedge band [0x5de8..0x624e]        */
#define RB_DAW_WALL_DMCUB 2u  /* Pre-OS DMCUB [0x3638..0x36ff]                 */
#define RB_DAW_WALL_SMU   3u  /* Navi21 SMU11 mailbox (0x16273/0x16274/0x1628a)*/
#define RB_DAW_WALL_PANEL 4u  /* Pipe 0 / eDP panel owned by RBAMDFramebuffer  */

/* Unified write gate outcomes. */
#define RB_DAW_DEC_DROP           0u
#define RB_DAW_DEC_WALL           1u
#define RB_DAW_DEC_PASS           2u
#define RB_DAW_DEC_REDIRECT       3u
#define RB_DAW_DEC_BLOCK          4u
#define RB_DAW_DEC_UNTRANSLATABLE 5u

/* Non-zero wall reason if `abs_dw` must NEVER be written by Apple's DAL. */
static inline uint32_t rb_daw_wall_reason(uint32_t abs_dw)
{
    /* 1. RDPCS/DPCS wedge band (undefined DPCS 3.0.0 offsets + PHY regs). */
    if (abs_dw >= 0x5de8u && abs_dw <= 0x624eu)
        return RB_DAW_WALL_PHY;

    /* 2. DMCUB block (BASE_IDX 2 0x0178..0x023f -> abs 0x3638..0x36ff). */
    if (abs_dw >= 0x3638u && abs_dw <= 0x36ffu)
        return RB_DAW_WALL_DMCUB;

    /* 3. Navi21 SMU11 mailbox registers (rembrandt uses SMU13). */
    if (abs_dw == 0x16273u || abs_dw == 0x16274u || abs_dw == 0x1628au)
        return RB_DAW_WALL_SMU;

    /* 4. Pipe 0 / internal eDP panel owned by RBAMDFramebuffer. */
    if ((abs_dw >= 0x5410u && abs_dw <= 0x542bu) || /* DP_AUX0              */
        (abs_dw >= 0x5000u && abs_dw <= 0x506fu) || /* OTG0 (BASE_IDX 2)    */
        (abs_dw >= 0x0140u && abs_dw <= 0x0143u) || /* OTG0 pixel rate (b1) */
        (abs_dw >= 0x3aa0u && abs_dw <= 0x3b3fu) || /* HUBP0/HUBPREQ0/RET0  */
        (abs_dw >= 0x5540u && abs_dw <= 0x563fu) || /* DIG0 + DP0           */
        (abs_dw >= 0x63d0u && abs_dw <= 0x63efu) || /* PWRSEQ0              */
        (abs_dw >= 0x5d48u && abs_dw <= 0x5d4bu) || /* DCN 3.0.2 BL_PWM     */
        (abs_dw >= 0x5d90u && abs_dw <= 0x5d93u) || /* DC_GPIO_DDC1         */
        abs_dw == 0x5dd6u)                          /* DC_GPIO_AUX_CTRL_0   */
        return RB_DAW_WALL_PANEL;

    return RB_DAW_WALL_NONE;
}

/* Surgical AUX2 allowlist for USB-C external display DPCD/EDID probing. */
static inline int rb_daw_is_aux2(uint32_t abs_dw)
{
    if (abs_dw >= 0x5448u && abs_dw <= 0x545fu)     /* DP_AUX2_*            */
        return 1;
    if (abs_dw >= 0x5d98u && abs_dw <= 0x5d9bu)     /* DC_GPIO_DDC3_*       */
        return 1;
    if (abs_dw == 0x5dd8u)                          /* DC_GPIO_AUX_CTRL_2   */
        return 1;
    return 0;
}

/* Decide what to do with one DAL write (`arg`, encoded per `enc`).
 * `*out` is always written (re-encoded destination on REDIRECT, unchanged input
 * on all other outcomes). `*wall_reason` is always initialized to NONE or the
 * non-zero RB_DAW_WALL_* code when returning RB_DAW_DEC_WALL. */
static inline uint32_t rb_daw_decide(uint32_t arg, uint32_t enc,
                                     uint32_t pass_all, uint32_t pass_aux2,
                                     uint32_t remap, uint32_t *out,
                                     uint32_t *wall_reason)
{
    uint32_t dw, wr, act;

    if (out) { *out = arg; }
    if (wall_reason) { *wall_reason = RB_DAW_WALL_NONE; }

    if (pass_all == 0u && pass_aux2 == 0u)
        return RB_DAW_DEC_DROP;

    if (enc == RB_DCN_ENC_DWORD) {
        dw = arg;
    } else if (enc == RB_DCN_ENC_BYTE) {
        if (arg & 3u)
            return RB_DAW_DEC_UNTRANSLATABLE;
        dw = arg >> 2;
    } else {
        return RB_DAW_DEC_UNTRANSLATABLE;
    }

    wr = rb_daw_wall_reason(dw);
    if (wr != RB_DAW_WALL_NONE) {
        if (wall_reason) { *wall_reason = wr; }
        return RB_DAW_DEC_WALL;
    }

    if (pass_all == 0u) {
        return rb_daw_is_aux2(dw) ? RB_DAW_DEC_PASS : RB_DAW_DEC_DROP;
    }

    if (remap != 0u) {
        act = rb_dcn_dal_action_enc(arg, enc, out);
        if (act == RB_DCN_ACT_REDIRECT)
            return RB_DAW_DEC_REDIRECT;
        if (act == RB_DCN_ACT_BLOCK)
            return RB_DAW_DEC_BLOCK;
        if (act == RB_DCN_ACT_UNTRANSLATABLE)
            return RB_DAW_DEC_UNTRANSLATABLE;
        return RB_DAW_DEC_PASS;
    }

    return rb_dcn_abs_is_denied(dw) ? RB_DAW_DEC_BLOCK : RB_DAW_DEC_PASS;
}

typedef struct {
    uint64_t aux2_w;
    uint32_t aux2_first;
    uint32_t aux2_last;
    uint64_t aux2_r;
    uint32_t aux2_stat_last;
    uint32_t wait_armed;
    uint32_t wait_routed;
    uint64_t wait_pass;
    uint64_t wait_skip;
    uint32_t wait_first;
    uint32_t wait_last;
    uint64_t wall_blk;
    uint32_t wall_first;
    uint64_t wall_phy;
    uint64_t wall_dmcub;
    uint64_t wall_smu;
    uint64_t wall_panel;
} rb_daw_state_t;

static inline int rb_daw_publish_due(uint64_t count)
{
    return (count == 1u || (count & 0xffu) == 0u) ? 1 : 0;
}

static inline int rb_daw_need_wait_route(uint32_t nowait_armed,
                                         uint32_t pass_all,
                                         uint32_t pass_aux2,
                                         uint32_t enc)
{
    if (nowait_armed == 0u || enc == RB_DCN_ENC_NONE)
        return 0;
    return (pass_all != 0u || pass_aux2 != 0u) ? 1 : 0;
}

/* Decide whether generic_reg_wait(arg) should run for real instead of
 * returning early under -rbgpudalnowait. Returns 1 ONLY when a write to `arg`
 * is allowed to reach hardware under the current policy (PASS or REDIRECT);
 * walled, dropped, blocked and untranslatable registers stay short-circuited. */
static inline int rb_daw_should_wait(uint32_t arg, uint32_t enc,
                                     uint32_t pass_all, uint32_t pass_aux2,
                                     uint32_t remap, uint32_t *dw_out)
{
    uint32_t out = 0u, wr = RB_DAW_WALL_NONE;
    uint32_t dec;
    if (dw_out) { *dw_out = 0u; }
    if (enc == RB_DCN_ENC_DWORD) {
        if (dw_out) { *dw_out = arg; }
    } else if (enc == RB_DCN_ENC_BYTE) {
        if (arg & 3u)
            return 0;
        if (dw_out) { *dw_out = arg >> 2; }
    } else {
        return 0;
    }
    dec = rb_daw_decide(arg, enc, pass_all, pass_aux2, remap, &out, &wr);
    return (dec == RB_DAW_DEC_PASS || dec == RB_DAW_DEC_REDIRECT) ? 1 : 0;
}

static inline int rb_daw_note_wait(rb_daw_state_t *st, uint32_t abs_dw, int passed)
{
    if (!st)
        return 0;
    if (passed) {
        st->wait_pass++;
        if (st->wait_pass == 1u)
            st->wait_first = abs_dw;
        st->wait_last = abs_dw;
        return rb_daw_publish_due(st->wait_pass);
    }
    st->wait_skip++;
    return rb_daw_publish_due(st->wait_skip);
}

static inline int rb_daw_note_aux2_read(rb_daw_state_t *st, uint32_t abs_dw,
                                        uint32_t val)
{
    if (!st || !rb_daw_is_aux2(abs_dw))
        return 0;
    st->aux2_r++;
    if (abs_dw == 0x544cu) {
        st->aux2_stat_last = val;
        if (val & 1u)
            return 1;
    }
    return rb_daw_publish_due(st->aux2_r);
}

static inline int rb_daw_note_aux2(rb_daw_state_t *st, uint32_t abs_dw)
{
    if (!st)
        return 0;
    st->aux2_w++;
    if (st->aux2_w == 1u)
        st->aux2_first = abs_dw;
    st->aux2_last = abs_dw;
    return rb_daw_publish_due(st->aux2_w);
}

static inline int rb_daw_note_wall(rb_daw_state_t *st, uint32_t abs_dw,
                                   uint32_t reason)
{
    if (!st)
        return 0;
    st->wall_blk++;
    if (st->wall_blk == 1u)
        st->wall_first = abs_dw;
    if (reason == RB_DAW_WALL_PHY)
        st->wall_phy++;
    else if (reason == RB_DAW_WALL_DMCUB)
        st->wall_dmcub++;
    else if (reason == RB_DAW_WALL_SMU)
        st->wall_smu++;
    else if (reason == RB_DAW_WALL_PANEL)
        st->wall_panel++;
    return rb_daw_publish_due(st->wall_blk);
}

#endif /* RB_DALWRITE_H */
