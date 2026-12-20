/* SPDX-License-Identifier: MIT */
#include "rb_fbsleep.h"
#include "rb_backlight.h"
#include <stdio.h>
#include <string.h>

/* 3bnd-eb: the panel's backlight follows display power. Every decision the
 * kext makes is in rb_fbsleep.h, so it is run here first, on the host, the
 * same contract as backlight_test.c.
 *
 * The anchor is the register pair measured on this machine in 2os (boot 133):
 * BL_PWM_PERIOD_CNTL 0x000c0fa0 and BL_PWM_CNTL 0xc00056ea (lit at 34.8 %).
 * Every count below is derived from those, by hand, in the comments. */

#define PERIOD_MEASURED  0x000c0fa0u   /* period 4000, bitcnt 12 */
#define CNTL_MEASURED    0xc00056eau   /* PWM_EN set, active count 22250 */

#define EV_OFF  RB_FBSLEEP_EV_OFF
#define EV_ON   RB_FBSLEEP_EV_ON
#define EV_UNK  RB_FBSLEEP_EV_UNKNOWN
#define ACT_NONE    RB_FBSLEEP_ACT_NONE
#define ACT_DARKEN  RB_FBSLEEP_ACT_DARKEN
#define ACT_LIGHTEN RB_FBSLEEP_ACT_LIGHTEN

/* One step of the state machine as the kext runs it: step, then commit with
 * the write's outcome. Returns the action taken. */
static int run_event(struct rb_fbsleep_state *s, int ev, int write_ok)
{
    const int act = rb_fbsleep_step(s, ev);
    rb_fbsleep_commit(s, act, act == ACT_NONE ? 0 : write_ok);
    return act;
}

