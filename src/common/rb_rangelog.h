/* SPDX-License-Identifier: MIT */
/* rb_rangelog.h - 3bnd-eh: the validateTimingRange record (RBRangeLog), pure logic.
 *
 * WHAT IT RECORDS. AmdTimingUtilities::validateTimingRange (0xbf7119e, 25G342) is called once per
 * band from AMDRadeonX6000_AmdRadeonFramebuffer::validateDetailedTiming (0xbf9c2a6) at 0xbf9c674.
 * Its returned bool (al) is 0 at 0xbf9c67b, which jumps to the block at 0xbf9c538 that logs id
 * 0x14 and returns 0xe00002c7. That block is ALSO the target of the isTimingDownScaled path
 * (0xbf9c52f-0xbf9c536), so a failed range and a down-scaled rejection both end at c7 and this
 * record is what tells them apart: a failed-range offer appears here, a down-scale rejection
 * does not reach validateTimingRange at all.
 *
 * SIGNATURE, from the disassembly (rule 1, nm -m shows it defined):
 *   uint8_t validateTimingRange(const AmdDetailedTimingInformation *timing,   // rdi
 *                               const IODisplayTimingRangeV2 *range,          // rsi
 *                               uint32_t n);                                  // edx
 *   timing reads: u64 +0x28 pixel clock; u32 +0x40 active H; +0x44 +0x48 +0x4c; +0x50 active V;
 *                 +0x54 +0x58 (the last dword is bytes 0x58..0x5b, past the 0x58 mode-log prefix).
 *   range reads:  u64 +0x20 min pclk, u64 +0x28 max pclk (both scaled by n); u32 +0x60 byte
 *                 H granularity; +0x64 byte V granularity; bounds pairs (lo, hi): 0x70/0x74
 *                 (H), 0x78/0x7c, 0x80/0x84, 0x88/0x8c, 0x90/0x94 (V), 0x98/0x9c, 0xa0/0xa4.
 *   n: n==0 is read as 1 (cmp $1; adc $0). The caller's n is 1 or a ceil() of a ratio; the
 *   record keeps the value as passed.
 *   The caller passes rdi = the framebuffer's timing entry (fb+0x82b0+idx*0x190+0x20) and
 *   rsi = a range the display object filled into the caller's frame (vt+0x1c8, -0x258(%rbp)).
 *
 * THE HOOK (kern_start.cpp) calls the original first, stages one offer here under the leaf
 * lock with the ORIGINAL result, and returns rb_rangelog_lift(original, timing). Nothing in this
 * file allocates, logs or publishes.
 *
 * 3bnd-ej, THE LIFT. On this board validateTimingRange returns 0 for every 1920x1080 offer
 * (boot 759: the range's max pixel clock is 100 MHz x n, n == 1, and 1080p at 148.5, 198.5 and
 * 228 MHz is offered). rb_rangelog_lift turns that 0 into 1 for a 1080p timing with pclk <= 600 MHz
 * (3bnd-fl: the DAL's own stream validation then refuses what the link cannot carry) and nothing else. The record keeps the original 0, so the evidence still says what the
 * function returned.
 *
 * KEY. A record is one distinct offer: (active H, active V, pclk, ret, n). The first offer of a
 * key keeps the raw range and timing bytes; later offers of the same key add to count. A failing
 * 1920x1080 offer therefore keeps its own record even when the same mode passes at another n.
 */
#ifndef RB_RANGELOG_H
#define RB_RANGELOG_H

#include <stdint.h>

#define RB_RANGELOG_VER          1u
#define RB_RANGELOG_CAP          16u                  /* distinct offers kept */
#define RB_RANGELOG_TIMING_DW    (0x60u / 4u)         /* 24: timing prefix, 0x60 bytes (reads reach +0x5b) */
#define RB_RANGELOG_RANGE_BYTES  0x100u               /* range prefix read from the caller's frame */
#define RB_RANGELOG_RANGE_DW     (RB_RANGELOG_RANGE_BYTES / 4u)   /* 64 */
#define RB_RANGELOG_HDR_DW       8u
#define RB_RANGELOG_REC_HDR_DW   11u
#define RB_RANGELOG_REC_DW       (RB_RANGELOG_REC_HDR_DW + RB_RANGELOG_TIMING_DW + RB_RANGELOG_RANGE_DW)
#define RB_RANGELOG_BLOB_DW      (RB_RANGELOG_HDR_DW + RB_RANGELOG_CAP * RB_RANGELOG_REC_DW)
#define RB_RANGELOG_TGT_W        1920u
#define RB_RANGELOG_TGT_H        1080u
/* 3bnd-ht: 1440p under -rbgpu1440, up to 100 Hz with reduced blanking (410.7 MHz, CVT-RB).
 * 120 Hz (about 497 MHz) stays refused. The DAL still refuses what the link cannot carry. */
