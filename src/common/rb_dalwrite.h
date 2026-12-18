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

/* 3bnd-d: -rbgpudaldmub. The DMCUB block is the wall range
 * [0x3638..0x36ff] = DMU segment 2 base 0x34c0 + BASE_IDX 2 offsets
 * 0x178..0x23f. Offsets below are third_party/linux-ref/dcn_3_1_2_offset.h
 * regDMCUB_* at BASE_IDX 2, verified by tools/hosttest (dalwrite_test.c). The
 * window also holds DP_DPHY registers (0x36d4 = regDP_DPHY_SYM320_..._STATUS3),
 * RBBMIF_* and the holes 0x186..0x18d, 0x194..0x195, 0x1f3..0x1f5, 0x1fe, and
 * the MPCC block's offsets 0x201..0x23f: none of those is allowed. */
#define RB_DMUB_SEG2_BASE        0x34c0u
#define RB_DMUB_CNTL_ABS         0x36b6u  /* DMCUB_CNTL    0x1f6 */
#define RB_DMUB_CNTL2_ABS        0x36c0u  /* DMCUB_CNTL2   0x200 */
#define RB_DMUB_SCRATCH0_ABS     0x36a3u  /* DMCUB_SCRATCH0 0x1e3 */
#define RB_DMUB_INBOX1_WPTR_ABS  0x3696u  /* DMCUB_INBOX1_WPTR 0x1d6 */
#define RB_DMUB_INBOX1_RPTR_ABS  0x3697u  /* DMCUB_INBOX1_RPTR 0x1d7 */
#define RB_DMUB_CNTL_ENABLE      0x00010000u /* DMCUB_CNTL bit 16 DMCUB_ENABLE */
#define RB_DMUB_CNTL2_SOFT_RESET 0x00000001u /* DMCUB_CNTL2 bit 0 */

/* Release statuses published as dmub_rel_status. 0 = never reached. */
#define RB_DMUB_REL_NONE     0u  /* no DMCUB_CNTL enable write seen yet   */
#define RB_DMUB_REL_CLEARED  1u  /* bit 0 was set and was cleared          */
#define RB_DMUB_REL_ALREADY  2u  /* bit 0 already clear; nothing written  */
#define RB_DMUB_REL_NOSELF   3u  /* no register-access object to read with */
#define RB_DMUB_REL_NOROUTE  4u  /* enable came through a non-writeReg32 route */
#define RB_DMUB_REL_STILLSET 5u  /* cleared write read back with bit 0 set */

/* True when a DMCUB_CNTL write value carries DMCUB_ENABLE (bit 16). */
static inline int rb_dmub_enable_set(uint32_t cntl_val)
{
    return (cntl_val & RB_DMUB_CNTL_ENABLE) != 0u;
}

/* Inside the DMCUB wall window [0x3638..0x36ff]. */
static inline int rb_daw_is_dmub_window(uint32_t abs_dw)
{
    return (abs_dw >= 0x3638u && abs_dw <= 0x36ffu) ? 1 : 0;
}

/* Allowlist: every regDMCUB_* at BASE_IDX 2, as contiguous offset ranges:
 *   0x17a            DMCUB_RBBMIF_SEC_CNTL
 *   0x18e..0x193     REGION0..2 OFFSET (+HIGH)
 *   0x196..0x1f2     REGION4..7, TOP_ADDRESS, REGION3 CW*, INTERRUPT, INBOX/
 *                    OUTBOX, TIMER, SCRATCH0..15
 *   0x1f6..0x1fd     DMCUB_CNTL, GPINT_DATAIN0/1, DATAOUT, faults, LS_WAKE,
 *                    MEM_PWR, TIMER_CURRENT
 *   0x1ff            DMCUB_PROC_ID
 *   0x200            DMCUB_CNTL2
 * Not allowed: 0x17f..0x185 (RBBMIF_*), every hole, 0x201..0x23f. */
static inline int rb_daw_dmub_allowed(uint32_t abs_dw)
{
    uint32_t off;
    if (!rb_daw_is_dmub_window(abs_dw))
        return 0;
    off = abs_dw - RB_DMUB_SEG2_BASE;
    if (off == 0x17au)
        return 1;
    if (off >= 0x18eu && off <= 0x193u)
        return 1;
    if (off >= 0x196u && off <= 0x1f2u)
        return 1;
    if (off >= 0x1f6u && off <= 0x1fdu)
        return 1;
    if (off == 0x1ffu || off == 0x200u)
        return 1;
    return 0;
}

/* DMCUB_CNTL2 decision. Returns RB_DMUB_REL_CLEARED with *out = the value to
 * write (bit 0 cleared, every other bit kept), or RB_DMUB_REL_ALREADY with
 * *out = the input and no write. */
static inline uint32_t rb_dmub_release_decide(uint32_t cntl2, uint32_t *out)
{
    if (out) { *out = cntl2; }
    if ((cntl2 & RB_DMUB_CNTL2_SOFT_RESET) == 0u)
        return RB_DMUB_REL_ALREADY;
    if (out) { *out = cntl2 & ~RB_DMUB_CNTL2_SOFT_RESET; }
    return RB_DMUB_REL_CLEARED;
}

/* A readback after the clearing write. 1 when bit 0 is now clear. */
static inline int rb_dmub_readback_ok(uint32_t cntl2_after)
{
    return (cntl2_after & RB_DMUB_CNTL2_SOFT_RESET) == 0u ? 1 : 0;
}

