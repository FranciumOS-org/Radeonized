/* SPDX-License-Identifier: MIT */
/* B3: opt-in scaled HiDPI tier.
 *
 * The write path is reachable only from setDisplayMode() (apply) and its
 * restore path. The write set is HUBP0 pitch/viewport and DPP0 DSCL only;
 * OTG clocks/raster, PHY, DP link, backlight and voltage are never touched.
 * Every write is followed by a readback; any mismatch writes the saved
 * snapshot back. DSCL_UPDATE is never written (v6.6 leaves it unused and
 * its semantics are unknown).
 */
#include "RBAMDFramebuffer.hpp"

#include <IOKit/IOLib.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSData.h>

#define B3LOG(fmt, ...) IOLog("RBAMDFramebuffer: " fmt "\n", ##__VA_ARGS__)

/* BAR5 dword index of DCN DMU segment 2 (same base blSetup() uses as
 * kRbDmuSeg2Bl). RB_DSCL_REG_SEG in the pure table is BASE_IDX 2, not a
 * dword index: passing it directly would write unrelated BAR5 registers. */
static const uint32_t kB3Seg2 = 0x34c0u;

static struct rb_b3_coef_write b3CoefBuf[RB_B3_COEF_WRITES];

/* OTG0 master update lock, ported from the proven branch (b3Acquire /
 * b3Release / b3WaitFrames). Only the select/request/unlock words and the
 * frame counter are touched; no clock, raster, PHY, link or backlight. */
static bool b3LockWords(volatile uint32_t *regs, struct rb_otg_lock_words *lw)
{
    if (!regs || !lw) {
        return false;
    }
    const uint32_t gc2 = regs[kB3Seg2 + RB_OTG_LOCK_REG_GLOBAL_CONTROL2(0)];
    return rb_otg_lock_words_build(0u, gc2, lw) == RB_OTG_LOCK_OK;
}

static uint32_t b3Acquire(volatile uint32_t *regs,
                          const struct rb_otg_lock_words *lw,
                          struct rb_otg_lock_sm *sm)
{
    if (rb_otg_lock_begin(sm) != RB_OTG_LOCK_OK) {
        return RB_B3_E_LOCK_STATE;
    }
    regs[kB3Seg2 + RB_OTG_LOCK_REG_GLOBAL_CONTROL2(0)] = lw->global_control2;
    regs[kB3Seg2 + RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(0)] = lw->lock;
    if (rb_otg_lock_request_written(sm) != RB_OTG_LOCK_OK) {
        regs[kB3Seg2 + RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(0)] = lw->unlock;
        return RB_B3_E_LOCK_STATE;
    }
    for (unsigned i = 0; i < RB_OTG_LOCK_POLL_LIMIT; i++) {
        const uint32_t s = regs[kB3Seg2 + RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(0)];
        const int rc = rb_otg_lock_poll(sm, rb_otg_lock_word_locked(s) ? 1 : 0);

        if (rc == RB_OTG_LOCK_E_TIMEOUT) {
            break;
        }
        if (sm->state == RB_OTG_LOCK_PROGRAM) {
            return RB_B3_OK;
        }
        IODelay(RB_OTG_LOCK_POLL_INTERVAL_US);
    }
    regs[kB3Seg2 + RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(0)] = lw->unlock;
    (void)rb_otg_lock_cleared(sm, 1);
    return RB_B3_E_LOCK_TIMEOUT;
}

static bool b3Release(volatile uint32_t *regs, const struct rb_otg_lock_words *lw,
                      struct rb_otg_lock_sm *sm)
{
    regs[kB3Seg2 + RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(0)] = lw->unlock;
    const uint32_t fc = regs[kB3Seg2 + RB_OTG_LOCK_REG_STATUS_FRAME_COUNT(0)];

    return rb_otg_lock_unlock_done(sm, 1, fc) == RB_OTG_LOCK_OK;
}

static bool b3WaitFrames(volatile uint32_t *regs,
                         const struct rb_otg_lock_sm *sm)
{
    if (!regs || !sm) {
        return false;
    }
    for (unsigned i = 0; i < 2500u; i++) {
        const uint32_t fc = regs[kB3Seg2 + RB_OTG_LOCK_REG_STATUS_FRAME_COUNT(0)];
        int ready = 0;

        if (rb_otg_lock_readback_ready(sm, fc, &ready) != RB_OTG_LOCK_OK) {
            return false;
        }
        if (ready) {
            return true;
        }
        IODelay(100);
    }
    return false;
}

void RBAMDFramebuffer::b3Reset(void)
{
    scaledCount = 0;
    scaledActiveSlot = 0;
    scaledActive = false;
    scaledSnapValid = false;
    bzero(scaledSlots, sizeof(scaledSlots));
    bzero(&scaledSnap, sizeof(scaledSnap));
    bzero(&b3Cap, sizeof(b3Cap));
    bzero(&switchRec, sizeof(switchRec));
    bzero(&firstScaledSwitch, sizeof(firstScaledSwitch));
    rb_b3_defer_reset(&b3Defer);
    bzero(&b3PendingWords, sizeof(b3PendingWords));
    b3PendingSclMode = 0;
    switchSeq = 0;
    setTimingCalls = 0;
    setTimingModes = 0;
    setTimingWhy = 0;
    setTimingBaseRet = 0;
    setTimingBaseCalled = false;
    preinstallDone = false;
    preinstallWhy = RB_B3_PREINSTALL_OK;
    bzero(preinstallTierWhy, sizeof(preinstallTierWhy));
    scaledWriteCalls = 0;
    scaledWriteOk = 0;
    scaledReadbackOk = 0;
    scaledRestores = 0;
    scaledRestoreRetries = 0;
    scaledRollbacks = 0;
    scaledRollbackFails = 0;
    scaledWhy = 0;
    b3Publish();
}

