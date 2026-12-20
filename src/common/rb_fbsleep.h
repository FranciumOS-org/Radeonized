/* SPDX-License-Identifier: MIT */
#ifndef RB_FBSLEEP_H
#define RB_FBSLEEP_H
/* 3bnd-eb: the panel's backlight follows the display's power state.
 *
 * THE BUG. On display sleep and on the Apple menu's Sleep, the internal panel
 * stays lit with a frozen picture while the external monitor turns off. The
 * framebuffer never acted on a power change: it has no kIOPowerAttribute
 * handling, and its kConnectionPower handling was an acknowledgement that
 * changed nothing (RBAMDFramebuffer.cpp, setAttributeForConnection). So the
 * PWM kept the backlight at the user's level with nothing on the screen.
 *
 * THE TWO ENTRY POINTS, both read in the MacKernelSDK headers
 * (third_party/MacKernelSDK/Headers/IOKit/graphics):
 *   - setAttribute(kIOPowerAttribute, state)   IOFramebuffer.h:737 documents
 *     it as the attribute the base class uses to ask the SUBCLASS to carry
 *     out a power state change. IOGraphicsTypes.h:257, 'powr'.
 *   - setAttributeForConnection(kConnectionPower, value)   IOGraphicsTypes.h:1054,
 *     also 'powr'. The value carries kFBDisplayUsablePowerState (0x80000000)
 *     and kFBDisplayPowerStateMask (0x0000ffff), IOFramebuffer.h:258-259.
 * Which one IOGraphics uses for the internal panel's display sleep is NOT
 * established by the headers. Both are handled, each is counted separately,
 * and the readout says which fired (journal 3bnd-eb).
 *
 * WHAT IS INFERRED, and where it is marked. The header does not enumerate the
 * kIOPowerAttribute states. The IOPMPowerState convention is that state 0 is
 * the lowest state a driver defines, the one it enters to go dark. So an
 * ordinal of 0 is OFF and any other value is ON. That is an INFERENCE, and it
 * is why every value received is published (fbsl_last_value) for the first
 * boot to check against.
 *
 * THE FAIL-SAFE SHAPE. A panel left dark is the one state this file must not
 * leave behind, so:
 *   - anything that is not a clear OFF restores the backlight (unknown
 *     transitions included);
 *   - an OFF is ignored until the framebuffer has seen an ON at least once,
 *     because the first power call of a boot can be a 0 before the panel has
 *     ever been lit (the boot-time case cannot be dark by construction);
 *   - the dark flag only moves when the register write it describes succeeded.
 *
 * WHAT THE DARK STATE IS. rb_bl_clamp() has a non-zero floor (RB_BL_LEVEL_
 * FLOOR, 7.8 %), so blSetLevel() can never reach duty 0, and the dark state
 * writes the raw count 0 through its own path instead. The PWM keeps
 * BL_PWM_EN set; only BL_ACTIVE_INT_FRAC_CNT changes, the same single field
 * every brightness write already changes. Whether duty 0 is dark at the panel
 * is a PHYSICAL question this code cannot answer: the register reads back 0,
 * and that is evidence the write reached the chip, not that light is off.
 *
 * Every decision here is a pure function so the hosttest owns it (the same
 * contract as rb_backlight.h, rb_hubp.h). The kext only calls them. */

#include <stdint.h>
#include "rb_backlight.h"

/* kFBDisplayUsablePowerState and kFBDisplayPowerStateMask, IOFramebuffer.h:258-259. */
#define RB_FBSLEEP_USABLE       0x80000000u
#define RB_FBSLEEP_STATE_MASK   0x0000ffffu

/* The duty count written for OFF. Zero is the value the backlight path never
 * writes otherwise (blSetLevel's clamp refuses it), so the OFF write is
 * distinguishable from any brightness write in the register history. */
#define RB_FBSLEEP_OFF_COUNT    0u

/* Event classes produced by the decoders below. */
enum rb_fbsleep_event {
    RB_FBSLEEP_EV_UNKNOWN = 0,
    RB_FBSLEEP_EV_OFF     = 1,
    RB_FBSLEEP_EV_ON      = 2
};