/* Decide what to do with one DAL write (`arg`, encoded per `enc`).
 * `*out` is always written (re-encoded destination on REDIRECT, unchanged input
 * on all other outcomes). `*wall_reason` is always initialized to NONE or the
 * non-zero RB_DAW_WALL_* code when returning RB_DAW_DEC_WALL. */
static inline uint32_t rb_daw_decide_dmub(uint32_t arg, uint32_t enc,
                                          uint32_t pass_all, uint32_t pass_aux2,
                                          uint32_t pass_dmub, uint32_t remap,
                                          uint32_t *out, uint32_t *wall_reason)
{
    uint32_t dw, wr, act;

    if (out) { *out = arg; }
    if (wall_reason) { *wall_reason = RB_DAW_WALL_NONE; }

    if (pass_all == 0u && pass_aux2 == 0u && pass_dmub == 0u)
        return RB_DAW_DEC_DROP;

    /* 3bnd-d: the DMCUB arm ALONE. Only a named DMCUB_* register passes; every
     * other write is DROPPED, walled or not, exactly as with no arm at all, so
     * the PHY and panel walls cannot change the label of a dropped write here. */
    if (pass_all == 0u && pass_aux2 == 0u) {
        uint32_t dmw;
        if (enc == RB_DCN_ENC_DWORD) {
            dmw = arg;
        } else if (enc == RB_DCN_ENC_BYTE && (arg & 3u) == 0u) {
            dmw = arg >> 2;
        } else {
            return RB_DAW_DEC_DROP;
        }
        return rb_daw_dmub_allowed(dmw) ? RB_DAW_DEC_PASS : RB_DAW_DEC_DROP;
    }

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

    /* 3bnd-d: the DMCUB window opens for named DMCUB_ registers only. With
     * the DMCUB arm alone, anything else in the window is dropped exactly as
     * it is today; with another arm also on, it stays a WALL as today. */
    if (wr == RB_DAW_WALL_DMCUB && pass_dmub != 0u && rb_daw_dmub_allowed(dw))
        return RB_DAW_DEC_PASS;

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

/* The DMCUB-free decision, unchanged for every existing caller. */
static inline uint32_t rb_daw_decide(uint32_t arg, uint32_t enc,
                                     uint32_t pass_all, uint32_t pass_aux2,
                                     uint32_t remap, uint32_t *out,
                                     uint32_t *wall_reason)
{
    return rb_daw_decide_dmub(arg, enc, pass_all, pass_aux2, 0u, remap,
                              out, wall_reason);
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
    uint64_t dmub_pass;       /* DMCUB_* writes passed (3bnd-d)             */
    uint64_t dmub_deny;       /* in-window writes that were not DMCUB_*     */
    uint64_t dmub_rel;        /* DMCUB_CNTL2 bit-0 clears performed         */
    uint32_t dmub_cntl_last;  /* last DMCUB_CNTL value that passed          */
    uint32_t dmub_c2_before;  /* DMCUB_CNTL2 read before the release        */
    uint32_t dmub_c2_after;   /* DMCUB_CNTL2 read after the release         */
    uint32_t dmub_rel_status; /* RB_DMUB_REL_*                              */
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

/* 3bnd-d: the wait route is also wanted by the DMCUB arm ALONE, because an
 * allowed DMCUB_* wait must run for real (DAL restarts the DMCUB right after
 * its stop poll, so a short-circuited wait lets it restart before stopping).
 * With the DMCUB arm and no nowait arm the route passes every other wait
 * straight through to the original, which is stock behaviour. */
static inline int rb_daw_need_wait_route_dmub(uint32_t nowait_armed,
                                              uint32_t pass_all,
                                              uint32_t pass_aux2,
                                              uint32_t pass_dmub,
                                              uint32_t enc)
{
    if (enc == RB_DCN_ENC_NONE)
        return 0;
    if (pass_dmub != 0u)
        return 1;
    return rb_daw_need_wait_route(nowait_armed, pass_all, pass_aux2, enc);
}

/* Decide whether generic_reg_wait(arg) should run for real instead of
 * returning early under -rbgpudalnowait. Returns 1 ONLY when a write to `arg`
 * is allowed to reach hardware under the current policy (PASS or REDIRECT);
 * walled, dropped, blocked and untranslatable registers stay short-circuited. */
static inline int rb_daw_should_wait_dmub(uint32_t arg, uint32_t enc,
                                          uint32_t pass_all, uint32_t pass_aux2,
                                          uint32_t pass_dmub, uint32_t remap,
                                          uint32_t *dw_out)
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
    dec = rb_daw_decide_dmub(arg, enc, pass_all, pass_aux2, pass_dmub, remap,
                             &out, &wr);
    return (dec == RB_DAW_DEC_PASS || dec == RB_DAW_DEC_REDIRECT) ? 1 : 0;
}

/* Unchanged for every existing caller: the DMCUB arm is off. */
static inline int rb_daw_should_wait(uint32_t arg, uint32_t enc,
                                     uint32_t pass_all, uint32_t pass_aux2,
                                     uint32_t remap, uint32_t *dw_out)
{
    return rb_daw_should_wait_dmub(arg, enc, pass_all, pass_aux2, 0u, remap,
                                   dw_out);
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

static inline int rb_daw_note_dmub_pass(rb_daw_state_t *st)
{
    if (!st)
        return 0;
    st->dmub_pass++;
    return rb_daw_publish_due(st->dmub_pass);
}

static inline int rb_daw_note_dmub_deny(rb_daw_state_t *st)
{
    if (!st)
        return 0;
    st->dmub_deny++;
    return rb_daw_publish_due(st->dmub_deny);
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
