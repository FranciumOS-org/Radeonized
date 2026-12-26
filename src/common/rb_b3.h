/* SPDX-License-Identifier: MIT */
/* B3: pure decision layer for the scaled HiDPI tier.
 *
 * No IOKit type and no register I/O. The kext's write path uses only these
 * decisions; the hosttest proves them without the chip.
 *
 * The write set is the scaled pixel-data path only: HUBP0 pitch/viewport and
 * DPP0 DSCL. OTG clocks/raster, PHY, DP link, backlight and voltage are
 * never touched. DSCL_UPDATE is never written (Linux v6.6 never touches it;
 * its semantics are unknown).
 */
#ifndef RB_B3_H
#define RB_B3_H

#include <stddef.h>
#include <stdint.h>

#include "rb_dscl.h"
#include "rb_dscl_regs.h"
#include "rb_hubp.h"
#include "rb_timing.h"

#define RB_B3_MAX_MODES       4u
#define RB_B3_MODE_ID_BASE    200u
#define RB_B3_FIRST_SRC_W     2880u
#define RB_B3_FIRST_SRC_H     1800u

enum rb_b3_preinstall_err {
    RB_B3_PREINSTALL_OK             = 0,
    RB_B3_PREINSTALL_E_WRITE        = 1,
    RB_B3_PREINSTALL_E_SCALEDTIMING = 2,
    RB_B3_PREINSTALL_E_TIMING       = 3,
    RB_B3_PREINSTALL_E_SCALER       = 4
};

enum rb_b3_err {
    RB_B3_OK             = 0,
    RB_B3_E_NOT_ARMED    = 1,
    RB_B3_E_NOT_NATIVE   = 2,
    RB_B3_E_NO_TIMING    = 3,
    RB_B3_E_PLAN         = 4,
    RB_B3_E_NO_BAR       = 5,
    RB_B3_E_SNAPSHOT     = 6,
    RB_B3_E_UNSAFE_FLIP  = 7,
    RB_B3_E_READBACK     = 8,
    RB_B3_E_RESTORE      = 9,
    RB_B3_E_SHAPE        = 10,
    RB_B3_E_MODE         = 11,
    RB_B3_E_READ         = 12
};

/* RBFBSetTimingWhy / RBFBValidateWhy values beyond rb_b2_err's space. */
#define RB_B3_SETTIMING_E_WRITE 13u
#define RB_B3_SETTIMING_E_SHAPE 12u
#define RB_B3_VALIDATE_E_PLAN 14u
#define RB_B3_VALIDATE_E_SHAPE 15u

struct rb_b3_slot {
    uint8_t v2[RB_V2_SIZE];
    uint32_t scaled_w;
    uint32_t scaled_h;
    struct rb_dscl_plan plan;
};

struct rb_b3_preflight {
    int write_armed;
    int timing_ready;
    int at_native;
    int slot_valid;
    int plan_ok;
    int bar_ready;
    int snapshot_ok;
    int flip_safe;
};

static inline uint32_t rb_b3_preflight_why(const struct rb_b3_preflight *p)
{
    if (!p) {
        return RB_B3_E_READ;
    }
    if (!p->write_armed) {
        return RB_B3_E_NOT_ARMED;
    }
    if (!p->timing_ready) {
        return RB_B3_E_NO_TIMING;
    }
    if (!p->at_native) {
        return RB_B3_E_NOT_NATIVE;
    }
    if (!p->slot_valid) {
        return RB_B3_E_MODE;
    }
    if (!p->plan_ok) {
        return RB_B3_E_PLAN;
    }
    if (!p->bar_ready) {
        return RB_B3_E_NO_BAR;
    }
    if (!p->snapshot_ok) {
        return RB_B3_E_SNAPSHOT;
    }
    if (!p->flip_safe) {
        return RB_B3_E_UNSAFE_FLIP;
    }
    return RB_B3_OK;
}

/* B3 validate gate: write arm off is B2's dry-run 101 verbatim. The plan
 * must rebuild for success; there is no unconditional success path. */