/* What the kext must do for an event. */
enum rb_fbsleep_action {
    RB_FBSLEEP_ACT_NONE    = 0,
    RB_FBSLEEP_ACT_DARKEN  = 1,
    RB_FBSLEEP_ACT_LIGHTEN = 2
};

struct rb_fbsleep_state {
    uint32_t seen_on;   /* an ON has been received this boot */
    uint32_t dark;      /* the panel was darkened and not yet restored */
};

/* kIOPowerAttribute. The value is the power state ordinal (INFERRED: 0 is
 * the sleep state). Nonzero means lit, which includes any intermediate state:
 * an intermediate state is restored rather than guessed at. */
static inline int rb_fbsleep_decode_power(uint64_t value)
{
    return value == 0u ? RB_FBSLEEP_EV_OFF : RB_FBSLEEP_EV_ON;
}

/* kConnectionPower. Usable set is lit. Usable clear with state 0 is off.
 * Usable clear with any other state is a value this file does not
 * understand, and it is UNKNOWN, which restores. */
static inline int rb_fbsleep_decode_conn(uint64_t value)
{
    if ((value & RB_FBSLEEP_USABLE) != 0u) {
        return RB_FBSLEEP_EV_ON;
    }
    if ((value & RB_FBSLEEP_STATE_MASK) == 0u) {
        return RB_FBSLEEP_EV_OFF;
    }
    return RB_FBSLEEP_EV_UNKNOWN;
}

/* The transition. Mutates only seen_on, and only on ON; `dark` moves in
 * rb_fbsleep_commit(), after the write it describes has succeeded. */
static inline int rb_fbsleep_step(struct rb_fbsleep_state *s, int ev)
{
    switch (ev) {
    case RB_FBSLEEP_EV_ON:
        s->seen_on = 1u;
        return s->dark ? RB_FBSLEEP_ACT_LIGHTEN : RB_FBSLEEP_ACT_NONE;
    case RB_FBSLEEP_EV_OFF:
        if (!s->seen_on) {
            return RB_FBSLEEP_ACT_NONE;     /* boot guard: never lit yet */
        }
        return s->dark ? RB_FBSLEEP_ACT_NONE : RB_FBSLEEP_ACT_DARKEN;
    default:
        /* Unknown: restore if we are dark, otherwise leave the panel alone. */
        return s->dark ? RB_FBSLEEP_ACT_LIGHTEN : RB_FBSLEEP_ACT_NONE;
    }
}

/* Record the outcome of the write. A failed write leaves `dark` where it
 * was, so a failed restore stays dark and is retried on the next event, and
 * a failed darken stays lit and is retried on the next OFF. */
static inline void rb_fbsleep_commit(struct rb_fbsleep_state *s, int act, int ok)
{
    if (!ok) {
        return;
    }
    if (act == RB_FBSLEEP_ACT_DARKEN) {
        s->dark = 1u;
    } else if (act == RB_FBSLEEP_ACT_LIGHTEN) {
        s->dark = 0u;
    }
}

/* The count to restore to. The saved count is what the chip held when we
 * darkened (or the level the user set while dark). It is never restored
 * below the floor: a restore to duty 0 would be the dead-looking screen
 * rb_backlight.h refuses, and the one state this path must not leave. */
static inline uint32_t rb_fbsleep_restore_count(uint32_t saved_count, uint32_t period_cntl)
{
    const uint32_t floor_count = rb_bl_count_from_level(RB_BL_LEVEL_FLOOR, period_cntl);
    const uint32_t c = saved_count & RB_BL_CNTL_ACTIVE_CNT_MASK;
    return c < floor_count ? floor_count : c;
}

/* A brightness request that arrives while dark is saved as a count, not
 * written. Same clamp and same arithmetic as blSetLevel, so the value it will
 * restore to is the one the user asked for. */
