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
#include <string.h>

#include "rb_dscl.h"
#include "rb_dscl_regs.h"
#include "rb_hubp.h"
#include "rb_otg_lock.h"
#include "rb_timing.h"

#define RB_B3_MAX_MODES       4u
#define RB_B3_MODE_ID_BASE    200u
#define RB_B3_FIRST_SRC_W     3200u
#define RB_B3_FIRST_SRC_H     2000u
#define RB_B3_TIER_COUNT      3u
#define RB_B3_MAX_TIERS       4u
#define RB_B3_DIAG1440_SRC_W  2880u
#define RB_B3_DIAG1440_SRC_H  1800u

struct rb_b3_tier {
    uint32_t w;
    uint32_t h;
};

/* Requested 16:10 HiDPI backing-store candidates for the 2560x1600 panel.
 * Every entry is <= the 5120x3200 scaler declaration; each is validated by
 * the same slot/plan path before it is exposed. */
static const struct rb_b3_tier rb_b3_tiers[RB_B3_TIER_COUNT] = {
    { 3200u, 2000u }, /* 1600x1000 logical */
    { 3840u, 2400u }, /* 1920x1200 logical */
    { 4096u, 2560u }  /* 2048x1280 logical */
};

/* 3bnd-ig: 1440x900 (2880x1800) remains disabled by default. It is exposed
 * only for a single diagnostic capture when -rbgpufb1440diag is set (and the
 * scaled write arm is on), because its 9:8 ratio is still unverified. */
static const struct rb_b3_tier rb_b3_diag1440_tier = {
    RB_B3_DIAG1440_SRC_W, RB_B3_DIAG1440_SRC_H
};

static inline unsigned rb_b3_tier_count(int diag1440)
{
    return diag1440 ? (RB_B3_TIER_COUNT + 1u) : RB_B3_TIER_COUNT;
}

static inline int rb_b3_tier_at(int diag1440, unsigned i,
                                struct rb_b3_tier *out)
{
    if (!out) {
        return 0;
    }
    if (diag1440) {
        if (i == 0u) {
            *out = rb_b3_diag1440_tier;
            return 1;
        }
        if (i > RB_B3_TIER_COUNT) {
            return 0;
        }
        *out = rb_b3_tiers[i - 1u];
        return 1;
    }
    if (i >= RB_B3_TIER_COUNT) {
        return 0;
    }
    *out = rb_b3_tiers[i];
    return 1;
}

#if RB_B3_MAX_TIERS > RB_B3_MAX_MODES
#error "preinstall tier table exceeds the mode slot table"
#endif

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
    RB_B3_E_READ         = 12,
    RB_B3_E_LOCK_TIMEOUT = 16,
    RB_B3_E_LOCK_STATE   = 17,
    RB_B3_E_WRITE        = 18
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

/* 3bnd-ig: read-only capture of the most recent scaled apply attempt. It is
 * filled only by the apply path, never by a native switch, so a failed
 * 1440 attempt remains legible after returning to 1600/native. */
struct rb_b3_capture {
    int valid;
    uint32_t idx;
    uint32_t why;
    uint32_t write_ok;
    uint32_t readback_ok;
    uint32_t hubp_surf_cfg;
    uint32_t hubp_addr_cfg;
    uint32_t hubp_tiling;
    uint32_t pitch;
    uint32_t vp_start;
    uint32_t vp_dim;
    struct rb_dscl_words plan;
    struct rb_dscl_snapshot act;
};

static inline void rb_b3_capture_fill(struct rb_b3_capture *c, unsigned idx,
                                      uint32_t why, int write_ok,
                                      int readback_ok,
                                      const struct rb_dscl_words *plan,
                                      const struct rb_dscl_snapshot *act)
{
    if (!c) {
        return;
    }
    memset(c, 0, sizeof(*c));
    c->valid = 1;
    c->idx = idx;
    c->why = why;
    c->write_ok = write_ok ? 1u : 0u;
    c->readback_ok = readback_ok ? 1u : 0u;
    if (plan) {
        c->plan = *plan;
    }
    if (act) {
        c->act = *act;
        c->hubp_surf_cfg = act->hubp_surface_config;
        c->hubp_addr_cfg = act->hubp_addr_config;
        c->hubp_tiling = act->hubp_tiling_config;
        c->pitch = act->hubp_pitch;
        c->vp_start = act->hubp_vp_start;
        c->vp_dim = act->hubp_vp_dim;
    }
}