#define RB_RANGELOG_QHD_W        2560u
#define RB_RANGELOG_QHD_H        1440u
#define RB_RANGELOG_QHD_PCLK_MAX 420000000ull
#define RB_RANGELOG_PUB_BIT      14u                  /* rbgpu_pub_run mask bit (13 EXTFLIP) */

/* Offsets read from the disassembly (see the header comment). */
#define RB_RANGELOG_OFF_PCLK     0x28u
#define RB_RANGELOG_OFF_HACT     0x40u
#define RB_RANGELOG_OFF_VACT     0x50u

typedef struct {
    uint32_t hact, vact;
    uint32_t ret;                                     /* 0 or 1, as validateTimingRange returned */
    uint32_t n3;                                      /* the third argument, as passed */
    uint64_t pclk;
    uint32_t count;
    uint32_t seq_first, seq_last;                     /* offer ordinal (total) */
    uint32_t up_first, up_last;                       /* uptime ms, low 32 bits */
    uint32_t timing[RB_RANGELOG_TIMING_DW];           /* first offer's timing prefix */
    uint32_t range[RB_RANGELOG_RANGE_DW];             /* first offer's range prefix */
} rb_rangelog_rec_t;

typedef struct {
    uint32_t total;                                   /* every offer */
    uint32_t n;                                       /* distinct records kept */
    uint32_t dropped;                                 /* new keys refused: no room */
    uint32_t calls_1080;                              /* offers at 1920x1080 */
    uint32_t fail_1080;                               /* offers at 1920x1080 that returned 0 */
    rb_rangelog_rec_t rec[RB_RANGELOG_CAP];
} rb_rangelog_t;

static inline uint32_t rb_rangelog_dw(const uint32_t *raw, uint32_t off) {
    return raw[off / 4u];
}

static inline uint64_t rb_rangelog_pclk(const uint32_t *timing) {
    return (uint64_t)rb_rangelog_dw(timing, RB_RANGELOG_OFF_PCLK) |
           ((uint64_t)rb_rangelog_dw(timing, RB_RANGELOG_OFF_PCLK + 4u) << 32);
}

/* 3bnd-ej: the lift. Largest pixel clock lifted (inclusive), in Hz. */
#define RB_RANGELOG_LIFT_PCLK_MAX  600000000ull

/* Returns the value the hook hands back. orig is validateTimingRange's result as it returned.
 * Lifted (1) only when orig is 0, the timing is 1920x1080 and its pclk is <= the cap. Every other
 * case returns orig unchanged, including a result already 1. timing: the copied prefix. */
static inline uint8_t rb_rangelog_lift(uint8_t orig, const uint32_t *timing, uint32_t cfg1440)
{
    if (orig != 0u) return orig;
    if (timing == 0) return orig;
    const uint32_t hact = rb_rangelog_dw(timing, RB_RANGELOG_OFF_HACT);
    const uint32_t vact = rb_rangelog_dw(timing, RB_RANGELOG_OFF_VACT);
    if (hact == RB_RANGELOG_TGT_W && vact == RB_RANGELOG_TGT_H)
        return rb_rangelog_pclk(timing) > RB_RANGELOG_LIFT_PCLK_MAX ? orig : 1u;
    if (cfg1440 && hact == RB_RANGELOG_QHD_W && vact == RB_RANGELOG_QHD_H)
        return rb_rangelog_pclk(timing) > RB_RANGELOG_QHD_PCLK_MAX ? orig : 1u;
    return orig;
}

/* Stage one offer. timing and range are the raw prefixes (timing: RB_RANGELOG_TIMING_DW
 * dwords; range: RB_RANGELOG_RANGE_DW dwords, or NULL for zeros). Returns 1 when the offer is
 * recorded (new or merged), 0 when a new key found no room. */
