/* SPDX-License-Identifier: MIT */
/* rb_vblsrc.h - where the frame clock's initial period comes from (issue #8).
 *
 * THE DEFECT. RBAMDFramebuffer's VBL thread_call takes its period from
 * `vblPeriodNs`, and `vblRetune()` - the only thing that ever changes it - is
 * called from exactly one place, `modeApply()`. So until the user switches
 * display mode, the period is whatever `start()` put there, and that was
 * `kVBLPeriodNsFast`: a constant derived from this chassis' measured 143.83 Hz
 * panel. On #8's 2880x1800 90 Hz OLED the frame clock therefore ticked at
 * 144 Hz from boot, on a 90 Hz raster, with no boot-arg able to correct it on
 * the framebuffer side. The reporter worked around it with a local patch plus
 * `rbgpuvblhz=89871` for the plugin's half.
 *
 * This is the same defect as issues #4 and #5 - a number measured on the
 * reference board standing in for one that has to be derived per machine - and
 * it gets the same answer.
 *
 * WHY IT IS OPT-IN. The derivation needs a refresh measurement, and the only
 * one available at `start()` is `measureMhz()`: 16 frames latched on a
 * FRAME_COUNT edge, ~111 ms at 144 Hz, ~178 ms at 90 Hz, bounded at 1.2 s of
 * `IODelay` - a busy-wait in `start()`. On a machine whose panel this constant
 * already describes, that spin buys nothing, so `-rbgpufbnative` is the user's
 * statement that it does not describe theirs. When `-rbgpufbmodes` is armed
 * the mode list's native entry is already a period derived from the same
 * raster, and reusing it costs no second spin.
 *
 * WHAT THIS FILE IS FOR. One conversion, so the two routes into `vblPeriodNs`
 * cannot disagree about the arithmetic, and the hosttest decides it rather
 * than a boot. The SOURCE is published alongside, because a period that fell
 * back to the constant and a period that was derived are indistinguishable
 * from the number alone - and "it is derived now" is exactly the claim a
 * reader of #8 would otherwise have to take on trust (rule 14).
 */
#ifndef RB_VBLSRC_H
#define RB_VBLSRC_H

#include <stdint.h>

/* Which route produced the period in force. Ordered so that 0 is the
 * pre-existing behaviour: a boot that published 0 is a boot where nothing
 * about this changed. */
#define RB_VBLSRC_CONST        0u  /* the constant - not armed, or fell back */
#define RB_VBLSRC_MODELIST     1u  /* reused the mode list's native entry    */
#define RB_VBLSRC_MEASURED     2u  /* measured here, at start()              */
#define RB_VBLSRC_MEAS_FAILED  3u  /* measureMhz returned 0; safe rate stands */
#define RB_VBLSRC_NO_MAP       4u  /* no BAR5 map, so nothing to measure     */
#define RB_VBLSRC_FALLBACK     5u  /* 3bnd-dq: refused; the SAFE 60 Hz stands */
#define RB_VBLSRC_DTO          6u  /* 3bnd-dq: DP DTO PHASE confirmed by the
                                    * measurement, rate = PHASE / (H*V)      */

/* 3bnd-dq: THE FALLBACK RATE. Used only when the live raster cannot say what
 * the panel does. 60 Hz is the one rate every DP panel is required to accept,
 * and a frame clock that is SLOWER than the panel can only under-drive the
 * compositor; one that is faster than the panel is the failure a wrong
 * constant produced on other boards (#4, #5, #8). Published with its source
 * and refusal code, never silently. */
#define RB_VBLSRC_SAFE_MHZ  60000u

/* ---- 3bnd-dq: the native refresh, derived from the live raster ----------
 *
 * The inputs are the OTG0 totals (live, from the register file) and the two
 * independent readings of the rate the chip gives: the FRAME_COUNT sampler
 * (`mhz_meas`, 0 = not taken) and the DP DTO PHASE[0] pixel clock in Hz
 * (`phase_hz`, 0 = not confirmed by the caller). The PHASE register is the
 * pixel clock itself, so when it is usable the rate is PHASE / (H_TOTAL *
 * V_TOTAL) exactly; the measurement is the check on it. Neither input is a
 * constant.
 *
 * A refusal is a CODE and never a substituted rate (rule 14). The caller
 * publishes the code and then uses RB_VBLSRC_SAFE_MHZ. The codes are numbered
 * 50..54 so no published refusal in this kext can read as another feature's. */
#define RB_REFRESH_OK            0u   /* rate decided; *mhz_out is set        */
#define RB_REFRESH_DISARMED     50u   /* -rbgpunofbnative: no derivation      */
#define RB_REFRESH_NO_RASTER    51u   /* a total is zero or outside the field */
#define RB_REFRESH_NO_SOURCE    52u   /* neither the sampler nor the DTO gave
                                       * a usable number                      */
#define RB_REFRESH_DISAGREE     53u   /* DTO and sampler differ by > 1 %      */
#define RB_REFRESH_IMPLAUSIBLE  54u   /* the decided rate is outside 24..240 Hz */

#define RB_REFRESH_TOTAL_MIN    64u   /* below this the raster is not a panel */
#define RB_REFRESH_TOTAL_MAX  0x7fffu /* the 15-bit field                     */
#define RB_REFRESH_MHZ_MIN   24000u   /* 24 Hz                                */
#define RB_REFRESH_MHZ_MAX  240000u   /* 240 Hz: above anything this kext has
                                       * ever been offered for a panel        */