/* 3bnd-ip: read-only snapshot of the most recent setDisplayMode() request.
 * A switch is transient: the steady-state ioreg keys can all be correct while
 * the transition itself scanned a mismatched pitch. The before/after counters
 * let one published record answer whether flips, scaled applies, restores or
 * frames happened while WindowServer was inside the mode request. */
#define RB_B3_SWITCH_NO_ACTIVE    0xffffffffu
#define RB_B3_SWITCH_RET_PENDING  0xffffffffu

struct rb_b3_switch_record {
    uint32_t seq;
    uint32_t asked;
    uint32_t ret;
    uint32_t active_before;
    uint32_t active_after;
    uint64_t flips_before;
    uint64_t flips_after;
    uint64_t writes_before;
    uint64_t writes_after;
    uint64_t restores_before;
    uint64_t restores_after;
    uint64_t frames_before;
    uint64_t frames_after;
};

static inline void rb_b3_switch_record_begin(struct rb_b3_switch_record *r,
                                             uint32_t seq, uint32_t asked,
                                             uint32_t active_before,
                                             uint64_t flips_before,
                                             uint64_t writes_before,
                                             uint64_t restores_before,
                                             uint64_t frames_before)
{
    if (!r) {
        return;
    }
    memset(r, 0, sizeof(*r));
    r->seq = seq;
    r->asked = asked;
    r->ret = RB_B3_SWITCH_RET_PENDING;
    r->active_before = active_before;
    r->active_after = active_before;
    r->flips_before = flips_before;
    r->flips_after = flips_before;
    r->writes_before = writes_before;
    r->writes_after = writes_before;
    r->restores_before = restores_before;
    r->restores_after = restores_before;
    r->frames_before = frames_before;
    r->frames_after = frames_before;
}

static inline void rb_b3_switch_record_end(struct rb_b3_switch_record *r,
                                           uint32_t ret, uint32_t active_after,
                                           uint64_t flips_after,
                                           uint64_t writes_after,
                                           uint64_t restores_after,
                                           uint64_t frames_after)
{
    if (!r) {
        return;
    }
    r->ret = ret;
    r->active_after = active_after;
    r->flips_after = flips_after;
    r->writes_after = writes_after;
    r->restores_after = restores_after;
    r->frames_after = frames_after;
}

static inline uint64_t rb_b3_switch_flip_delta(
    const struct rb_b3_switch_record *r)
{
    if (!r || r->flips_after < r->flips_before) {
        return 0;
    }
    return r->flips_after - r->flips_before;
}

static inline uint64_t rb_b3_switch_frame_delta(
    const struct rb_b3_switch_record *r)
{
    if (!r) {
        return 0;
    }
    return (r->frames_after - r->frames_before) & RB_OTG_LOCK__FRAME_MASK;
}

/* 3bnd-iv: defer the HUBP0/DPP0 write until the next 'amtr' flip.
 *
 * The current setDisplayMode path programs the new pitch/viewport and DSCL
 * before WindowServer has submitted a single frame in the new mode. The
 * scanout therefore keeps reading the old surface with the new geometry for
 * 2-4 frames (3bnd-is). Deferring the write to the first new-mode flip lets
 * the existing OTG master update lock hold the new pitch/viewport/scaler
 * until the new primary surface address is written, so both latch at the
 * same vupdate. This is pure accounting: the caller still owns every store. */
enum rb_b3_defer_kind {
    RB_B3_DEFER_NONE    = 0,
    RB_B3_DEFER_APPLY   = 1,
    RB_B3_DEFER_RESTORE = 2
};

struct rb_b3_defer_state {
    uint32_t pending;
    uint32_t last;
    uint32_t slot;
    uint32_t last_why;
    uint64_t prepares;
    uint64_t commits;
    uint64_t restores;
    uint64_t aborts;
};

static inline void rb_b3_defer_reset(struct rb_b3_defer_state *d)
{
    if (d) {
        memset(d, 0, sizeof(*d));
    }
}

static inline int rb_b3_defer_begin_apply(struct rb_b3_defer_state *d,
                                           unsigned slot,
                                           unsigned count)
{
    if (!d || slot >= count || slot >= RB_B3_MAX_MODES) {
        return 0;
    }
    d->pending = RB_B3_DEFER_APPLY;
    d->slot = slot;
    d->prepares++;
    return 1;
}

static inline int rb_b3_defer_begin_restore(struct rb_b3_defer_state *d)
{
    if (!d) {
        return 0;
    }
    d->pending = RB_B3_DEFER_RESTORE;
    d->slot = 0;
    d->prepares++;
    return 1;
}