static inline uint32_t rb_b3_validate_gate(int write_armed, int plan_ok)
{
    if (!write_armed) {
        return RB_B2_DRY_RUN;
    }
    if (!plan_ok) {
        return RB_B3_VALIDATE_E_PLAN;
    }
    return RB_B2_OK;
}

/* Validate one OSData V2 for the scaled tier. On refusal *out is untouched.
 * Requires the write path to be armed (write_armed) and the captured native
 * timing to be the B2 base. The plan itself must build. */
static inline uint32_t rb_b3_slot_validate(const uint8_t *native,
                                           int base_ready, int armed,
                                           const uint8_t *v2,
                                           struct rb_b3_slot *out)
{
    struct rb_b3_slot s;
    uint32_t why;
    uint32_t sw, sh, aw, ah;

    if (!v2 || !out) {
        return RB_B3_E_SHAPE;
    }
    if (!armed) {
        return RB_B3_E_NOT_ARMED;
    }
    why = rb_b2_check_description(1, base_ready ? 1 : 0, native, v2,
                                   RB_V2_SIZE);
    if (why != RB_B2_OK) {
        return RB_B3_E_SHAPE;
    }
    if (!native) {
        return RB_B3_E_NO_TIMING;
    }
    if (rb_timing_get32(v2 + RB_V2_HSCALED_INSET) != 0u ||
        rb_timing_get32(v2 + RB_V2_VSCALED_INSET) != 0u ||
        rb_timing_get32(v2 + RB_V2_SCALER_FLAGS) != 0u) {
        return RB_B3_E_SHAPE;
    }
    sw = rb_timing_get32(v2 + RB_V2_HSCALED);
    sh = rb_timing_get32(v2 + RB_V2_VSCALED);
    aw = rb_timing_get32(native + RB_V2_HACTIVE);
    ah = rb_timing_get32(native + RB_V2_VACTIVE);
    s.scaled_w = sw;
    s.scaled_h = sh;
    for (size_t i = 0; i < RB_V2_SIZE; i++) {
        s.v2[i] = v2[i];
    }
    if (rb_dscl_plan_build(sw, sh, aw, ah, &s.plan) != RB_DSCL_OK) {
        return RB_B3_E_PLAN;
    }
    *out = s;
    return RB_B3_OK;
}

/* Startup preinstall gate. Every token/readiness term is opt-in; a false
 * term publishes its own code and leaves the mode list untouched. The
 * preinstall itself writes no register: it only exposes one candidate id
 * before IOFramebuffer::start() enumerates the mode list. */
static inline uint32_t rb_b3_preinstall_why(int write_armed,
                                            int scaled_timing_armed,
                                            int timing_ready,
                                            int scaler_published)
{
    if (!write_armed) {
        return RB_B3_PREINSTALL_E_WRITE;
    }
    if (!scaled_timing_armed) {
        return RB_B3_PREINSTALL_E_SCALEDTIMING;
    }
    if (!timing_ready) {
        return RB_B3_PREINSTALL_E_TIMING;
    }
    if (!scaler_published) {
        return RB_B3_PREINSTALL_E_SCALER;
    }
    return RB_B3_PREINSTALL_OK;
}

/* Build the first scaled candidate from the captured native V2 and run the
 * exact same slot validation the OS path uses. Returns 1 only when the
 * candidate and plan are valid; *out is written only on success. */
static inline int rb_b3_preinstall_candidate(const uint8_t *native,
                                             uint8_t *cand,
                                             struct rb_b3_slot *out)
{
    struct rb_b3_slot tmp;

    if (!native || !cand || !out) {
        return 0;
    }
    for (size_t i = 0; i < RB_V2_SIZE; i++) {
        cand[i] = native[i];
    }
    rb_timing_put32(cand + RB_V2_HSCALED_INSET, 0u);
    rb_timing_put32(cand + RB_V2_VSCALED_INSET, 0u);
    rb_timing_put32(cand + RB_V2_SCALER_FLAGS, 0u);
    rb_timing_put32(cand + RB_V2_HSCALED, RB_B3_FIRST_SRC_W);
    rb_timing_put32(cand + RB_V2_VSCALED, RB_B3_FIRST_SRC_H);
    if (rb_b3_slot_validate(native, 1, 1, cand, &tmp) != RB_B3_OK) {
        return 0;
    }
    *out = tmp;
    return 1;
}