static inline int rb_rangelog_offer(rb_rangelog_t *g, uint32_t ret, uint32_t n3,
                                    uint32_t up_ms, const uint32_t *timing,
                                    const uint32_t *range)
{
    uint32_t i, k;
    const uint32_t hact = rb_rangelog_dw(timing, RB_RANGELOG_OFF_HACT);
    const uint32_t vact = rb_rangelog_dw(timing, RB_RANGELOG_OFF_VACT);
    const uint64_t pclk = (uint64_t)rb_rangelog_dw(timing, RB_RANGELOG_OFF_PCLK) |
                          ((uint64_t)rb_rangelog_dw(timing, RB_RANGELOG_OFF_PCLK + 4u) << 32);
    rb_rangelog_rec_t *r;

    ret = ret ? 1u : 0u;
    g->total++;
    if (hact == RB_RANGELOG_TGT_W && vact == RB_RANGELOG_TGT_H) {
        g->calls_1080++;
        if (ret == 0u) g->fail_1080++;
    }
    for (i = 0u; i < g->n; i++) {
        r = &g->rec[i];
        if (r->hact == hact && r->vact == vact && r->pclk == pclk &&
            r->ret == ret && r->n3 == n3) {
            r->count++;
            r->seq_last = g->total;
            r->up_last = up_ms;
            return 1;
        }
    }
    if (g->n >= RB_RANGELOG_CAP) {
        g->dropped++;
        return 0;
    }
    r = &g->rec[g->n++];
    r->hact = hact;
    r->vact = vact;
    r->ret = ret;
    r->n3 = n3;
    r->pclk = pclk;
    r->count = 1u;
    r->seq_first = r->seq_last = g->total;
    r->up_first = r->up_last = up_ms;
    for (k = 0u; k < RB_RANGELOG_TIMING_DW; k++)
        r->timing[k] = timing ? timing[k] : 0u;
    for (k = 0u; k < RB_RANGELOG_RANGE_DW; k++)
        r->range[k] = range ? range[k] : 0u;
    return 1;
}

/* The blob, little-endian dwords. w must hold RB_RANGELOG_BLOB_DW dwords.
 * Header: ver, total, n, dropped, calls_1080, fail_1080, cap, rec_dw.
 * Record: hact, vact, ret, n3, pclk lo, pclk hi, count, seq_first, seq_last, up_first, up_last,
 *         timing[24], range[64]. */
static inline void rb_rangelog_pack(const rb_rangelog_t *g, uint32_t *w)
{
    uint32_t i, k;
    for (i = 0u; i < RB_RANGELOG_BLOB_DW; i++) w[i] = 0u;
    w[0] = RB_RANGELOG_VER;
    w[1] = g->total;
    w[2] = g->n;
    w[3] = g->dropped;
    w[4] = g->calls_1080;
    w[5] = g->fail_1080;
    w[6] = RB_RANGELOG_CAP;
    w[7] = RB_RANGELOG_REC_DW;
    for (i = 0u; i < g->n && i < RB_RANGELOG_CAP; i++) {
        uint32_t *d = w + RB_RANGELOG_HDR_DW + i * RB_RANGELOG_REC_DW;
        const rb_rangelog_rec_t *r = &g->rec[i];
        d[0] = r->hact;
        d[1] = r->vact;
        d[2] = r->ret;
        d[3] = r->n3;
        d[4] = (uint32_t)r->pclk;
        d[5] = (uint32_t)(r->pclk >> 32);
        d[6] = r->count;
        d[7] = r->seq_first;
        d[8] = r->seq_last;
        d[9] = r->up_first;
        d[10] = r->up_last;
        for (k = 0u; k < RB_RANGELOG_TIMING_DW; k++) d[11u + k] = r->timing[k];
        for (k = 0u; k < RB_RANGELOG_RANGE_DW; k++) d[11u + RB_RANGELOG_TIMING_DW + k] = r->range[k];
    }
}

/* Rule 2 for the route: the entry of validateTimingRange is 55 48 89 e5 (push rbp; mov rbp,rsp),
 * and the fifth byte (83 fa 01, cmpl $1,%edx) must not open a branch. */
static inline int rb_rangelog_prologue_ok(const uint8_t *p)
{
    if (p == 0) return 0;
    if (p[0] != 0x55u || p[1] != 0x48u || p[2] != 0x89u || p[3] != 0xe5u) return 0;
    if (p[4] == 0x0fu || p[4] == 0xe8u || p[4] == 0xe9u || p[4] == 0xebu) return 0;
    if (p[4] >= 0x70u && p[4] <= 0x7fu) return 0;
    return 1;
}

#endif /* RB_RANGELOG_H */