static inline void rb_b3_defer_cancel(struct rb_b3_defer_state *d)
{
    if (!d || d->pending == RB_B3_DEFER_NONE) {
        return;
    }
    d->pending = RB_B3_DEFER_NONE;
    d->slot = 0;
    d->last = RB_B3_DEFER_NONE;
    d->aborts++;
}

static inline uint32_t rb_b3_defer_take(struct rb_b3_defer_state *d,
                                        uint32_t *slot)
{
    uint32_t kind;

    if (!d) {
        if (slot) {
            *slot = 0;
        }
        return RB_B3_DEFER_NONE;
    }
    kind = d->pending;
    d->last = kind;
    if (slot) {
        *slot = d->slot;
    }
    d->pending = RB_B3_DEFER_NONE;
    d->slot = 0;
    return kind;
}

static inline void rb_b3_defer_done(struct rb_b3_defer_state *d,
                                    int ok, uint32_t why)
{
    if (!d) {
        return;
    }
    if (ok) {
        if (d->last == RB_B3_DEFER_APPLY) {
            d->commits++;
        } else if (d->last == RB_B3_DEFER_RESTORE) {
            d->restores++;
        }
        d->last_why = 0;
    } else {
        d->aborts++;
        d->last_why = why;
    }
    d->last = RB_B3_DEFER_NONE;
}

/* 3bnd-ir: boot keeps only the most recent switch record, and every later
 * setDisplayMode() overwrites it. Preserve the first request that asked for a
 * B3 scaled mode id so the boot-time native->scaled transition stays readable
 * after login; later scaled requests never replace it. */
struct rb_b3_first_switch {
    uint32_t valid;
    struct rb_b3_switch_record rec;
};

static inline void rb_b3_switch_keep_first_scaled(
    struct rb_b3_first_switch *f, const struct rb_b3_switch_record *r)
{
    if (!f || !r || f->valid) {
        return;
    }
    if (r->asked < RB_B3_MODE_ID_BASE ||
        r->asked >= RB_B3_MODE_ID_BASE + RB_B3_MAX_MODES) {
        return;
    }
    f->rec = *r;
    f->valid = 1u;
}

enum rb_b3_restore_step {
    RB_B3_RESTORE_DONE = 0,
    RB_B3_RESTORE_RETRY = 1,
    RB_B3_RESTORE_CLEAR = 2
};

#define RB_B3_RESTORE_ATTEMPTS 2u

static inline unsigned rb_b3_restore_max_attempts(void)
{
    return RB_B3_RESTORE_ATTEMPTS;
}

static inline unsigned rb_b3_restore_next(unsigned attempt, int ok)
{
    if (ok) {
        return RB_B3_RESTORE_DONE;
    }
    if (attempt + 1u < RB_B3_RESTORE_ATTEMPTS) {
        return RB_B3_RESTORE_RETRY;
    }
    return RB_B3_RESTORE_CLEAR;
}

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
static inline uint32_t rb_b3_slot_validate_opt(const uint8_t *native,
                                               int base_ready, int armed,
                                               const uint8_t *v2,
                                               int allow_unverified,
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
    if (rb_dscl_plan_build_opt(sw, sh, aw, ah, allow_unverified,
                               &s.plan) != RB_DSCL_OK) {
        return RB_B3_E_PLAN;
    }
    *out = s;
    return RB_B3_OK;
}