void RBAMDFramebuffer::b3Publish(void)
{
    const unsigned tiers = rb_b3_tier_count(b3Diag1440 ? 1 : 0);

    setProperty("RBFBScaledWriteArmed", scaledWriteArmed);
    setProperty("RBFBScaledDiag1440", b3Diag1440);
    setProperty("RBFBScaledCount", (uint64_t)scaledCount, 32);
    setProperty("RBFBScaledActive", scaledActive);
    setProperty("RBFBScaledActiveIdx", (uint64_t)scaledActiveSlot, 32);
    setProperty("RBFBSetTimingCalls", setTimingCalls, 64);
    setProperty("RBFBSetTimingModes", setTimingModes, 64);
    setProperty("RBFBSetTimingWhy", (uint64_t)setTimingWhy, 32);
    setProperty("RBFBSetTimingBaseRet", (uint64_t)setTimingBaseRet, 32);
    setProperty("RBFBSetTimingBaseCalled", setTimingBaseCalled);
    setProperty("RBFBPreinstallDone", preinstallDone);
    setProperty("RBFBPreinstallWhy", (uint64_t)preinstallWhy, 32);
    setProperty("RBFBPreinstallTiers", (uint64_t)tiers, 32);
    for (unsigned i = 0; i < RB_B3_MAX_TIERS; i++) {
        char key[24];
        snprintf(key, sizeof(key), "RBFBPreinstallWhy%u", i);
        setProperty(key, (uint64_t)preinstallTierWhy[i], 32);
    }
    setProperty("RBFBScaledWrites", scaledWriteCalls, 64);
    setProperty("RBFBScaledWriteOk", scaledWriteOk, 64);
    setProperty("RBFBReadbackOk", scaledReadbackOk, 64);
    setProperty("RBFBScaledRestores", scaledRestores, 64);
    setProperty("RBFBScaledRestoreRetries", scaledRestoreRetries, 64);
    setProperty("RBFBScaledRollbacks", scaledRollbacks, 64);
    setProperty("RBFBScaledRollbackFails", scaledRollbackFails, 64);
    setProperty("RBFBScaledWhy", (uint64_t)scaledWhy, 32);
    for (unsigned i = 0; i < RB_B3_MAX_MODES; i++) {
        char key[24];
        snprintf(key, sizeof(key), "RBFBScaledId%u", i);
        setProperty(key, (uint64_t)(i < scaledCount ? rb_b3_mode_id(i) : 0),
                    32);
    }

    /* 3bnd-ig: last scaled apply attempt capture. Only b3ApplySlot fills
     * b3Cap; b3RestoreNative never clears it, so a failed 1440 attempt stays
     * readable after switching back to native/1600. */
    setProperty("RBFBCapValid", (uint64_t)(b3Cap.valid ? 1 : 0), 32);
    setProperty("RBFBCapIdx", (uint64_t)b3Cap.idx, 32);
    setProperty("RBFBCapWhy", (uint64_t)b3Cap.why, 32);
    setProperty("RBFBCapWriteOk", (uint64_t)b3Cap.write_ok, 32);
    setProperty("RBFBCapReadbackOk", (uint64_t)b3Cap.readback_ok, 32);
    setProperty("RBFBCapHubpSurfCfg", (uint64_t)b3Cap.hubp_surf_cfg, 32);
    setProperty("RBFBCapHubpAddrCfg", (uint64_t)b3Cap.hubp_addr_cfg, 32);
    setProperty("RBFBCapHubpTiling", (uint64_t)b3Cap.hubp_tiling, 32);
    setProperty("RBFBCapPitch", (uint64_t)b3Cap.pitch, 32);
    setProperty("RBFBCapVpStart", (uint64_t)b3Cap.vp_start, 32);
    setProperty("RBFBCapVpDim", (uint64_t)b3Cap.vp_dim, 32);
    setProperty("RBFBCapHubpVpStartC", (uint64_t)b3Cap.act.hubp_vp_start_c, 32);
    setProperty("RBFBCapHubpVpDimC", (uint64_t)b3Cap.act.hubp_vp_dim_c, 32);
    setProperty("RBFBCapMpcSize", (uint64_t)b3Cap.act.dpp_mpc_size, 32);
    setProperty("RBFBCapSclMode", (uint64_t)b3Cap.act.dscl_scl_mode, 32);
    setProperty("RBFBCapTapCtl", (uint64_t)b3Cap.act.dscl_tap_control, 32);
    setProperty("RBFBCapControl", (uint64_t)b3Cap.act.dscl_control, 32);
    setProperty("RBFBCapHRatio", (uint64_t)b3Cap.act.dscl_h_ratio, 32);
    setProperty("RBFBCapHInit", (uint64_t)b3Cap.act.dscl_h_init, 32);
    setProperty("RBFBCapVRatio", (uint64_t)b3Cap.act.dscl_v_ratio, 32);
    setProperty("RBFBCapVInit", (uint64_t)b3Cap.act.dscl_v_init, 32);
    setProperty("RBFBCapVInitBot", (uint64_t)b3Cap.act.dscl_v_init_bot, 32);
    setProperty("RBFBCapHRatioC", (uint64_t)b3Cap.act.dscl_h_ratio_c, 32);
    setProperty("RBFBCapHInitC", (uint64_t)b3Cap.act.dscl_h_init_c, 32);
    setProperty("RBFBCapVRatioC", (uint64_t)b3Cap.act.dscl_v_ratio_c, 32);
    setProperty("RBFBCapVInitC", (uint64_t)b3Cap.act.dscl_v_init_c, 32);
    setProperty("RBFBCapVInitBotC", (uint64_t)b3Cap.act.dscl_v_init_bot_c, 32);
    setProperty("RBFBCapRecoutStart", (uint64_t)b3Cap.act.dscl_recout_start, 32);
    setProperty("RBFBCapRecoutSize", (uint64_t)b3Cap.act.dscl_recout_size, 32);
    setProperty("RBFBCapLbCtrl", (uint64_t)b3Cap.act.dscl_lb_memory_ctrl, 32);

    setProperty("RBFBCapPlanHubpPitch", (uint64_t)b3Cap.plan.hubp_pitch, 32);
    setProperty("RBFBCapPlanHubpVpStart", (uint64_t)b3Cap.plan.hubp_vp_start, 32);
    setProperty("RBFBCapPlanHubpVpDim", (uint64_t)b3Cap.plan.hubp_vp_dim, 32);
    setProperty("RBFBCapPlanHubpVpStartC",
                (uint64_t)b3Cap.plan.hubp_vp_start_c, 32);
    setProperty("RBFBCapPlanHubpVpDimC", (uint64_t)b3Cap.plan.hubp_vp_dim_c, 32);
    setProperty("RBFBCapPlanMpcSize", (uint64_t)b3Cap.plan.dpp_mpc_size, 32);
    setProperty("RBFBCapPlanSclMode", (uint64_t)b3Cap.plan.dscl_scl_mode, 32);
    setProperty("RBFBCapPlanTapCtl", (uint64_t)b3Cap.plan.dscl_tap_control, 32);
    setProperty("RBFBCapPlanControl", (uint64_t)b3Cap.plan.dscl_control, 32);
    setProperty("RBFBCapPlanHRatio", (uint64_t)b3Cap.plan.dscl_h_ratio, 32);
    setProperty("RBFBCapPlanHInit", (uint64_t)b3Cap.plan.dscl_h_init, 32);
    setProperty("RBFBCapPlanVRatio", (uint64_t)b3Cap.plan.dscl_v_ratio, 32);
    setProperty("RBFBCapPlanVInit", (uint64_t)b3Cap.plan.dscl_v_init, 32);
    setProperty("RBFBCapPlanVInitBot", (uint64_t)b3Cap.plan.dscl_v_init_bot, 32);
    setProperty("RBFBCapPlanHRatioC", (uint64_t)b3Cap.plan.dscl_h_ratio_c, 32);
    setProperty("RBFBCapPlanHInitC", (uint64_t)b3Cap.plan.dscl_h_init_c, 32);
    setProperty("RBFBCapPlanVRatioC", (uint64_t)b3Cap.plan.dscl_v_ratio_c, 32);
    setProperty("RBFBCapPlanVInitC", (uint64_t)b3Cap.plan.dscl_v_init_c, 32);
    setProperty("RBFBCapPlanVInitBotC",
                (uint64_t)b3Cap.plan.dscl_v_init_bot_c, 32);
    setProperty("RBFBCapPlanRecoutStart",
                (uint64_t)b3Cap.plan.dscl_recout_start, 32);
    setProperty("RBFBCapPlanRecoutSize",
                (uint64_t)b3Cap.plan.dscl_recout_size, 32);
    setProperty("RBFBCapPlanLbCtrl", (uint64_t)b3Cap.plan.dscl_lb_memory_ctrl, 32);
    setProperty("RBFBSnapHubpPitch", (uint64_t)scaledSnap.hubp_pitch, 32);
    setProperty("RBFB3DeferArmed", b3DeferArmed);
    setProperty("RBFB3DeferPending", (uint64_t)b3Defer.pending, 32);
    setProperty("RBFB3DeferSlot", (uint64_t)b3Defer.slot, 32);
    setProperty("RBFB3DeferPrepares", b3Defer.prepares, 64);
    setProperty("RBFB3DeferCommits", b3Defer.commits, 64);
    setProperty("RBFB3DeferRestores", b3Defer.restores, 64);
    setProperty("RBFB3DeferAborts", b3Defer.aborts, 64);
    setProperty("RBFB3DeferWhy", (uint64_t)b3Defer.last_why, 32);
}