static inline uint32_t rb_fbsleep_count_for_level(uint32_t level, uint32_t floor,
                                                  uint32_t period_cntl)
{
    return rb_bl_count_from_level(rb_bl_clamp(level, floor), period_cntl);
}

/* --- 3bnd-eb-2: the power driver ----------------------------------------
 *
 * WHY THE SLEEP PATH NEVER RAN (measured 3bnd-eb live, boot 752: every RBFBSl
 * counter 0 across a display sleep and wake; ioreg RBAMDFramebuffer has an
 * IOPowerManagement dict with CapabilityFlags 0 and NO MaxPowerState).
 *
 * IOGraphicsFamily only sends a framebuffer its power changes through a
 * registered power driver. Read in IOGraphicsFamily (build/re/iog/):
 *   - IOFramebuffer::setPowerState (0x14cfcb40) is the IOService power-driver
 *     entry. It only QUEUES the change: it writes the pending state nibble
 *     (bits 8-11 of 0x198) and the pending bit (0x1000), then wakes the
 *     IOFBController thread.
 *   - IOFramebuffer::checkPowerWork (0x14cef2f8), on that thread, sends the
 *     subclass setAttribute('pwrs', state) (kIOPowerStateAttribute,
 *     IOGraphicsTypes.h:256) and then acknowledges. State 1 is sent as 1 or 2
 *     depending on a dark flag, 0 is off, 2 is on.
 *   - IODisplayConnect::joinPMtree (0x14ceb39c) forwards to the framebuffer,
 *     so the display's PM branch hangs off the framebuffer's own PM node.
 * IOGraphicsFamily itself never calls PMinit or registerPowerDriver (no call
 * sites in the whole extract). The framebuffer must register itself.
 *
 * Apple's own framebuffer does exactly that. AMDRadeonX6000_AmdRadeonFramebuffer
 * (its live node has MaxPowerState 2, CapabilityFlags 0x8000) carries the
 * PMinit / registerPowerDriver / joinPMtree imports, and it overrides
 * initialPowerStateForDomainState and maxCapabilityForDomainState. Disassembled
 * in build/re/iog/amdfb_ann.dis: both return 2 when the domain bit
 * kIOPMPowerOn (0x2) is set and 0 when it is clear.
 *
 * So this file's table is 3 states, matching IOGraphics' 0/1/2 pending
 * numbering: 0 off, 1 dim (IOGraphics' own mapping), 2 usable and on. The
 * domain overrides follow AMD's. The PM tree never asks for state 1 here. */

/* kIOPMPowerOn 0x2 and kIOPMDeviceUsable 0x8000, IOPM.h:102-103. Literal
 * values because the host build has no Apple headers. */
#define RB_FBSLEEP_PM_POWER_ON       0x00000002ul
#define RB_FBSLEEP_PM_DEVICE_USABLE  0x00008000ul
#define RB_FBSLEEP_PM_STATES         3u
#define RB_FBSLEEP_PM_OFF_STATE      0u
#define RB_FBSLEEP_PM_ON_STATE       2u

/* capabilityFlags of table entry idx. Off advertises nothing; dim is powered
 * but not usable; on is powered and usable. */
static inline unsigned long rb_fbsleep_pm_capability(unsigned idx)
{
    if (idx == RB_FBSLEEP_PM_ON_STATE) {
        return RB_FBSLEEP_PM_POWER_ON | RB_FBSLEEP_PM_DEVICE_USABLE;
    }
    if (idx == 1u) {
        return RB_FBSLEEP_PM_POWER_ON;
    }
    return 0ul;
}

/* initialPowerStateForDomainState and maxCapabilityForDomainState, AMD's
 * mapping: the domain is powered -> on; otherwise -> off. */
static inline unsigned long rb_fbsleep_pm_domain_state(unsigned long domain)
{
    return (domain & RB_FBSLEEP_PM_POWER_ON) != 0ul
               ? (unsigned long)RB_FBSLEEP_PM_ON_STATE
               : (unsigned long)RB_FBSLEEP_PM_OFF_STATE;
}

#endif /* RB_FBSLEEP_H */