static inline uint32_t rb_b3_slot_validate(const uint8_t *native,
                                           int base_ready, int armed,
                                           const uint8_t *v2,
                                           struct rb_b3_slot *out)
{
    return rb_b3_slot_validate_opt(native, base_ready, armed, v2, 0, out);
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

/* Build one scaled candidate with the requested backing size from the
 * captured native V2 and run the exact same slot validation the OS path
 * uses. Returns RB_B3_OK only when the candidate and plan are valid; *out is
 * written only on success. */
static inline uint32_t rb_b3_preinstall_candidate_wh_opt(
    const uint8_t *native, uint8_t *cand, uint32_t src_w, uint32_t src_h,
    int allow_unverified, struct rb_b3_slot *out)
{
    struct rb_b3_slot tmp;

    if (!native || !cand || !out || src_w == 0u || src_h == 0u) {
        return RB_B3_E_SHAPE;
    }
    for (size_t i = 0; i < RB_V2_SIZE; i++) {
        cand[i] = native[i];
    }
    rb_timing_put32(cand + RB_V2_HSCALED_INSET, 0u);
    rb_timing_put32(cand + RB_V2_VSCALED_INSET, 0u);
    rb_timing_put32(cand + RB_V2_SCALER_FLAGS, 0u);
    rb_timing_put32(cand + RB_V2_HSCALED, src_w);
    rb_timing_put32(cand + RB_V2_VSCALED, src_h);
    const uint32_t why = rb_b3_slot_validate_opt(native, 1, 1, cand,
                                                 allow_unverified, &tmp);
    if (why != RB_B3_OK) {
        return why;
    }
    *out = tmp;
    return RB_B3_OK;
}

static inline uint32_t rb_b3_preinstall_candidate_wh(const uint8_t *native,
                                                     uint8_t *cand,
                                                     uint32_t src_w,
                                                     uint32_t src_h,
                                                     struct rb_b3_slot *out)
{
    return rb_b3_preinstall_candidate_wh_opt(native, cand, src_w, src_h, 0,
                                             out);
}

/* Boolean wrapper for the first default tier (3200x2000). Kept for callers
 * that only need the first candidate; *out is written only on success. */
static inline int rb_b3_preinstall_candidate(const uint8_t *native,
                                             uint8_t *cand,
                                             struct rb_b3_slot *out)
{
    return rb_b3_preinstall_candidate_wh(native, cand, RB_B3_FIRST_SRC_W,
                                         RB_B3_FIRST_SRC_H, out) == RB_B3_OK;
}

/* Validate every table entry in ascending order and pack the accepted slots
 * contiguously. why[0..RB_B3_TIER_COUNT-1] receives each entry's refusal
 * code (RB_B3_OK for an accepted slot). A refusal never stops later entries.
 * Entries past max_slots are refused with RB_B3_E_MODE. Returns the number
 * accepted. */
static inline unsigned rb_b3_preinstall_all_opt(const uint8_t *native,
                                                int diag1440,
                                                struct rb_b3_slot *slots,
                                                unsigned max_slots,
                                                uint32_t *why)
{
    uint8_t cand[RB_V2_SIZE];
    unsigned accepted = 0u;
    const unsigned tiers = rb_b3_tier_count(diag1440);

    if (!why) {
        return 0u;
    }
    for (unsigned i = 0; i < tiers; i++) {
        why[i] = RB_B3_E_SHAPE;
    }
    if (!native || !slots) {
        return 0u;
    }
    for (unsigned i = 0; i < tiers; i++) {
        struct rb_b3_tier t;
        struct rb_b3_slot tmp;

        if (!rb_b3_tier_at(diag1440, i, &t)) {
            why[i] = RB_B3_E_MODE;
            continue;
        }
        if (accepted >= max_slots) {
            why[i] = RB_B3_E_MODE;
            continue;
        }
        memset(&tmp, 0, sizeof(tmp));
        why[i] = rb_b3_preinstall_candidate_wh_opt(
            native, cand, t.w, t.h, diag1440 ? 1 : 0, &tmp);
        if (why[i] == RB_B3_OK) {
            slots[accepted] = tmp;
            accepted++;
        }
    }
    return accepted;
}

static inline unsigned rb_b3_preinstall_all(const uint8_t *native,
                                            struct rb_b3_slot *slots,
                                            unsigned max_slots,
                                            uint32_t *why)
{
    return rb_b3_preinstall_all_opt(native, 0, slots, max_slots, why);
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
    if (rb_dscl_plan_build_opt(s->plan.src_w, s->plan.src_h,
                               s->plan.dst_w, s->plan.dst_h,
                               s->plan.allow_unverified ? 1 : 0,
                               &rebuild) != RB_DSCL_OK) {
        return 0;
    }
    if (rebuild.allow_unverified != s->plan.allow_unverified ||
        rebuild.h_ratio_q19 != s->plan.h_ratio_q19 ||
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
    uint32_t flags = 0x1u | 0x2u; /* Valid | Safe */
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
 * are hardware-maintained in the live word and masked out. COEF_SELECT/DATA
 * are transient coefficient-port registers, excluded from the comparison
 * exactly as in the proven branch. */
static inline int rb_b3_readback_ok(const struct rb_dscl_snapshot *r,
                                    const struct rb_dscl_words *w,
                                    uint32_t expected_mode_word)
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
        r->dscl_recout_size != w->dscl_recout_size) {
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

/* Rollback verification: every written register matches the snapshot
 * exactly. COEF_SELECT/DATA are transient ports and not part of the
 * write/restore set, so they stay outside the comparison. */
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
        (r->dscl_lb_memory_ctrl & lb_keep) !=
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