static uint64_t b3FrameCount(volatile uint32_t *regs)
{
    if (!regs) {
        return 0;
    }
    return (uint64_t)(regs[kB3Seg2 + RB_OTG_LOCK_REG_STATUS_FRAME_COUNT(0)] &
                      RB_OTG_LOCK__FRAME_MASK);
}

/* 3bnd-ip: read-only mode switch record. Only memory reads plus the OTG frame
 * counter the B3 wait loop already reads; no register write. */
void RBAMDFramebuffer::b3SwitchBegin(uint32_t asked)
{
    switchSeq++;
    rb_b3_switch_record_begin(
        &switchRec, switchSeq, asked,
        scaledActive ? scaledActiveSlot : RB_B3_SWITCH_NO_ACTIVE,
        amtrSets, scaledWriteCalls, scaledRestores,
        b3FrameCount((blReady && blRegs) ? blRegs : NULL));
}

void RBAMDFramebuffer::b3SwitchEnd(uint32_t ret)
{
    rb_b3_switch_record_end(
        &switchRec, ret,
        scaledActive ? scaledActiveSlot : RB_B3_SWITCH_NO_ACTIVE,
        amtrSets, scaledWriteCalls, scaledRestores,
        b3FrameCount((blReady && blRegs) ? blRegs : NULL));
    rb_b3_switch_keep_first_scaled(&firstScaledSwitch, &switchRec);
}

/* 3bnd-iv: prepare a scaled slot without touching hardware. The actual
 * HUBP0/DPP0 store is held until the next 'amtr' flip so the new geometry
 * and the new primary surface address commit together. All validation is
 * the same preflight b3ApplySlot uses; only the lock/write is deferred. */
bool RBAMDFramebuffer::b3DeferPrepareSlot(unsigned index)
{
    struct rb_dscl_words w;
    struct rb_dscl_snapshot snap;
    struct rb_b3_preflight q;
    volatile uint32_t *regs = blRegs;
    const uint32_t seg = kB3Seg2;
    int have_words = 0;
    int have_snap = 0;

    bzero(&w, sizeof(w));
    bzero(&snap, sizeof(snap));
    scaledWhy = RB_B3_OK;
    if (index >= scaledCount || index >= RB_B3_MAX_MODES) {
        scaledWhy = RB_B3_E_MODE;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, NULL, NULL);
        b3Publish();
        return false;
    }
    struct rb_b3_slot *slot = &scaledSlots[index];
    if (rb_dscl_words_build(&slot->plan, &w) != RB_DSCL_OK) {
        scaledWhy = RB_B3_E_PLAN;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, NULL, NULL);
        b3Publish();
        return false;
    }
    have_words = 1;
    if (rb_b3_coef_program(b3CoefBuf, RB_B3_COEF_WRITES) !=
        RB_B3_COEF_WRITES) {
        scaledWhy = RB_B3_E_PLAN;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, &w, NULL);
        b3Publish();
        return false;
    }

    bzero(&q, sizeof(q));
    q.write_armed = scaledWriteArmed ? 1 : 0;
    q.timing_ready = timingReady ? 1 : 0;
    q.at_native = ((modeArmed ? modeCur : kModeIDFast) == kModeIDFast) ? 1 : 0;
    q.slot_valid = rb_b3_slot_plan_ok(slot, slot->plan.dst_w,
                                      slot->plan.dst_h) ? 1 : 0;
    q.plan_ok = q.slot_valid;
    q.bar_ready = (blReady && regs) ? 1 : 0;
    q.snapshot_ok = (q.bar_ready &&
                     rb_dscl_snapshot_read(regs, seg, &snap) == 0) ? 1 : 0;
    if (q.snapshot_ok) {
        have_snap = 1;
    }
    if (q.bar_ready) {
        const uint32_t flip_ctl =
            regs[seg + rb_hubp_dw(0u, RB_HUBP_REG_FLIP_CTL)];
        const uint32_t flip_ctl2 =
            regs[seg + rb_hubp_dw(0u, RB_HUBP_REG_FLIP_CTL2)];
        q.flip_safe = rb_b3_flip_safe(flip_ctl, flip_ctl2);
    }
    scaledWhy = rb_b3_preflight_why(&q);
    if (scaledWhy != RB_B3_OK) {
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0,
                           have_words ? &w : NULL,
                           have_snap ? &snap : NULL);
        b3Publish();
        return false;
    }

    /* Keep the native reference snapshot. A scaled->scaled deferred switch
     * does not pass through b3RestoreNative(), so this must not be replaced
     * with the previous scaled state. */
    if (!scaledSnapValid) {
        scaledSnap = snap;
        scaledSnapValid = true;
    }
    b3PendingWords = w;
    b3PendingSclMode = scaledSnap.dscl_scl_mode;
    if (!rb_b3_defer_begin_apply(&b3Defer, index, scaledCount)) {
        scaledWhy = RB_B3_E_MODE;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, &w, &snap);
        b3Publish();
        return false;
    }
    scaledWhy = RB_B3_OK;
    b3Publish();
    return true;
}