int fbsleep_tests(void)
{
    int bad = 0;
#define A(x) do { if (!(x)) { printf("  FAIL FBSL:%d: %s\n", __LINE__, #x); bad++; } } while (0)

    /* --- 1: the decoders. kIOPowerAttribute: 0 is the sleep state, anything
     * else is lit. kConnectionPower: usable is lit, usable clear with state 0
     * is dark, and any other clear-usable value is unknown. The constants are
     * re-derived here from the header masks, not restated from the macro that
     * wrote them. */
    A(RB_FBSLEEP_USABLE == 0x80000000u);
    A(RB_FBSLEEP_STATE_MASK == 0x0000ffffu);
    A(rb_fbsleep_decode_power(0) == EV_OFF);
    A(rb_fbsleep_decode_power(1) == EV_ON);
    A(rb_fbsleep_decode_power(2) == EV_ON);
    A(rb_fbsleep_decode_power(0x80000000ULL) == EV_ON);
    A(rb_fbsleep_decode_power(0x100000000ULL) == EV_ON);   /* high bits alone are lit */
    A(rb_fbsleep_decode_conn(0x80000000ULL) == EV_ON);     /* usable, state 0 */
    A(rb_fbsleep_decode_conn(0x80000003ULL) == EV_ON);     /* usable, state 3 */
    A(rb_fbsleep_decode_conn(0) == EV_OFF);                /* not usable, state 0 */
    A(rb_fbsleep_decode_conn(3) == EV_UNK);                /* not usable, state 3 */

    /* --- 2: the boot guard. An OFF before any ON never darkens the panel:
     * the first power call of a boot can be a 0 before the panel was ever
     * lit, and darkening then would be a dark boot by construction. */
    {
        struct rb_fbsleep_state s = { 0u, 0u };
        A(run_event(&s, EV_OFF, 1) == ACT_NONE);
        A(s.dark == 0u);
        A(s.seen_on == 0u);
        A(run_event(&s, EV_ON, 1) == ACT_NONE);   /* lit: nothing to restore */
        A(s.seen_on == 1u);
        A(s.dark == 0u);
    }

    /* --- 3: the cycle. OFF darkens once, a second OFF does nothing, ON
     * restores, and the dark flag moves only on a successful write. */
    {
        struct rb_fbsleep_state s = { 1u, 0u };
        A(run_event(&s, EV_OFF, 1) == ACT_DARKEN);
        A(s.dark == 1u);
        A(run_event(&s, EV_OFF, 1) == ACT_NONE);  /* already dark */
        A(s.dark == 1u);
        A(run_event(&s, EV_ON, 1) == ACT_LIGHTEN);
        A(s.dark == 0u);
        A(run_event(&s, EV_ON, 1) == ACT_NONE);   /* already lit */
        A(s.dark == 0u);
    }

    /* --- 4: a failed write does not move the flag. A failed darken leaves the
     * panel lit and is retried on the next OFF; a failed restore leaves it
     * dark and is retried on the next ON. Both are the fail-safe shape. */
    {
        struct rb_fbsleep_state s = { 1u, 0u };
        A(run_event(&s, EV_OFF, 0) == ACT_DARKEN);
        A(s.dark == 0u);                          /* darken failed: still lit */
        A(run_event(&s, EV_OFF, 1) == ACT_DARKEN);
        A(s.dark == 1u);
        A(run_event(&s, EV_ON, 0) == ACT_LIGHTEN);
        A(s.dark == 1u);                          /* restore failed: still dark */
        A(run_event(&s, EV_ON, 1) == ACT_LIGHTEN);
        A(s.dark == 0u);
    }

    /* --- 5: unknown transitions. While dark, anything that is not a clear OFF
     * restores (the panel must come back). While lit, an unknown changes
     * nothing (it must not darken). */
    {
        struct rb_fbsleep_state s = { 1u, 1u };
        A(run_event(&s, EV_UNK, 1) == ACT_LIGHTEN);
        A(s.dark == 0u);
        A(run_event(&s, EV_UNK, 1) == ACT_NONE);  /* lit: unknown is inert */
        A(s.dark == 0u);
        A(s.seen_on == 1u);                       /* unknown does not set seen_on */
    }

    /* --- 6: the restore count. A saved count above the floor comes back as
     * itself (the measured lit count 22250 = 0x56ea). A saved count of 0, or
     * one below the floor, comes back as the floor. Never 0. The floor count
     * for the measured period: 0x1400 * 4000 >> 12 = 5000, and bit 11 of the
     * product is clear, so there is no rounding carry. */
    {
        const uint32_t floor_count = rb_bl_count_from_level(RB_BL_LEVEL_FLOOR, PERIOD_MEASURED);
        A(floor_count == 5000u);
        A(rb_fbsleep_restore_count(0u, PERIOD_MEASURED) == 5000u);
        A(rb_fbsleep_restore_count(100u, PERIOD_MEASURED) == 5000u);
        A(rb_fbsleep_restore_count(22250u, PERIOD_MEASURED) == 22250u);
        A(rb_fbsleep_restore_count(0xffffffffu, PERIOD_MEASURED) == 0xffffu);
        A(rb_fbsleep_restore_count(22250u, PERIOD_MEASURED) != RB_FBSLEEP_OFF_COUNT);
    }

    /* --- 7: the OFF count is 0 and is never what a restore or a brightness
     * request produces, for any level, so the dark write is distinguishable
     * in the register history from every write the brightness path makes. */
    A(RB_FBSLEEP_OFF_COUNT == 0u);
    {
        uint32_t lv;
        int any_zero = 0;
        for (lv = 0; lv <= RB_BL_LEVEL_FULL; lv += 0x400u) {
            if (rb_fbsleep_count_for_level(lv, RB_BL_LEVEL_FLOOR, PERIOD_MEASURED) == 0u) {
                any_zero = 1;
            }
        }
        A(!any_zero);
    }

    /* --- 8: a brightness request while dark is saved as the level the user
     * asked for, clamped the way blSetLevel clamps it. Level 0 saves the floor,
     * so waking with the slider at zero is not a dark panel. The full scale
     * saves the full count. */
    A(rb_fbsleep_count_for_level(0u, RB_BL_LEVEL_FLOOR, PERIOD_MEASURED) == 5000u);
    /* Full scale: 0x10000 * 4000 >> 12 = 64000, which fits the 16-bit field. */
    A(rb_fbsleep_count_for_level(RB_BL_LEVEL_FULL, RB_BL_LEVEL_FLOOR, PERIOD_MEASURED) == 64000u);
    A(rb_fbsleep_count_for_level(0x8000u, RB_BL_LEVEL_FLOOR, PERIOD_MEASURED) ==
      rb_bl_count_from_level(0x8000u, PERIOD_MEASURED));
    /* The measured lit state is not dark (2os's 34.8 % is not a floor value). */
    A(rb_bl_can_control(CNTL_MEASURED, PERIOD_MEASURED) == 1);

    /* --- 9: sequences. A deterministic run of mixed events with mixed write
     * outcomes. Invariants, checked on every step:
     *   (a) dark is never set before an ON has been seen this boot;
     *   (b) after an ON or an unknown event whose write succeeded, dark is 0;
     *   (c) after an OFF event whose darken succeeded, dark is 1. */
    {
        struct rb_fbsleep_state s = { 0u, 0u };
        uint32_t x = 0x2545f491u;
        int steps, bad_seq = 0;
        for (steps = 0; steps < 4000; steps++) {
            int ev, ok, act;
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            ev = (int)((x >> 3) % 3u);       /* 0 unknown, 1 off, 2 on */
            if (ev == 0) { ev = EV_UNK; } else if (ev == 1) { ev = EV_OFF; } else { ev = EV_ON; }
            ok = ((x >> 9) % 5u) != 0u;      /* about one write in five fails */
            act = run_event(&s, ev, ok);
            if (s.dark && !s.seen_on) { bad_seq++; }
            if ((ev == EV_ON || ev == EV_UNK) && ok && act != ACT_NONE && s.dark) { bad_seq++; }
            if (ev == EV_OFF && act == ACT_DARKEN && ok && !s.dark) { bad_seq++; }
        }
        A(bad_seq == 0);
    }

    /* --- 10 (3bnd-eb-2): the power driver. The table is 3 states, 0 off, 1 dim,
     * 2 on. Off advertises nothing, on is powered and usable, and the domain
     * mapping is AMD's: powered domain -> on, otherwise off. The decoder and
     * the table must agree on which state is lit, or the sleep path and the PM
     * tree would disagree about what "off" means. */
    A(RB_FBSLEEP_PM_STATES == 3u);
    A(RB_FBSLEEP_PM_OFF_STATE == 0u);
    A(RB_FBSLEEP_PM_ON_STATE == 2u);
    A(RB_FBSLEEP_PM_POWER_ON == 0x2ul);          /* kIOPMPowerOn, IOPM.h:102 */
    A(RB_FBSLEEP_PM_DEVICE_USABLE == 0x8000ul);  /* kIOPMDeviceUsable, IOPM.h:103 */
    A(rb_fbsleep_pm_capability(0) == 0ul);
    A((rb_fbsleep_pm_capability(1) & RB_FBSLEEP_PM_POWER_ON) != 0ul);
    A((rb_fbsleep_pm_capability(2) & RB_FBSLEEP_PM_POWER_ON) != 0ul);
    A((rb_fbsleep_pm_capability(2) & RB_FBSLEEP_PM_DEVICE_USABLE) != 0ul);
    A((rb_fbsleep_pm_capability(0) & RB_FBSLEEP_PM_DEVICE_USABLE) == 0ul);
    A(rb_fbsleep_pm_domain_state(0ul) == RB_FBSLEEP_PM_OFF_STATE);
    A(rb_fbsleep_pm_domain_state(0x1ul) == RB_FBSLEEP_PM_OFF_STATE);   /* not the power bit */
    A(rb_fbsleep_pm_domain_state(0x2ul) == RB_FBSLEEP_PM_ON_STATE);
    A(rb_fbsleep_pm_domain_state(0x3ul) == RB_FBSLEEP_PM_ON_STATE);
    A(rb_fbsleep_pm_domain_state(0x8002ul) == RB_FBSLEEP_PM_ON_STATE);
    /* The tie: the state the PM tree requests when the domain is on is the one
     * that decodes as lit, and the off state decodes as off. */
    A(rb_fbsleep_decode_power(RB_FBSLEEP_PM_ON_STATE) == RB_FBSLEEP_EV_ON);
    A(rb_fbsleep_decode_power(RB_FBSLEEP_PM_OFF_STATE) == RB_FBSLEEP_EV_OFF);

#undef A
    printf("fbsleep: decoders, boot guard, cycle, failed writes, unknown transitions, "
           "restore count, OFF count, saved brightness, sequences, power-driver table and domain mapping%s\n",
           bad ? " FAILED" : ": passed");
    return bad;
}
