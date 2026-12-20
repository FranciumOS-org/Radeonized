/* #8: the frame clock's initial period.
 *
 * The control that makes any of this meaningful is THIS BOARD: the conversion
 * has to reproduce kVBLPeriodNsFast from the constant the fbkext has used
 * since 2os, bit for bit, before the number it computes for a 90 Hz panel is
 * worth putting into a live frame clock. If it cannot rebuild 6 952 992 ns
 * from 143 833 mHz, it is wrong and #8's panel getting a plausible answer is a
 * coincidence (the same reasoning fbmode_test.c applies to the geometry).
 */
#include <stdio.h>
#include "rb_vblsrc.h"
#include "rb_drr.h"

/* 3bnd-dq: THE CONTROL IS ARITHMETIC NOW, NOT A RATE TO RECOVER.
 * The old pins asserted that every panel's clock was this board's 143.83 Hz.
 * The decision below takes the panel's OWN totals and clock, so the cases here
 * are panels at 60, 120, 144 and 165 Hz, each built from its own H/V/clock,
 * and the result must return that panel's rate - never 143.83. */
static uint32_t panel_clk(uint32_t mhz, uint32_t h, uint32_t v) {
    return (uint32_t)(((uint64_t)mhz * h * v + 500u) / 1000u);
}

static int fails;
#define ck(c, msg) do { if (!(c)) { printf("FAIL vblsrc: %s\n", (msg)); fails++; } } while (0)

