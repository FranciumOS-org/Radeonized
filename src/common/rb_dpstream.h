/* SPDX-License-Identifier: MIT */
/* rb_dpstream.h - 3bnd-dt: -rbgpupipe1, the DIG2 stream restart (step 5 of tools/pipe1_up.sh).
 *
 * Pure logic. The kext (kern_start.cpp, rbgpu_dps_step, refresh thread only) reads the three
 * DIG2 words, asks this file for a verdict, and makes only the writes rb_dps_dw_ok accepts.
 * tools/hosttest/dpstream_test.c runs every function here on the host.
 *
 * WHAT IT REPLACES. tools/dpstream_try.sh, run by hand on boot 750: the external showed its
 * desktop green until
 *     DP2_DP_PIXEL_FORMAT      0x1000002 -> 0x01000000
 *     DP2_DP_MSA_COLORIMETRY   0x3c000000 -> 0x20000000
 *     DP2_DP_MSA_MISC          -> 0
 * were written inside a stream stop: VID_STREAM_CNTL 0x200, the three words, the steer FIFO
 * reset (STEER_FIFO 1, then 0), and VID_STREAM_CNTL 0x201. The plan below is that sequence, in
 * that order, with the script's delays (0.1 s after the stop, 0.05 s between the FIFO writes).
 *
 * WHEN IT RUNS. Only in stage 1 or 2 of rbgpu_pipe1_refresh, with the preflight OK (live self,
 * OTG1 on, measured mode). Every refresh reads the three words. The sequence runs only when one of
 * them differs from its target, so a sleep or modeset that resets them is re-applied the same way
 * the pipe-1 words are re-applied.
 *
 * RETRIES. A run is verified by reading the three words back after the restart. A verified run
 * clears the consecutive-failure count. RB_DPS_RETRY_MAX runs in a row that do not verify stop the
 * step for the rest of the boot (dps_capped), so a word that never holds cannot restart the stream
 * on every refresh. A readback whose unknown bits never match its target reaches that cap.
 *
 * WRITES. Only the five DIG2/DP2 dwords below, and each must also pass rb_dig2_allowed (the
 * generated table in rb_dig2_allow.h). DIG0 and DP0 are in no table here, so they are never written.
 * The step runs on the refresh thread only, never from a DAL hook (3bnd-af).
 *
 * DIAL. -rbgpunodpstream disarms at boot. The setProperties key RBGPUDpStream (0 off, 1 on) turns
 * the step off and on at runtime (rb_dps_dial; rule 37).
 */
#ifndef RB_DPSTREAM_H
#define RB_DPSTREAM_H

#include <stdint.h>

#include "rb_dalwrite.h"   /* rb_dig2_allowed: the generated DIG2 allowlist (rb_dig2_allow.h) */

/* Absolute dwords (BASE_IDX 2 base 0x34c0). Names from rb_dig2_allow.h. */
#define RB_DPS_PIXFMT_DW   0x57c9u   /* DP2_DP_PIXEL_FORMAT    */
#define RB_DPS_COLOR_DW    0x57cau   /* DP2_DP_MSA_COLORIMETRY */
#define RB_DPS_VID_DW      0x57ccu   /* DP2_DP_VID_STREAM_CNTL */
#define RB_DPS_FIFO_DW     0x57cdu   /* DP2_DP_STEER_FIFO      */
#define RB_DPS_MISC_DW     0x57ceu   /* DP2_DP_MSA_MISC        */

/* Targets: the dpstream_try.sh values (3bnd-bs, 3bnd-dt). */
#define RB_DPS_PIXFMT_VAL  0x01000000u
#define RB_DPS_COLOR_VAL   0x20000000u
#define RB_DPS_MISC_VAL    0u
#define RB_DPS_VID_OFF     0x200u    /* stream stopped */
#define RB_DPS_VID_ON      0x201u    /* stream running */
#define RB_DPS_FIFO_SET    1u
#define RB_DPS_FIFO_CLR    0u

#define RB_DPS_DLY_STOP_US 100000u   /* script: sleep 0.1 after the stop     */
#define RB_DPS_DLY_FIFO_US 50000u    /* script: sleep 0.05 between FIFO writes */
#define RB_DPS_RETRY_MAX   3u        /* consecutive runs that do not verify  */
#define RB_DPS_PLAN_N      9u        /* steps in rb_dps_plan (7 writes, 2 delays) */
#define RB_DPS_PLAN_MAX    12u

/* Mismatch mask bits (rb_dps_mask). RB_DPS_M_ABORT marks a run cut short by a refusal. */
#define RB_DPS_M_PIXFMT    0x1u
#define RB_DPS_M_COLOR     0x2u
#define RB_DPS_M_MISC      0x4u
#define RB_DPS_M_ABORT     0x8u

/* Verdicts from rb_dps_decide. RB_DPS_NONE is zero: nothing to do. */
enum rb_dps_act {
    RB_DPS_NONE   = 0,   /* all three words hold their targets            */
    RB_DPS_RUN    = 1,   /* a word differs and the retry cap is not used */
    RB_DPS_CAPPED = 2,   /* a word differs, but RB_DPS_RETRY_MAX runs failed */
    RB_DPS_OFF    = 3    /* disarmed by the dial                          */
};