/* 3bnd-iv: run from setAttribute('amtr') with the pending slot prepared.
 * The OTG master update lock is held across the HUBP/DPP stores and the
 * hubpProgram() address write, so the new geometry and primary address
 * latch on the same vupdate. No wait loop here: this runs on the
 * accelerator's thread and must not block (rule 31). */
void RBAMDFramebuffer::b3DeferCommitWithFlip(uint64_t mc)
{
    uint32_t slot = 0;
    uint32_t kind;
    struct rb_otg_lock_words lw;
    struct rb_otg_lock_sm sm;
    uint32_t mode_w2 = 0;

    if (!b3DeferArmed || b3Defer.pending == RB_B3_DEFER_NONE ||
        !blReady || !blRegs) {
        hubpProgram(mc);
        return;
    }
    /* If the address would not be programmed, leave the pending write for a
     * later flip and let hubpProgram() publish its own refusal. */
    if (!hubpProgramWillWrite(mc)) {
        hubpProgram(mc);
        return;
    }

    kind = rb_b3_defer_take(&b3Defer, &slot);
    if (kind == RB_B3_DEFER_NONE) {
        hubpProgram(mc);
        return;
    }
    volatile uint32_t *regs = blRegs;
    const uint32_t seg = kB3Seg2;
    const uint64_t writesBefore = hubpWrites;

    if (kind == RB_B3_DEFER_APPLY) {
        scaledWriteCalls++;
    }
    if (!b3LockWords(regs, &lw)) {
        rb_b3_defer_done(&b3Defer, 0, RB_B3_E_LOCK_STATE);
        b3Publish();
        return;
    }
    rb_otg_lock_sm_init(&sm);
    const uint32_t acq = b3Acquire(regs, &lw, &sm);
    if (acq != RB_B3_OK) {
        rb_b3_defer_done(&b3Defer, 0, acq);
        b3Publish();
        return;
    }

    if (kind == RB_B3_DEFER_APPLY) {
        const uint32_t live_mode = regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF];
        uint32_t mode_w1 = 0;

        rb_b3_scl_mode_words(b3PendingSclMode, rb_b3_current_bank(live_mode),
                             &mode_w1, &mode_w2);
        regs[seg + RB_DSCL_REG_HUBP_PITCH_OFF] = b3PendingWords.hubp_pitch;
        if (b3Diag1440 && slot < scaledCount &&
            scaledSlots[slot].plan.src_w == 2880u) {
            regs[seg + RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF] = 0x21002u;
        }
        regs[seg + RB_DSCL_REG_HUBP_VP_DIM_OFF] = b3PendingWords.hubp_vp_dim;
        regs[seg + RB_DSCL_REG_HUBP_VP_START_OFF] =
            b3PendingWords.hubp_vp_start;
        regs[seg + RB_DSCL_REG_HUBP_VP_DIM_C_OFF] =
            b3PendingWords.hubp_vp_dim_c;
        regs[seg + RB_DSCL_REG_HUBP_VP_START_C_OFF] =
            b3PendingWords.hubp_vp_start_c;
        regs[seg + RB_DSCL_REG_DSCL_CONTROL_OFF] =
            b3PendingWords.dscl_control;
        regs[seg + RB_DSCL_REG_DSCL_RECOUT_START_OFF] =
            b3PendingWords.dscl_recout_start;
        regs[seg + RB_DSCL_REG_DSCL_RECOUT_SIZE_OFF] =
            b3PendingWords.dscl_recout_size;
        regs[seg + RB_DSCL_REG_DPP_MPC_SIZE_OFF] = b3PendingWords.dpp_mpc_size;
        regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF] = mode_w1;
        regs[seg + RB_DSCL_REG_DSCL_LB_MEMORY_CTRL_OFF] =
            b3PendingWords.dscl_lb_memory_ctrl;
        regs[seg + RB_DSCL_REG_DSCL_H_RATIO_OFF] =
            b3PendingWords.dscl_h_ratio;
        regs[seg + RB_DSCL_REG_DSCL_H_INIT_OFF] = b3PendingWords.dscl_h_init;
        regs[seg + RB_DSCL_REG_DSCL_V_RATIO_OFF] =
            b3PendingWords.dscl_v_ratio;
        regs[seg + RB_DSCL_REG_DSCL_V_INIT_OFF] = b3PendingWords.dscl_v_init;
        regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_OFF] =
            b3PendingWords.dscl_v_init_bot;
        regs[seg + RB_DSCL_REG_DSCL_H_RATIO_C_OFF] =
            b3PendingWords.dscl_h_ratio_c;
        regs[seg + RB_DSCL_REG_DSCL_H_INIT_C_OFF] =
            b3PendingWords.dscl_h_init_c;
        regs[seg + RB_DSCL_REG_DSCL_V_RATIO_C_OFF] =
            b3PendingWords.dscl_v_ratio_c;
        regs[seg + RB_DSCL_REG_DSCL_V_INIT_C_OFF] =
            b3PendingWords.dscl_v_init_c;
        regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_C_OFF] =
            b3PendingWords.dscl_v_init_bot_c;
        regs[seg + RB_DSCL_REG_DSCL_TAP_CONTROL_OFF] =
            b3PendingWords.dscl_tap_control;
        for (unsigned i = 0; i < RB_B3_COEF_WRITES; i++) {
            regs[seg + RB_DSCL_REG_DSCL_COEF_SELECT_OFF] =
                b3CoefBuf[i].select;
            regs[seg + RB_DSCL_REG_DSCL_COEF_DATA_OFF] = b3CoefBuf[i].data;
        }
        regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF] = mode_w2;
    } else {
        const struct rb_dscl_snapshot *s = &scaledSnap;

        regs[seg + RB_DSCL_REG_HUBP_PITCH_OFF] = s->hubp_pitch;
        regs[seg + RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF] = s->hubp_addr_config;
        regs[seg + RB_DSCL_REG_HUBP_VP_DIM_OFF] = s->hubp_vp_dim;
        regs[seg + RB_DSCL_REG_HUBP_VP_START_OFF] = s->hubp_vp_start;
        regs[seg + RB_DSCL_REG_HUBP_VP_DIM_C_OFF] = s->hubp_vp_dim_c;
        regs[seg + RB_DSCL_REG_HUBP_VP_START_C_OFF] = s->hubp_vp_start_c;
        regs[seg + RB_DSCL_REG_DSCL_CONTROL_OFF] = s->dscl_control;
        regs[seg + RB_DSCL_REG_DSCL_RECOUT_START_OFF] =
            s->dscl_recout_start;
        regs[seg + RB_DSCL_REG_DSCL_RECOUT_SIZE_OFF] = s->dscl_recout_size;
        regs[seg + RB_DSCL_REG_DPP_MPC_SIZE_OFF] = s->dpp_mpc_size;
        regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF] = s->dscl_scl_mode;
        regs[seg + RB_DSCL_REG_DSCL_LB_MEMORY_CTRL_OFF] =
            s->dscl_lb_memory_ctrl;
        regs[seg + RB_DSCL_REG_DSCL_H_RATIO_OFF] = s->dscl_h_ratio;
        regs[seg + RB_DSCL_REG_DSCL_H_INIT_OFF] = s->dscl_h_init;
        regs[seg + RB_DSCL_REG_DSCL_V_RATIO_OFF] = s->dscl_v_ratio;
        regs[seg + RB_DSCL_REG_DSCL_V_INIT_OFF] = s->dscl_v_init;
        regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_OFF] = s->dscl_v_init_bot;
        regs[seg + RB_DSCL_REG_DSCL_H_RATIO_C_OFF] = s->dscl_h_ratio_c;
        regs[seg + RB_DSCL_REG_DSCL_H_INIT_C_OFF] = s->dscl_h_init_c;
        regs[seg + RB_DSCL_REG_DSCL_V_RATIO_C_OFF] = s->dscl_v_ratio_c;
        regs[seg + RB_DSCL_REG_DSCL_V_INIT_C_OFF] = s->dscl_v_init_c;
        regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_C_OFF] = s->dscl_v_init_bot_c;
        regs[seg + RB_DSCL_REG_DSCL_TAP_CONTROL_OFF] = s->dscl_tap_control;
    }

    /* The surface address flips with the new geometry under the same lock. */
    hubpProgram(mc);
    const int wrote = hubpWrites != writesBefore;
    if (rb_otg_lock_program_done(&sm, 1) != RB_OTG_LOCK_OK) {
        regs[seg + RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(0)] = lw.unlock;
        rb_b3_defer_done(&b3Defer, 0, RB_B3_E_WRITE);
        b3Publish();
        return;
    }
    if (!b3Release(regs, &lw, &sm) || !wrote) {
        rb_b3_defer_done(&b3Defer, 0, RB_B3_E_WRITE);
        b3Publish();
        return;
    }

    struct rb_dscl_snapshot act;
    const int have_act = rb_dscl_snapshot_read(regs, seg, &act) == 0;
    int rb_ok = 0;

    if (have_act) {
        rb_ok = (kind == RB_B3_DEFER_APPLY)
            ? rb_b3_readback_ok(&act, &b3PendingWords, mode_w2)
            : rb_b3_snapshot_restored(&act, &scaledSnap);
    }
    if (!rb_ok) {
        scaledWhy = RB_B3_E_READBACK;
        if (kind == RB_B3_DEFER_APPLY) {
            rb_b3_capture_fill(&b3Cap, slot, RB_B3_E_READBACK, 1, 0,
                               &b3PendingWords, have_act ? &act : NULL);
        }
        rb_b3_defer_done(&b3Defer, 0, RB_B3_E_READBACK);
        b3Publish();
        return;
    }

    if (kind == RB_B3_DEFER_APPLY) {
        scaledWriteOk++;
        scaledReadbackOk++;
        scaledActive = true;
        scaledActiveSlot = slot;
        scaledWhy = RB_B3_OK;
        amtrSetsAtApply = amtrSets;
        amtrApplyMarked = true;
        amtrFlipPitch = 0;
        amtrFlipPitchExp = 0;
        amtrFlipPitchSets = 0;
        amtrFlipPitchBad = 0;
        rb_b3_capture_fill(&b3Cap, slot, RB_B3_OK, 1, 1,
                           &b3PendingWords, &act);
        rb_b3_defer_done(&b3Defer, 1, 0);
    } else {
        scaledActive = false;
        scaledActiveSlot = 0;
        scaledRestores++;
        scaledWhy = RB_B3_OK;
        rb_b3_defer_done(&b3Defer, 1, 0);
    }
    /* 3bnd-iy: the deferred commit updates scaled*, b3Cap and b3Defer in
     * memory after the prepare-time b3Publish(), so publish again here on
     * every exit path. b3Publish() only sets registry properties (no IOLog,
     * no hardware access, no wait loop). */
    b3Publish();
}

