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

void RBAMDFramebuffer::b3Reset(void)
{
    scaledCount = 0;
    scaledActiveSlot = 0;
    scaledActive = false;
    scaledSnapValid = false;
    bzero(scaledSlots, sizeof(scaledSlots));
    bzero(&scaledSnap, sizeof(scaledSnap));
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
    scaledRollbacks = 0;
    scaledRollbackFails = 0;
    scaledWhy = 0;
    b3Publish();
}

void RBAMDFramebuffer::b3Publish(void)
{
    setProperty("RBFBScaledWriteArmed", scaledWriteArmed);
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
    setProperty("RBFBPreinstallTiers", (uint64_t)RB_B3_TIER_COUNT, 32);
    for (unsigned i = 0; i < RB_B3_TIER_COUNT; i++) {
        char key[24];
        snprintf(key, sizeof(key), "RBFBPreinstallWhy%u", i);
        setProperty(key, (uint64_t)preinstallTierWhy[i], 32);
    }
    setProperty("RBFBScaledWrites", scaledWriteCalls, 64);
    setProperty("RBFBScaledWriteOk", scaledWriteOk, 64);
    setProperty("RBFBReadbackOk", scaledReadbackOk, 64);
    setProperty("RBFBScaledRestores", scaledRestores, 64);
    setProperty("RBFBScaledRollbacks", scaledRollbacks, 64);
    setProperty("RBFBScaledRollbackFails", scaledRollbackFails, 64);
    setProperty("RBFBScaledWhy", (uint64_t)scaledWhy, 32);
    for (unsigned i = 0; i < RB_B3_MAX_MODES; i++) {
        char key[24];
        snprintf(key, sizeof(key), "RBFBScaledId%u", i);
        setProperty(key, (uint64_t)(i < scaledCount ? rb_b3_mode_id(i) : 0),
                    32);
    }
}