#define RB_REFRESH_TOL_PPT      10u   /* 1 % between the two readings. The DP
                                       * spread-spectrum is 0.5 %, so 1 % is
                                       * drift; anything larger is a different
                                       * register, which is the failure to
                                       * catch (2EF's base check uses 0.5 %
                                       * against the same arithmetic). */

static inline int rb_refresh_plausible(uint32_t mhz) {
    return mhz >= RB_REFRESH_MHZ_MIN && mhz <= RB_REFRESH_MHZ_MAX;
}

/* clk * 1000 / (H * V), rounded to nearest: millihertz. 0 on a missing input. */
static inline uint32_t rb_refresh_from_clk(uint32_t clk_hz, uint32_t htotal,
                                           uint32_t vtotal) {
    uint64_t den = (uint64_t)htotal * (uint64_t)vtotal;
    uint64_t mhz;
    if (clk_hz == 0u || den == 0u) { return 0u; }
    mhz = ((uint64_t)clk_hz * 1000u + den / 2u) / den;
    return mhz > 0xffffffffull ? 0u : (uint32_t)mhz;
}

static inline uint32_t rb_refresh_decide(uint32_t htotal, uint32_t vtotal,
                                         uint32_t mhz_meas, uint32_t phase_hz,
                                         uint32_t *mhz_out) {
    uint32_t from_clk, d;

    if (mhz_out) { *mhz_out = 0u; }
    if (htotal < RB_REFRESH_TOTAL_MIN || htotal > RB_REFRESH_TOTAL_MAX ||
        vtotal < RB_REFRESH_TOTAL_MIN || vtotal > RB_REFRESH_TOTAL_MAX) {
        return RB_REFRESH_NO_RASTER;
    }
    from_clk = phase_hz ? rb_refresh_from_clk(phase_hz, htotal, vtotal) : 0u;
    if (phase_hz && !rb_refresh_plausible(from_clk)) {
        return RB_REFRESH_IMPLAUSIBLE;
    }
    if (mhz_meas && !rb_refresh_plausible(mhz_meas)) {
        return RB_REFRESH_IMPLAUSIBLE;
    }
    if (from_clk && mhz_meas) {
        d = from_clk > mhz_meas ? from_clk - mhz_meas : mhz_meas - from_clk;
        if ((uint64_t)d * 1000u > (uint64_t)mhz_meas * RB_REFRESH_TOL_PPT) {
            return RB_REFRESH_DISAGREE;
        }
        if (mhz_out) { *mhz_out = from_clk; }
        return RB_REFRESH_OK;
    }
    if (from_clk) {
        if (mhz_out) { *mhz_out = from_clk; }
        return RB_REFRESH_OK;
    }
    if (mhz_meas) {
        if (mhz_out) { *mhz_out = mhz_meas; }
        return RB_REFRESH_OK;
    }
    return RB_REFRESH_NO_SOURCE;
}

/* The bound `measureMhz` itself refuses outside, restated here because this
 * function is also reached with values from a boot-arg and from a mode list,
 * neither of which went through that check. 20 Hz to 400 Hz, the same window
 * the plugin's `rbgpuvblhz` parse has used since 2ou - one bound, two
 * consumers, rather than two bounds that can drift apart. */
#define RB_VBLSRC_MHZ_MIN   20000u
#define RB_VBLSRC_MHZ_MAX  400000u

/* millihertz -> nanoseconds per frame. Returns 0 - never a fallback value -
 * when the input is outside the bound, so the caller has to decide what to do
 * about it and cannot mistake a refusal for a measurement (rule 14).
 *
 * Rounded to nearest rather than truncated: at 143.833 Hz the exact period is
 * 6 952 992 ns and truncation loses 0.6 ns per frame, which is nothing per
 * frame and ~0.3 ms per hour of accumulated phase against a clock whose
 * cadence 2xe established is load-bearing. The +half-divisor form is exact in
 * 64-bit for every input in range (the largest numerator is ~1e18, well under
 * 2^63). */
static inline uint64_t rb_vblsrc_period_ns(uint32_t mhz) {
    if (mhz < RB_VBLSRC_MHZ_MIN || mhz > RB_VBLSRC_MHZ_MAX) { return 0u; }
    return (1000000000000ull + (uint64_t)mhz / 2u) / (uint64_t)mhz;
}

/* The inverse, for reading a published period back as a refresh. Same bound,
 * applied to the OUTPUT, so a round trip that lands outside the window is a 0
 * rather than a number that looks plausible. */
static inline uint32_t rb_vblsrc_mhz_from_ns(uint64_t ns) {
    uint64_t mhz;
    if (ns == 0u) { return 0u; }
    mhz = (1000000000000ull + ns / 2u) / ns;
    if (mhz < RB_VBLSRC_MHZ_MIN || mhz > RB_VBLSRC_MHZ_MAX) { return 0u; }
    return (uint32_t)mhz;
}

/* Did this boot actually derive the period, as opposed to publishing a source
 * code and then using the constant anyway? Both terms are needed: a source of
 * MEASURED with a zero period is the failure 309's break-it sweep would call a
 * conjunction with a term carrying no information, and it has a code of its
 * own precisely so it cannot read as a success. */
static inline int rb_vblsrc_derived(uint32_t src, uint64_t periodNs) {
    return periodNs != 0u &&
           (src == RB_VBLSRC_MODELIST || src == RB_VBLSRC_MEASURED ||
            src == RB_VBLSRC_DTO);
}

#endif /* RB_VBLSRC_H */