static inline int rb_b3_slot_plan_ok(const struct rb_b3_slot *s,
                                     uint32_t dst_w, uint32_t dst_h)
{
    struct rb_dscl_plan rebuild;
    struct rb_dscl_words words;

    if (!s) {
        return 0;
    }
    if (s->plan.dst_w != dst_w || s->plan.dst_h != dst_h ||
        s->plan.src_w != s->scaled_w || s->plan.src_h != s->scaled_h) {
        return 0;
    }
    if (rb_dscl_plan_check(&s->plan) != RB_DSCL_OK) {
        return 0;
    }
    if (rb_dscl_plan_build(s->plan.src_w, s->plan.src_h,
                           s->plan.dst_w, s->plan.dst_h,
                           &rebuild) != RB_DSCL_OK) {
        return 0;
    }
    if (rebuild.h_ratio_q19 != s->plan.h_ratio_q19 ||
        rebuild.v_ratio_q19 != s->plan.v_ratio_q19 ||
        rebuild.h_taps != s->plan.h_taps ||
        rebuild.v_taps != s->plan.v_taps ||
        rebuild.lb_config != s->plan.lb_config) {
        return 0;
    }
    return rb_dscl_words_build(&s->plan, &words) == RB_DSCL_OK;
}

/* 16.16 refresh from the timing's own clock and totals. */
static inline uint32_t rb_b3_refresh1616(const uint8_t *v2)
{
    uint32_t ha, hb, va, vb;
    uint64_t htot, vtot, clk;

    if (!v2) {
        return 0;
    }
    ha = rb_timing_get32(v2 + RB_V2_HACTIVE);
    hb = rb_timing_get32(v2 + RB_V2_HBLANKING);
    va = rb_timing_get32(v2 + RB_V2_VACTIVE);
    vb = rb_timing_get32(v2 + RB_V2_VBLANKING);
    clk = rb_timing_get64(v2 + RB_V2_PIXELCLOCK);
    htot = (uint64_t)ha + hb;
    vtot = (uint64_t)va + vb;
    if (!htot || !vtot || !clk) {
        return 0;
    }
    return (uint32_t)((clk << 16) / (htot * vtot));
}

static inline uint32_t rb_b3_mode_flags(int hidpi_armed, uint32_t hires_bit)
{
    uint32_t flags = 0x1u | 0x2u | 0x200u; /* Valid | Safe | NotPreset */
    if (hidpi_armed) {
        flags |= hires_bit;
    }
    return flags;
}

static inline uint32_t rb_b3_mode_id(unsigned index)
{
    return RB_B3_MODE_ID_BASE + index;
}

static inline int rb_b3_flip_safe(uint32_t flip_ctl, uint32_t flip_ctl2)
{
    if ((flip_ctl & RB_HUBP_FLIP_TYPE) != 0u) {
        return 0;
    }
    if ((flip_ctl2 & RB_HUBP_FLIP2_TRIPLE_BUFFER) != 0u) {
        return 0;
    }
    if (rb_hubp_flip_pending(flip_ctl)) {
        return 0;
    }
    return 1;
}

static inline uint32_t rb_b3_current_bank(uint32_t scl_mode)
{
    return (scl_mode & RB_DSCL_SCL_MODE__COEF_CURRENT_MASK) != 0u ? 1u : 0u;
}

static inline uint32_t rb_b3_scl_mode_word(uint32_t snapshot_mode,
                                           uint32_t target_bank)
{
    uint32_t w = snapshot_mode &
                 ~(RB_DSCL_SCL_MODE__DSCL_MODE_MASK |
                   RB_DSCL_SCL_MODE__COEF_SELECT_MASK);

    w |= (RB_DSCL_B3_SCL_MODE_444_RGB << RB_DSCL_SCL_MODE__DSCL_MODE_SHIFT) &
         RB_DSCL_SCL_MODE__DSCL_MODE_MASK;
    w |= ((target_bank & 1u) << RB_DSCL_SCL_MODE__COEF_SELECT_SHIFT) &
         RB_DSCL_SCL_MODE__COEF_SELECT_MASK;
    return w;
}