bool RBAMDFramebuffer::b3Preinstall(void)
{
    uint8_t cand[RB_V2_SIZE];
    struct rb_b3_slot tmp;
    unsigned accepted = 0u;
    const int diag1440 = b3Diag1440 ? 1 : 0;
    const unsigned tiers = rb_b3_tier_count(diag1440);

    preinstallDone = false;
    bzero(preinstallTierWhy, sizeof(preinstallTierWhy));
    preinstallWhy = rb_b3_preinstall_why(
        scaledWriteArmed ? 1 : 0, scaledTimingArmed ? 1 : 0,
        timingReady ? 1 : 0, scalerPublished ? 1 : 0);
    if (preinstallWhy != RB_B3_PREINSTALL_OK) {
        for (unsigned i = 0; i < tiers; i++) {
            preinstallTierWhy[i] = preinstallWhy;
        }
        b3Publish();
        return false;
    }
    if (scaledCount != 0u) {
        b3Publish();
        return false;
    }
    for (unsigned i = 0; i < tiers; i++) {
        struct rb_b3_tier t;

        if (accepted >= RB_B3_MAX_MODES || !rb_b3_tier_at(diag1440, i, &t)) {
            preinstallTierWhy[i] = RB_B3_E_MODE;
            continue;
        }
        bzero(&tmp, sizeof(tmp));
        preinstallTierWhy[i] = rb_b3_preinstall_candidate_wh_opt(
            timingV2, cand, t.w, t.h, diag1440, &tmp);
        if (preinstallTierWhy[i] == RB_B3_OK) {
            scaledSlots[accepted] = tmp;
            accepted++;
        }
    }
    scaledCount = accepted;
    if (accepted > 0u) {
        preinstallDone = true;
        preinstallWhy = RB_B3_PREINSTALL_OK;
    } else {
        preinstallWhy = RB_B3_E_PLAN;
        for (unsigned i = 0; i < tiers; i++) {
            if (preinstallTierWhy[i] != RB_B3_OK) {
                preinstallWhy = preinstallTierWhy[i];
                break;
            }
        }
    }
    b3Publish();
    return accepted > 0u;
}