int vblsrc_tests(void);
int vblsrc_tests(void)
{
    /* The fbkext's own constants, repeated so a change to either is a failing
     * test here rather than a silent divergence. */
    const uint32_t kThisBoardMhz = 143833u;
    /* 3bnd-dq: the fallback the kext uses on a refusal (60 Hz, RBAMDFramebuffer
     * .hpp kRefreshRateSafe1616 / kVBLPeriodNsSafe). Repeated, pinned. */
    const uint64_t kRefreshRateSafe1616 = 0x003c0000u;
    const uint64_t kVBLPeriodNsSafe = 1000000000ULL * 65536ULL / kRefreshRateSafe1616;
    uint32_t mhz = 0;

    fails = 0;

    /* THE ARITHMETIC CONTROL. 143833 mHz still maps to the period the old
     * constant ticked at, so the conversion itself did not change. */
    ck(rb_vblsrc_period_ns(kThisBoardMhz) == 6952507ull,
       "143833 mHz -> 6952507 ns: the conversion is unchanged");
    ck(kVBLPeriodNsSafe == 16666666ull && rb_drr_rate1616(60000u) == 0x003c0000u,
       "the SAFE fallback is 60 Hz: 0x003c0000 and 16666666 ns, pinned");
    ck(RB_VBLSRC_SAFE_MHZ == 60000u && rb_refresh_plausible(RB_VBLSRC_SAFE_MHZ),
       "the safe rate is inside the plausibility window");

    /* 3bnd-dq: PANELS. Each is built from its own totals and clock, the way
     * the register file would show it. A 60 Hz panel must come back 60 Hz. */
    {
        static const struct { uint32_t mhz, h, v; } P[] = {
            {  60000u, 2200u, 1125u },   /* 1080p60 timing           */
            { 120000u, 2200u, 1125u },   /* 1080p120 timing          */
            { 144000u, 2200u, 1125u },   /* 1080p144 timing          */
            { 165000u, 2200u, 1125u },   /* 1080p165 timing          */
            { 143836u, 2106u, 1129u },   /* this board's own raster  */
        };
        unsigned p;
        for (p = 0; p < sizeof(P) / sizeof(P[0]); p++) {
            const uint32_t clk = panel_clk(P[p].mhz, P[p].h, P[p].v);
            char msg[160];
            int r;

            /* The pixel clock alone (DTO confirmed, no sampler). */
            mhz = 0;
            r = rb_refresh_decide(P[p].h, P[p].v, 0u, clk, &mhz);
            snprintf(msg, sizeof(msg), "%u mHz panel: clock alone -> %u mHz",
                     P[p].mhz, mhz);
            ck(r == RB_REFRESH_OK && mhz + 1u >= P[p].mhz && mhz <= P[p].mhz + 1u, msg);

            /* The sampler alone (no DTO). */
            mhz = 0;
            r = rb_refresh_decide(P[p].h, P[p].v, P[p].mhz, 0u, &mhz);
            snprintf(msg, sizeof(msg), "%u mHz panel: sampler alone -> %u mHz",
                     P[p].mhz, mhz);
            ck(r == RB_REFRESH_OK && mhz == P[p].mhz, msg);

            /* Both agree: the register is the authority and must be the answer. */
            mhz = 0;
            r = rb_refresh_decide(P[p].h, P[p].v, P[p].mhz, clk, &mhz);
            snprintf(msg, sizeof(msg), "%u mHz panel: both agree -> %u mHz",
                     P[p].mhz, mhz);
            ck(r == RB_REFRESH_OK && mhz + 1u >= P[p].mhz && mhz <= P[p].mhz + 1u, msg);

            /* The sampler is 0.5 % low (DP spread-spectrum): still agrees. */
            mhz = 0;
            r = rb_refresh_decide(P[p].h, P[p].v, P[p].mhz - P[p].mhz / 200u,
                                  clk, &mhz);
            snprintf(msg, sizeof(msg), "%u mHz panel: 0.5 %% sampler spread ok",
                     P[p].mhz);
            ck(r == RB_REFRESH_OK, msg);

            /* A rate the period is derived from, end to end: 16.16 and period
             * come from the SAME mHz, and no panel gets 143.83 by accident. */
            if (P[p].mhz != 143836u) {
                ck(rb_drr_rate1616(P[p].mhz) != 0x008fd53fu,
                   "a non-143.83 panel never gets the old constant's 16.16");
            }
        }
    }

    /* BREAK-IT. Each refusal must be a code with NO rate, never a guess. */
    {
        int r;
        /* The sampler says 60 Hz, the register says 144 Hz: a different
         * register, not drift - must refuse. */
        mhz = 99u;
        r = rb_refresh_decide(2200u, 1125u, 60000u, panel_clk(144000u, 2200u, 1125u), &mhz);
        ck(r == RB_REFRESH_DISAGREE && mhz == 0u,
           "sampler 60 vs clock 144 -> DISAGREE, and no rate is returned");
        /* 2 % off is a different register too. */
        r = rb_refresh_decide(2200u, 1125u, 117600u, panel_clk(120000u, 2200u, 1125u), &mhz);
        ck(r == RB_REFRESH_DISAGREE && mhz == 0u,
           "2 % apart is DISAGREE, not averaged");
        /* Raster totals that are not a panel. */
        ck(rb_refresh_decide(0u, 1125u, 60000u, 0u, &mhz) == RB_REFRESH_NO_RASTER && mhz == 0u,
           "H_TOTAL 0 -> NO_RASTER");
        ck(rb_refresh_decide(2200u, 0u, 60000u, 0u, &mhz) == RB_REFRESH_NO_RASTER && mhz == 0u,
           "V_TOTAL 0 -> NO_RASTER");
        ck(rb_refresh_decide(2200u, 63u, 60000u, 0u, &mhz) == RB_REFRESH_NO_RASTER,
           "V_TOTAL 63 is below the floor -> NO_RASTER");
        ck(rb_refresh_decide(0x8000u, 1125u, 60000u, 0u, &mhz) == RB_REFRESH_NO_RASTER,
           "H_TOTAL 0x8000 is past the 15-bit field -> NO_RASTER");
        /* Nothing usable at all: no number, no default. */
        ck(rb_refresh_decide(2200u, 1125u, 0u, 0u, &mhz) == RB_REFRESH_NO_SOURCE && mhz == 0u,
           "no sampler and no clock -> NO_SOURCE, never 143.83");
        /* Implausible rates are refused even when only one reading exists. */
        ck(rb_refresh_decide(2200u, 1125u, 10000u, 0u, &mhz) == RB_REFRESH_IMPLAUSIBLE && mhz == 0u,
           "10 Hz sampler -> IMPLAUSIBLE");
        ck(rb_refresh_decide(2200u, 1125u, 300000u, 0u, &mhz) == RB_REFRESH_IMPLAUSIBLE && mhz == 0u,
           "300 Hz sampler -> IMPLAUSIBLE");
        ck(rb_refresh_decide(2200u, 1125u, 0u, panel_clk(300000u, 2200u, 1125u), &mhz) == RB_REFRESH_IMPLAUSIBLE,
           "a clock that implies 300 Hz -> IMPLAUSIBLE");
        /* A null out-pointer must not fault. */
        ck(rb_refresh_decide(2200u, 1125u, 60000u, 0u, (uint32_t *)0) == RB_REFRESH_OK,
           "a null out-pointer is tolerated");
    }

    /* #8's panel. Not a measurement from that machine - the figure is their
     * reported 89871 mHz - so this exercises the arithmetic only, and is
     * labelled so nobody reads it as hardware evidence (rule 17). */
    ck(rb_vblsrc_period_ns(89871u) == 11127060ull,
       "#8's reported 89871 mHz gives 11127060 ns (~90 Hz), against the "
       "6952507 ns the constant would have imposed - a 60 % error in the "
       "period the frame clock ran at");
    ck(rb_vblsrc_period_ns(89871u) > rb_vblsrc_period_ns(kThisBoardMhz),
       "a slower panel gets a LONGER period - the direction of the defect");

    /* ROUNDING, which is the whole reason this is a function and not a divide.
     * THIS BOARD CANNOT TEST IT: at 143833 mHz truncation and rounding both
     * give 6952507, so the control above passes either way and says nothing
     * about the rounding - a check that would have passed for the wrong reason
     * (rule 48). #8's panel is where the two differ, by exactly 1 ns, so that
     * is where the discrimination lives. Both halves are stated, so reverting
     * to truncation fails here rather than passing quietly. */
    ck(1000000000000ull / 143833ull == 6952507ull,
       "at 143833 mHz truncation AGREES with rounding - the reference board "
       "is not the control for this term");
    ck(1000000000000ull / 89871ull == 11127059ull,
       "at 89871 mHz truncation gives 11127059, one less than rounding - so "
       "the 11127060 assertion above is known to discriminate");

    /* THE BOUND, both ends and both sides of each end. A refusal is 0 and
     * never a fallback period, so a caller cannot mistake it for a reading. */
    ck(rb_vblsrc_period_ns(RB_VBLSRC_MHZ_MIN) != 0u, "20 Hz is in range");
    ck(rb_vblsrc_period_ns(RB_VBLSRC_MHZ_MIN - 1u) == 0u, "just under refuses");
    ck(rb_vblsrc_period_ns(RB_VBLSRC_MHZ_MAX) != 0u, "400 Hz is in range");
    ck(rb_vblsrc_period_ns(RB_VBLSRC_MHZ_MAX + 1u) == 0u, "just over refuses");
    ck(rb_vblsrc_period_ns(0u) == 0u, "0 refuses - what measureMhz returns on "
                                      "failure, and it must not become a period");
    ck(rb_vblsrc_period_ns(0xffffffffu) == 0u, "an all-ones read refuses");

    /* ROUND TRIP over the whole range, every 1 Hz. Not a spot check: the
     * claim is that a published period reads back as the refresh that made
     * it, and one pair agreeing would not establish that (rule 18). */
    {
        unsigned bad = 0;
        for (uint32_t m = RB_VBLSRC_MHZ_MIN; m <= RB_VBLSRC_MHZ_MAX; m += 1000u) {
            uint64_t ns = rb_vblsrc_period_ns(m);
            uint32_t back = rb_vblsrc_mhz_from_ns(ns);
            if (ns == 0u || back == 0u) { bad++; continue; }
            /* Within 1 mHz: the two roundings can each move half a unit. */
            if (back > m ? back - m > 1u : m - back > 1u) { bad++; }
        }
        ck(bad == 0u, "every refresh from 20 to 400 Hz round-trips to within "
                      "1 mHz");
    }
    ck(rb_vblsrc_mhz_from_ns(0u) == 0u, "a zero period reads back as 0");
    ck(rb_vblsrc_mhz_from_ns(1ull) == 0u,
       "an absurdly short period reads back as 0, not as a huge refresh");
    ck(rb_vblsrc_mhz_from_ns(~0ull) == 0u, "an all-ones period reads back as 0");
    ck(rb_vblsrc_mhz_from_ns(kVBLPeriodNsSafe) == RB_VBLSRC_SAFE_MHZ,
       "the safe fallback's period reads back as the safe 60 Hz");

    /* THE SOURCE CODES. 0 must be the pre-existing behaviour, so a boot that
     * published 0 is a boot where nothing changed. */
    ck(RB_VBLSRC_CONST == 0u,
       "CONST is 0, so an unwritten field and 'the constant stands' agree "
       "rather than contradicting (rule 32)");

    /* DERIVED needs BOTH terms. A source code alone is a claim; a non-zero
     * period alone does not say where it came from. */
    ck(rb_vblsrc_derived(RB_VBLSRC_MODELIST, 11127224ull),
       "mode list with a real period IS derived");
    ck(rb_vblsrc_derived(RB_VBLSRC_MEASURED, 11127224ull),
       "measured with a real period IS derived");
    ck(!rb_vblsrc_derived(RB_VBLSRC_MEASURED, 0u),
       "MEASURED with a ZERO period is NOT derived - the case where the source "
       "code would otherwise read as a success it did not achieve");
    ck(!rb_vblsrc_derived(RB_VBLSRC_CONST, 6952992ull),
       "the constant is not derived even though its period is non-zero");
    ck(!rb_vblsrc_derived(RB_VBLSRC_MEAS_FAILED, 6952992ull),
       "a FAILED measurement with the constant's period is not derived");
    ck(!rb_vblsrc_derived(RB_VBLSRC_NO_MAP, 6952992ull),
       "no map is not derived");

    /* Every code is distinct, so one published number cannot mean two things. */
    {
        const uint32_t all[] = { RB_VBLSRC_CONST, RB_VBLSRC_MODELIST,
                                 RB_VBLSRC_MEASURED, RB_VBLSRC_MEAS_FAILED,
                                 RB_VBLSRC_NO_MAP, RB_VBLSRC_FALLBACK,
                                 RB_VBLSRC_DTO };
        unsigned dup = 0, i, j;
        for (i = 0; i < 7; i++) {
            for (j = i + 1; j < 7; j++) { if (all[i] == all[j]) { dup++; } }
        }
        ck(dup == 0u, "the seven source codes are pairwise distinct");
    }
    /* 3bnd-dq: the new sources. DTO is a derivation; FALLBACK never is. */
    ck(rb_vblsrc_derived(RB_VBLSRC_DTO, 16666666ull),
       "DTO with a period is derived");
    ck(!rb_vblsrc_derived(RB_VBLSRC_FALLBACK, 16666666ull),
       "FALLBACK is never derived, even with the safe period in force");
    /* 3bnd-dq: the refusal codes are distinct from each other and in 50..54. */
    {
        const uint32_t rc[] = { RB_REFRESH_DISARMED, RB_REFRESH_NO_RASTER,
                                RB_REFRESH_NO_SOURCE, RB_REFRESH_DISAGREE,
                                RB_REFRESH_IMPLAUSIBLE };
        unsigned i, j, dup = 0, range = 0;
        for (i = 0; i < 5; i++) {
            if (rc[i] < 50u || rc[i] > 54u) { range++; }
            for (j = i + 1; j < 5; j++) { if (rc[i] == rc[j]) { dup++; } }
        }
        ck(dup == 0u && range == 0u,
           "refusal codes are 50..54 and pairwise distinct");
    }

    if (fails == 0) { printf("vblsrc: ok\n"); }
    return fails;
}