enum rb_dps_kind { RB_DPS_K_WRITE = 0, RB_DPS_K_DELAY = 1 };

struct rb_dps_step {
    uint32_t kind;   /* RB_DPS_K_WRITE: dw, val.  RB_DPS_K_DELAY: val = microseconds */
    uint32_t dw;
    uint32_t val;
};

struct rb_dps_st {
    uint32_t calls;      /* refreshes that reached the step                 */
    uint32_t runs;       /* sequences run                                   */
    uint32_t ok;         /* runs whose readback verified                    */
    uint32_t fail;       /* runs whose readback did not verify, or aborted  */
    uint32_t consec;     /* consecutive failed runs (reset by a verified run) */
    uint32_t capped;     /* 1 once RB_DPS_RETRY_MAX runs failed in a row    */
    uint32_t writes;     /* accepted writes                                 */
    uint32_t refuse;     /* writes the policy refused (must stay 0)         */
    uint32_t mask;       /* mismatch mask after the last run                */
};

/* 1 when dw is one of the five words above AND the generated DIG2 allowlist passes it. */
static inline int rb_dps_dw_ok(uint32_t dw) {
    if (dw != RB_DPS_PIXFMT_DW && dw != RB_DPS_COLOR_DW && dw != RB_DPS_VID_DW &&
        dw != RB_DPS_FIFO_DW && dw != RB_DPS_MISC_DW)
        return 0;
    return rb_dig2_allowed(dw) ? 1 : 0;
}

/* Which of the three words differ from their targets. 0 means the stream is as the script left it. */
static inline uint32_t rb_dps_mask(uint32_t pixfmt, uint32_t color, uint32_t misc) {
    uint32_t m = 0u;
    if (pixfmt != RB_DPS_PIXFMT_VAL) m |= RB_DPS_M_PIXFMT;
    if (color != RB_DPS_COLOR_VAL)   m |= RB_DPS_M_COLOR;
    if (misc != RB_DPS_MISC_VAL)     m |= RB_DPS_M_MISC;
    return m;
}

/* What the refresh does with a mask. The dial beats everything; a clean mask does nothing; a
 * dirty mask runs the sequence unless RB_DPS_RETRY_MAX runs have failed in a row. */
static inline uint32_t rb_dps_decide(const struct rb_dps_st *st, uint32_t mask, uint32_t disarm) {
    if (disarm) return RB_DPS_OFF;
    if (mask == 0u) return RB_DPS_NONE;
    if (st->consec >= RB_DPS_RETRY_MAX) return RB_DPS_CAPPED;
    return RB_DPS_RUN;
}

/* Called after a run with the mask read back right after its restart. */
static inline void rb_dps_note(struct rb_dps_st *st, uint32_t mask_after) {
    st->runs++;
    st->mask = mask_after;
    if (mask_after == 0u) {
        st->ok++;
        st->consec = 0u;
    } else {
        st->fail++;
        st->consec++;
    }
    if (st->consec >= RB_DPS_RETRY_MAX)
        st->capped = 1u;
}

/* The sequence, in order: stop, delay, the three words, FIFO set, delay, FIFO clear, start.
 * Returns the step count (RB_DPS_PLAN_N), or 0 when the buffer is too small (nothing to run). */
static inline uint32_t rb_dps_plan(struct rb_dps_step *o, uint32_t cap) {
    uint32_t n = 0u;
    if (cap < RB_DPS_PLAN_N) return 0u;
#define RB_DPS_W(d, v) do { o[n].kind = RB_DPS_K_WRITE; o[n].dw = (d); o[n].val = (v); n++; } while (0)
#define RB_DPS_D(us)   do { o[n].kind = RB_DPS_K_DELAY; o[n].dw = 0u;  o[n].val = (us); n++; } while (0)
    RB_DPS_W(RB_DPS_VID_DW,   RB_DPS_VID_OFF);
    RB_DPS_D(RB_DPS_DLY_STOP_US);
    RB_DPS_W(RB_DPS_PIXFMT_DW, RB_DPS_PIXFMT_VAL);
    RB_DPS_W(RB_DPS_COLOR_DW,  RB_DPS_COLOR_VAL);
    RB_DPS_W(RB_DPS_MISC_DW,   RB_DPS_MISC_VAL);
    RB_DPS_W(RB_DPS_FIFO_DW,   RB_DPS_FIFO_SET);
    RB_DPS_D(RB_DPS_DLY_FIFO_US);
    RB_DPS_W(RB_DPS_FIFO_DW,   RB_DPS_FIFO_CLR);
    RB_DPS_W(RB_DPS_VID_DW,   RB_DPS_VID_ON);
#undef RB_DPS_W
#undef RB_DPS_D
    return n;
}

/* RBGPUDpStream dial: 0 disarms, 1 re-arms. Any other value is refused (returns 1, state kept). */
static inline uint32_t rb_dps_dial(uint32_t *disarm, uint32_t v) {
    if (v == 0u) { *disarm = 1u; return 0u; }
    if (v == 1u) { *disarm = 0u; return 0u; }
    return 1u;
}

#endif /* RB_DPSTREAM_H */