int RBAMDFramebuffer::scaledIndexOf(IODisplayModeID id) const
{
    if (id < (IODisplayModeID)RB_B3_MODE_ID_BASE) {
        return -1;
    }
    const unsigned i = (unsigned)(id - (IODisplayModeID)RB_B3_MODE_ID_BASE);
    return i < scaledCount && i < RB_B3_MAX_MODES ? (int)i : -1;
}

bool RBAMDFramebuffer::b3ApplySlot(unsigned index)
{
    struct rb_dscl_words w;
    struct rb_dscl_snapshot snap;
    struct rb_dscl_snapshot act;
    struct rb_b3_preflight q;
    volatile uint32_t *regs = blRegs;
    const uint32_t seg = kB3Seg2;
    int have_words = 0;
    int have_snap = 0;
    int have_act = 0;
    int write_ok = 0;

    bzero(&w, sizeof(w));
    bzero(&snap, sizeof(snap));
    bzero(&act, sizeof(act));
    scaledWriteCalls++;
    scaledWhy = RB_B3_OK;
    if (index >= scaledCount || index >= RB_B3_MAX_MODES) {
        scaledWhy = RB_B3_E_MODE;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, NULL, NULL);
        b3Publish();
        return false;
    }
    struct rb_b3_slot *slot = &scaledSlots[index];
    if (rb_dscl_words_build(&slot->plan, &w) != RB_DSCL_OK) {
        scaledWhy = RB_B3_E_PLAN;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, NULL, NULL);
        b3Publish();
        return false;
    }
    have_words = 1;
    if (rb_b3_coef_program(b3CoefBuf, RB_B3_COEF_WRITES) !=
        RB_B3_COEF_WRITES) {
        scaledWhy = RB_B3_E_PLAN;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, &w, NULL);
        b3Publish();
        return false;
    }

    bzero(&q, sizeof(q));
    q.write_armed = scaledWriteArmed ? 1 : 0;
    q.timing_ready = timingReady ? 1 : 0;
    q.at_native = ((modeArmed ? modeCur : kModeIDFast) == kModeIDFast) ? 1 : 0;
    q.slot_valid = rb_b3_slot_plan_ok(slot, slot->plan.dst_w,
                                      slot->plan.dst_h) ? 1 : 0;
    q.plan_ok = q.slot_valid;
    q.bar_ready = (blReady && regs) ? 1 : 0;
    q.snapshot_ok = (q.bar_ready &&
                     rb_dscl_snapshot_read(regs, seg, &snap) == 0) ? 1 : 0;
    if (q.snapshot_ok) {
        have_snap = 1;
    }
    if (q.bar_ready) {
        const uint32_t flip_ctl =
            regs[seg + rb_hubp_dw(0u, RB_HUBP_REG_FLIP_CTL)];
        const uint32_t flip_ctl2 =
            regs[seg + rb_hubp_dw(0u, RB_HUBP_REG_FLIP_CTL2)];
        q.flip_safe = rb_b3_flip_safe(flip_ctl, flip_ctl2);
    }
    scaledWhy = rb_b3_preflight_why(&q);
    if (scaledWhy != RB_B3_OK) {
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0,
                           have_words ? &w : NULL,
                           have_snap ? &snap : NULL);
        b3Publish();
        return false;
    }

    scaledSnap = snap;
    scaledSnapValid = true;

    struct rb_otg_lock_words lw;
    struct rb_otg_lock_sm sm;

    if (!b3LockWords(regs, &lw)) {
        scaledWhy = RB_B3_E_LOCK_STATE;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, &w, &snap);
        b3Publish();
        return false;
    }
    rb_otg_lock_sm_init(&sm);
    const uint32_t acq = b3Acquire(regs, &lw, &sm);
    if (acq != RB_B3_OK) {
        scaledWhy = acq;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, &w, &snap);
        b3Publish();
        return false;
    }

    /* CURRENT is read inside the lock, before any DSCL write (proven
     * branch order); word1 keeps the snapshot SELECT and word2 flips the
     * live CURRENT bank. */
    const uint32_t live_mode = regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF];
    uint32_t mode_w1 = 0, mode_w2 = 0;
    rb_b3_scl_mode_words(snap.dscl_scl_mode, rb_b3_current_bank(live_mode),
                         &mode_w1, &mode_w2);

    /* HUBP0 pitch/viewport, then DPP0 DSCL sequence (Linux v6.6
     * dpp1_dscl_set_scaler_manual_scale order). No OTG/PHY writes. */
    regs[seg + RB_DSCL_REG_HUBP_PITCH_OFF] = w.hubp_pitch;
    if (b3Diag1440 && slot->plan.src_w == 2880u) {
        /* Controlled 1440 experiment: Linux v6.6 derives DCSURF_ADDR_CONFIG
         * 0x21002 for this 2880x1800 linear surface; the live value is 0. */
        regs[seg + RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF] = 0x21002u;
    }
    regs[seg + RB_DSCL_REG_HUBP_VP_DIM_OFF] = w.hubp_vp_dim;
    regs[seg + RB_DSCL_REG_HUBP_VP_START_OFF] = w.hubp_vp_start;
    regs[seg + RB_DSCL_REG_HUBP_VP_DIM_C_OFF] = w.hubp_vp_dim_c;
    regs[seg + RB_DSCL_REG_HUBP_VP_START_C_OFF] = w.hubp_vp_start_c;

    regs[seg + RB_DSCL_REG_DSCL_CONTROL_OFF] = w.dscl_control;
    regs[seg + RB_DSCL_REG_DSCL_RECOUT_START_OFF] = w.dscl_recout_start;
    regs[seg + RB_DSCL_REG_DSCL_RECOUT_SIZE_OFF] = w.dscl_recout_size;
    regs[seg + RB_DSCL_REG_DPP_MPC_SIZE_OFF] = w.dpp_mpc_size;
    regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF] = mode_w1;
    regs[seg + RB_DSCL_REG_DSCL_LB_MEMORY_CTRL_OFF] =
        w.dscl_lb_memory_ctrl;
    regs[seg + RB_DSCL_REG_DSCL_H_RATIO_OFF] = w.dscl_h_ratio;
    regs[seg + RB_DSCL_REG_DSCL_H_INIT_OFF] = w.dscl_h_init;
    regs[seg + RB_DSCL_REG_DSCL_V_RATIO_OFF] = w.dscl_v_ratio;
    regs[seg + RB_DSCL_REG_DSCL_V_INIT_OFF] = w.dscl_v_init;
    regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_OFF] = w.dscl_v_init_bot;
    regs[seg + RB_DSCL_REG_DSCL_H_RATIO_C_OFF] = w.dscl_h_ratio_c;
    regs[seg + RB_DSCL_REG_DSCL_H_INIT_C_OFF] = w.dscl_h_init_c;
    regs[seg + RB_DSCL_REG_DSCL_V_RATIO_C_OFF] = w.dscl_v_ratio_c;
    regs[seg + RB_DSCL_REG_DSCL_V_INIT_C_OFF] = w.dscl_v_init_c;
    regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_C_OFF] = w.dscl_v_init_bot_c;
    regs[seg + RB_DSCL_REG_DSCL_TAP_CONTROL_OFF] = w.dscl_tap_control;
    for (unsigned i = 0; i < RB_B3_COEF_WRITES; i++) {
        regs[seg + RB_DSCL_REG_DSCL_COEF_SELECT_OFF] = b3CoefBuf[i].select;
        regs[seg + RB_DSCL_REG_DSCL_COEF_DATA_OFF] = b3CoefBuf[i].data;
    }
    regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF] = mode_w2;

    if (rb_otg_lock_program_done(&sm, 1) != RB_OTG_LOCK_OK) {
        regs[seg + RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(0)] = lw.unlock;
        scaledWhy = RB_B3_E_WRITE;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, &w, &snap);
        if (b3RestoreNative()) {
            scaledRollbacks++;
            scaledWhy = RB_B3_E_WRITE;
        }
        b3Publish();
        return false;
    }
    if (!b3Release(regs, &lw, &sm)) {
        scaledWhy = RB_B3_E_WRITE;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, 0, 0, &w, &snap);
        if (b3RestoreNative()) {
            scaledRollbacks++;
            scaledWhy = RB_B3_E_WRITE;
        }
        b3Publish();
        return false;
    }
    write_ok = 1;

    const int wait_ok = b3WaitFrames(regs, &sm);
    have_act = rb_dscl_snapshot_read(regs, seg, &act) == 0;
    int rb_ok = 0;
    if (wait_ok && have_act) {
        rb_ok = rb_b3_readback_ok(&act, &w, mode_w2);
    }
    if (!rb_ok) {
        scaledWhy = RB_B3_E_READBACK;
        rb_b3_capture_fill(&b3Cap, index, scaledWhy, write_ok, 0, &w,
                           have_act ? &act : &snap);
        if (b3RestoreNative()) {
            scaledRollbacks++;
            scaledWhy = RB_B3_E_READBACK;
        }
        b3Publish();
        return false;
    }

    scaledWriteOk++;
    scaledReadbackOk++;
    scaledActive = true;
    scaledActiveSlot = index;
    scaledWhy = RB_B3_OK;
    amtrSetsAtApply = amtrSets;
    amtrApplyMarked = true;
    /* 3bnd-ij: measure flips in THIS mode, not the previous one. Without the
     * reset a 1440 boot could report the 1600 flip's 3200 pitch and look like
     * WindowServer kept the wrong surface even if no flip happened yet. */
    amtrFlipPitch = 0;
    amtrFlipPitchExp = 0;
    amtrFlipPitchSets = 0;
    amtrFlipPitchBad = 0;
    rb_b3_capture_fill(&b3Cap, index, RB_B3_OK, 1, 1, &w, &act);
    b3Publish();
    return true;
}