static inline void rb_b3_scl_mode_words(uint32_t snapshot_mode,
                                        uint32_t current_bank,
                                        uint32_t *word1, uint32_t *word2)
{
    const uint32_t snap_select =
        (snapshot_mode & RB_DSCL_SCL_MODE__COEF_SELECT_MASK) != 0u ? 1u : 0u;

    if (word1) {
        *word1 = rb_b3_scl_mode_word(snapshot_mode, snap_select);
    }
    if (word2) {
        *word2 = rb_b3_scl_mode_word(snapshot_mode, (current_bank & 1u) ^ 1u);
    }
}

#define RB_B3_COEF_WRITES_PER_TYPE (RB_DSCL_LINUX_PHASES * 2u)
#define RB_B3_COEF_WRITES          (4u * RB_B3_COEF_WRITES_PER_TYPE)

struct rb_b3_coef_write {
    uint32_t select;
    uint32_t data;
};

static inline unsigned rb_b3_coef_program(struct rb_b3_coef_write *out,
                                          unsigned cap)
{
    static const uint16_t *const tbl[4] = {
        rb_dscl_coef_3tap_116, rb_dscl_coef_4tap_116,
        rb_dscl_coef_3tap_116, rb_dscl_coef_4tap_116
    };
    static const uint32_t taps[4] = { 3u, 4u, 3u, 4u };
    unsigned n = 0;

    if (!out || cap < RB_B3_COEF_WRITES) {
        return 0;
    }
    for (unsigned t = 0; t < 4u; t++) {
        const uint16_t *c = tbl[t];
        const uint32_t nt = taps[t];

        for (uint32_t ph = 0; ph < RB_DSCL_LINUX_PHASES; ph++) {
            const uint16_t *p = c + ph * nt;

            out[n].select = rb_dscl_coef_select_field(0u, ph, t);
            out[n].data = rb_dscl_coef_data_field(p[0], 1, p[1], 1);
            n++;
            out[n].select = rb_dscl_coef_select_field(1u, ph, t);
            if (nt >= 4u) {
                out[n].data = rb_dscl_coef_data_field(p[2], 1, p[3], 1);
            } else {
                out[n].data = rb_dscl_coef_data_field(p[2], 1, 0, 0);
            }
            n++;
        }
    }
    return n;
}

/* Readback comparison of every B3-written register. SCL_MODE and
 * DSCL_CONTROL compare only the programmed fields; LB_NUM_PARTITIONS bits
 * are hardware-maintained in the live word and masked out. */