bool RBAMDFramebuffer::b3Preinstall(void)
{
    uint8_t cand[RB_V2_SIZE];
    struct rb_b3_slot tmp;
    unsigned accepted = 0u;

    preinstallDone = false;
    bzero(preinstallTierWhy, sizeof(preinstallTierWhy));
    preinstallWhy = rb_b3_preinstall_why(
        scaledWriteArmed ? 1 : 0, scaledTimingArmed ? 1 : 0,
        timingReady ? 1 : 0, scalerPublished ? 1 : 0);
    if (preinstallWhy != RB_B3_PREINSTALL_OK) {
        for (unsigned i = 0; i < RB_B3_TIER_COUNT; i++) {
            preinstallTierWhy[i] = preinstallWhy;
        }
        b3Publish();
        return false;
    }
    if (scaledCount != 0u) {
        b3Publish();
        return false;
    }
    for (unsigned i = 0; i < RB_B3_TIER_COUNT; i++) {
        if (accepted >= RB_B3_MAX_MODES) {
            preinstallTierWhy[i] = RB_B3_E_MODE;
            continue;
        }
        bzero(&tmp, sizeof(tmp));
        preinstallTierWhy[i] = rb_b3_preinstall_candidate_wh(
            timingV2, cand, rb_b3_tiers[i].w, rb_b3_tiers[i].h, &tmp);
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
        for (unsigned i = 0; i < RB_B3_TIER_COUNT; i++) {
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
    struct rb_b3_preflight q;
    volatile uint32_t *regs = blRegs;
    const uint32_t seg = kB3Seg2;

    scaledWriteCalls++;
    scaledWhy = RB_B3_OK;
    if (index >= scaledCount || index >= RB_B3_MAX_MODES) {
        scaledWhy = RB_B3_E_MODE;
        b3Publish();
        return false;
    }
    struct rb_b3_slot *slot = &scaledSlots[index];
    if (rb_dscl_words_build(&slot->plan, &w) != RB_DSCL_OK) {
        scaledWhy = RB_B3_E_PLAN;
        b3Publish();
        return false;
    }
    if (rb_b3_coef_program(b3CoefBuf, RB_B3_COEF_WRITES) !=
        RB_B3_COEF_WRITES) {
        scaledWhy = RB_B3_E_PLAN;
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
    if (q.bar_ready) {
        const uint32_t flip_ctl =
            regs[seg + rb_hubp_dw(0u, RB_HUBP_REG_FLIP_CTL)];
        const uint32_t flip_ctl2 =
            regs[seg + rb_hubp_dw(0u, RB_HUBP_REG_FLIP_CTL2)];
        q.flip_safe = rb_b3_flip_safe(flip_ctl, flip_ctl2);
    }
    scaledWhy = rb_b3_preflight_why(&q);
    if (scaledWhy != RB_B3_OK) {
        b3Publish();
        return false;
    }

    scaledSnap = snap;
    scaledSnapValid = true;

    const uint32_t cur_bank = rb_b3_current_bank(snap.dscl_scl_mode);
    uint32_t mode_w1 = 0, mode_w2 = 0;
    rb_b3_scl_mode_words(snap.dscl_scl_mode, cur_bank, &mode_w1, &mode_w2);

    /* HUBP0 pitch/viewport, then DPP0 DSCL sequence (Linux v6.6
     * dpp1_dscl_set_scaler_manual_scale order). No OTG/PHY writes. */
    regs[seg + RB_DSCL_REG_HUBP_PITCH_OFF] = w.hubp_pitch;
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

    struct rb_dscl_snapshot act;
    const int read_ok = (rb_dscl_snapshot_read(regs, seg, &act) == 0);
    const int rb_ok = read_ok &&
        rb_b3_readback_ok(&act, &w, mode_w2,
                          b3CoefBuf[RB_B3_COEF_WRITES - 1u].select,
                          b3CoefBuf[RB_B3_COEF_WRITES - 1u].data);
    if (!rb_ok) {
        scaledWhy = RB_B3_E_READBACK;
        if (b3RestoreNative()) {
            scaledRollbacks++;
        } else {
            scaledRollbackFails++;
            scaledWhy = RB_B3_E_RESTORE;
        }
        b3Publish();
        return false;
    }

    scaledWriteOk++;
    scaledReadbackOk++;
    scaledActive = true;
    scaledActiveSlot = index;
    scaledWhy = RB_B3_OK;
    b3Publish();
    return true;
}

bool RBAMDFramebuffer::b3RestoreNative(void)
{
    if (!scaledSnapValid || !blReady || !blRegs) {
        scaledWhy = RB_B3_E_RESTORE;
        scaledRollbackFails++;
        b3Publish();
        return false;
    }
    volatile uint32_t *regs = blRegs;
    const uint32_t seg = kB3Seg2;
    const struct rb_dscl_snapshot *s = &scaledSnap;

    regs[seg + RB_DSCL_REG_HUBP_PITCH_OFF] = s->hubp_pitch;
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
    regs[seg + RB_DSCL_REG_DSCL_COEF_SELECT_OFF] = s->dscl_coef_select;
    regs[seg + RB_DSCL_REG_DSCL_COEF_DATA_OFF] = s->dscl_coef_data;

    struct rb_dscl_snapshot act;
    if (rb_dscl_snapshot_read(regs, seg, &act) != 0 ||
        !rb_b3_snapshot_restored(&act, s)) {
        scaledWhy = RB_B3_E_RESTORE;
        scaledRollbackFails++;
        b3Publish();
        return false;
    }
    scaledActive = false;
    scaledRestores++;
    scaledWhy = RB_B3_OK;
    b3Publish();
    return true;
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
        const uint32_t why = rb_b3_slot_validate(
            timingV2, timingReady ? 1 : 0, 1, v2, &tmp);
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
        (void)rb_b3_slot_validate(
            timingV2, timingReady ? 1 : 0, 1, v2, &scaledSlots[i]);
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