bool RBAMDFramebuffer::b3RestoreNative(void)
{
    struct rb_otg_lock_words lw;
    struct rb_otg_lock_sm sm;
    struct rb_dscl_snapshot act;
    uint32_t lastWhy = RB_B3_E_RESTORE;

    if (!scaledSnapValid || !blReady || !blRegs) {
        scaledActive = false;
        scaledActiveSlot = 0;
        scaledWhy = RB_B3_E_RESTORE;
        scaledRollbackFails++;
        b3Publish();
        return false;
    }
    volatile uint32_t *regs = blRegs;
    const uint32_t seg = kB3Seg2;
    const struct rb_dscl_snapshot *s = &scaledSnap;

    for (unsigned attempt = 0;
         attempt < rb_b3_restore_max_attempts(); attempt++) {
        int ok = 0;

        if (attempt > 0u) {
            scaledRestoreRetries++;
        }
        if (!b3LockWords(regs, &lw)) {
            lastWhy = RB_B3_E_LOCK_STATE;
        } else {
            rb_otg_lock_sm_init(&sm);
            const uint32_t acq = b3Acquire(regs, &lw, &sm);
            if (acq != RB_B3_OK) {
                lastWhy = acq;
            } else {
                regs[seg + RB_DSCL_REG_HUBP_PITCH_OFF] = s->hubp_pitch;
                regs[seg + RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF] =
                    s->hubp_addr_config;
                regs[seg + RB_DSCL_REG_HUBP_VP_DIM_OFF] = s->hubp_vp_dim;
                regs[seg + RB_DSCL_REG_HUBP_VP_START_OFF] = s->hubp_vp_start;
                regs[seg + RB_DSCL_REG_HUBP_VP_DIM_C_OFF] = s->hubp_vp_dim_c;
                regs[seg + RB_DSCL_REG_HUBP_VP_START_C_OFF] = s->hubp_vp_start_c;
                regs[seg + RB_DSCL_REG_DSCL_CONTROL_OFF] = s->dscl_control;
                regs[seg + RB_DSCL_REG_DSCL_RECOUT_START_OFF] = s->dscl_recout_start;
                regs[seg + RB_DSCL_REG_DSCL_RECOUT_SIZE_OFF] = s->dscl_recout_size;
                regs[seg + RB_DSCL_REG_DPP_MPC_SIZE_OFF] = s->dpp_mpc_size;
                regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF] = s->dscl_scl_mode;
                regs[seg + RB_DSCL_REG_DSCL_LB_MEMORY_CTRL_OFF] =
                    s->dscl_lb_memory_ctrl;
                regs[seg + RB_DSCL_REG_DSCL_H_RATIO_OFF] = s->dscl_h_ratio;
                regs[seg + RB_DSCL_REG_DSCL_H_INIT_OFF] = s->dscl_h_init;
                regs[seg + RB_DSCL_REG_DSCL_V_RATIO_OFF] = s->dscl_v_ratio;
                regs[seg + RB_DSCL_REG_DSCL_V_INIT_OFF] = s->dscl_v_init;
                regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_OFF] = s->dscl_v_init_bot;
                regs[seg + RB_DSCL_REG_DSCL_H_RATIO_C_OFF] = s->dscl_h_ratio_c;
                regs[seg + RB_DSCL_REG_DSCL_H_INIT_C_OFF] = s->dscl_h_init_c;
                regs[seg + RB_DSCL_REG_DSCL_V_RATIO_C_OFF] = s->dscl_v_ratio_c;
                regs[seg + RB_DSCL_REG_DSCL_V_INIT_C_OFF] = s->dscl_v_init_c;
                regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_C_OFF] = s->dscl_v_init_bot_c;
                regs[seg + RB_DSCL_REG_DSCL_TAP_CONTROL_OFF] = s->dscl_tap_control;

                if (rb_otg_lock_program_done(&sm, 1) != RB_OTG_LOCK_OK) {
                    regs[seg + RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(0)] = lw.unlock;
                    lastWhy = RB_B3_E_WRITE;
                } else if (!b3Release(regs, &lw, &sm) ||
                           !b3WaitFrames(regs, &sm) ||
                           rb_dscl_snapshot_read(regs, seg, &act) != 0 ||
                           !rb_b3_snapshot_restored(&act, s)) {
                    lastWhy = RB_B3_E_RESTORE;
                } else {
                    ok = 1;
                }
            }
        }
        if (rb_b3_restore_next(attempt, ok) == RB_B3_RESTORE_DONE) {
            scaledActive = false;
            scaledActiveSlot = 0;
            scaledRestores++;
            scaledWhy = RB_B3_OK;
            b3Publish();
            return true;
        }
    }
    scaledActive = false;
    scaledActiveSlot = 0;
    scaledWhy = lastWhy;
    scaledRollbackFails++;
    b3Publish();
    return false;
}