static inline int rb_b3_readback_ok(const struct rb_dscl_snapshot *r,
                                    const struct rb_dscl_words *w,
                                    uint32_t expected_mode_word,
                                    uint32_t expected_coef_sel,
                                    uint32_t expected_coef_data)
{
    const uint32_t mode_mask = RB_DSCL_SCL_MODE__DSCL_MODE_MASK |
                               RB_DSCL_SCL_MODE__COEF_SELECT_MASK;
    const uint32_t lb_keep = ~(RB_DSCL_LB__NUM_PARTITIONS_MASK |
                               RB_DSCL_LB__NUM_PARTITIONS_C_MASK);

    if (!r || !w) {
        return 0;
    }
    if (r->hubp_pitch != w->hubp_pitch ||
        r->hubp_vp_start != w->hubp_vp_start ||
        r->hubp_vp_dim != w->hubp_vp_dim ||
        r->hubp_vp_start_c != w->hubp_vp_start_c ||
        r->hubp_vp_dim_c != w->hubp_vp_dim_c ||
        r->dpp_mpc_size != w->dpp_mpc_size ||
        r->dscl_tap_control != w->dscl_tap_control ||
        r->dscl_h_ratio != w->dscl_h_ratio ||
        r->dscl_h_init != w->dscl_h_init ||
        r->dscl_v_ratio != w->dscl_v_ratio ||
        r->dscl_v_init != w->dscl_v_init ||
        r->dscl_v_init_bot != w->dscl_v_init_bot ||
        r->dscl_h_ratio_c != w->dscl_h_ratio_c ||
        r->dscl_h_init_c != w->dscl_h_init_c ||
        r->dscl_v_ratio_c != w->dscl_v_ratio_c ||
        r->dscl_v_init_c != w->dscl_v_init_c ||
        r->dscl_v_init_bot_c != w->dscl_v_init_bot_c ||
        r->dscl_recout_start != w->dscl_recout_start ||
        r->dscl_recout_size != w->dscl_recout_size ||
        r->dscl_coef_select != expected_coef_sel ||
        r->dscl_coef_data != expected_coef_data) {
        return 0;
    }
    if ((r->dscl_lb_memory_ctrl & lb_keep) !=
        (w->dscl_lb_memory_ctrl & lb_keep)) {
        return 0;
    }
    if ((r->dscl_scl_mode & mode_mask) !=
        (expected_mode_word & mode_mask)) {
        return 0;
    }
    if ((r->dscl_control & RB_DSCL_CONTROL__BOUNDARY_MASK) !=
        (w->dscl_control & RB_DSCL_CONTROL__BOUNDARY_MASK)) {
        return 0;
    }
    return 1;
}

/* Rollback verification: every written register matches the snapshot. */
static inline int rb_b3_snapshot_restored(const struct rb_dscl_snapshot *r,
                                          const struct rb_dscl_snapshot *s)
{
    const uint32_t mode_mask = RB_DSCL_SCL_MODE__DSCL_MODE_MASK |
                               RB_DSCL_SCL_MODE__COEF_SELECT_MASK;
    const uint32_t lb_keep = ~(RB_DSCL_LB__NUM_PARTITIONS_MASK |
                               RB_DSCL_LB__NUM_PARTITIONS_C_MASK);

    if (!r || !s) {
        return 0;
    }
    if (r->hubp_pitch != s->hubp_pitch ||
        r->hubp_vp_start != s->hubp_vp_start ||
        r->hubp_vp_dim != s->hubp_vp_dim ||
        r->hubp_vp_start_c != s->hubp_vp_start_c ||
        r->hubp_vp_dim_c != s->hubp_vp_dim_c ||
        r->dpp_mpc_size != s->dpp_mpc_size ||
        r->dscl_tap_control != s->dscl_tap_control ||
        r->dscl_h_ratio != s->dscl_h_ratio ||
        r->dscl_h_init != s->dscl_h_init ||
        r->dscl_v_ratio != s->dscl_v_ratio ||
        r->dscl_v_init != s->dscl_v_init ||
        r->dscl_v_init_bot != s->dscl_v_init_bot ||
        r->dscl_h_ratio_c != s->dscl_h_ratio_c ||
        r->dscl_h_init_c != s->dscl_h_init_c ||
        r->dscl_v_ratio_c != s->dscl_v_ratio_c ||
        r->dscl_v_init_c != s->dscl_v_init_c ||
        r->dscl_v_init_bot_c != s->dscl_v_init_bot_c ||
        r->dscl_recout_start != s->dscl_recout_start ||
        r->dscl_recout_size != s->dscl_recout_size ||
        r->dscl_coef_select != s->dscl_coef_select ||
        r->dscl_coef_data != s->dscl_coef_data) {
        return 0;
    }
    if ((r->dscl_lb_memory_ctrl & lb_keep) !=
        (s->dscl_lb_memory_ctrl & lb_keep)) {
        return 0;
    }
    if ((r->dscl_scl_mode & mode_mask) !=
        (s->dscl_scl_mode & mode_mask)) {
        return 0;
    }
    if ((r->dscl_control & RB_DSCL_CONTROL__BOUNDARY_MASK) !=
        (s->dscl_control & RB_DSCL_CONTROL__BOUNDARY_MASK)) {
        return 0;
    }
    return 1;
}

#endif /* RB_B3_H */