IOReturn RBAMDFramebuffer::setDetailedTimings(OSArray *array)
{
    setTimingCalls++;
    setTimingWhy = 0;

    if (!array) {
        setTimingWhy = RB_B2_E_ARGS;
        b3Publish();
        return kIOReturnBadArgument;
    }
    if (!scaledWriteArmed) {
        setTimingWhy = RB_B3_SETTIMING_E_WRITE;
        b3Publish();
        return kIOReturnUnsupported;
    }
    if (!scaledTimingArmed || !timingReady) {
        setTimingWhy = RB_B2_E_NOT_ARMED;
        b3Publish();
        return kIOReturnUnsupported;
    }
    const unsigned count = array->getCount();
    if (count == 0u) {
        if (scaledActive) {
            setTimingWhy = RB_B3_SETTIMING_E_SHAPE;
            b3Publish();
            return kIOReturnUnsupported;
        }
        scaledCount = 0;
        bzero(scaledSlots, sizeof(scaledSlots));
        setTimingWhy = 0;
        b3Publish();
        return kIOReturnSuccess;
    }
    if (count > RB_B3_MAX_MODES) {
        setTimingWhy = RB_B3_SETTIMING_E_SHAPE;
        b3Publish();
        return kIOReturnUnsupported;
    }

    struct rb_b3_slot tmp;
    struct { uint32_t w, h; } seen[RB_B3_MAX_MODES];
    bzero(seen, sizeof(seen));
    for (unsigned i = 0; i < count; i++) {
        OSObject *obj = array->getObject(i);
        OSData *data = OSDynamicCast(OSData, obj);
        if (!data || data->getLength() != RB_V2_SIZE) {
            setTimingWhy = RB_B2_E_ARGS;
            b3Publish();
            return kIOReturnUnsupported;
        }
        const uint8_t *v2 =
            static_cast<const uint8_t *>(data->getBytesNoCopy());
        if (!v2) {
            setTimingWhy = RB_B2_E_ARGS;
            b3Publish();
            return kIOReturnUnsupported;
        }
        const uint32_t why = rb_b3_slot_validate_opt(
            timingV2, timingReady ? 1 : 0, 1, v2, b3Diag1440 ? 1 : 0,
            &tmp);
        if (why != RB_B3_OK) {
            setTimingWhy = why;
            b3Publish();
            return kIOReturnUnsupported;
        }
        for (unsigned j = 0; j < i; j++) {
            if (seen[j].w == tmp.scaled_w && seen[j].h == tmp.scaled_h) {
                setTimingWhy = RB_B3_SETTIMING_E_SHAPE;
                b3Publish();
                return kIOReturnUnsupported;
            }
        }
        seen[i].w = tmp.scaled_w;
        seen[i].h = tmp.scaled_h;
    }

    for (unsigned i = 0; i < count; i++) {
        OSData *data = OSDynamicCast(OSData, array->getObject(i));
        const uint8_t *v2 =
            static_cast<const uint8_t *>(data->getBytesNoCopy());
        (void)rb_b3_slot_validate_opt(
            timingV2, timingReady ? 1 : 0, 1, v2, b3Diag1440 ? 1 : 0,
            &scaledSlots[i]);
    }
    scaledCount = count;
    setTimingModes = count;
    setTimingWhy = 0;
    /* IOFramebuffer::setDetailedTimings is an empty stub on this kernel
     * (returns kIOReturnUnsupported); calling it was inert. Our mode table
     * is the authority and is exposed through getDisplayModes(). */
    setTimingBaseRet = 0;
    setTimingBaseCalled = false;
    b3Publish();
    return kIOReturnSuccess;
}
