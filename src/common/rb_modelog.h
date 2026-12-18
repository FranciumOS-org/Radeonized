/* SPDX-License-Identifier: MIT */
/* rb_modelog.h - 3bnd-bg: the display-mode validation log (recording only).
 * 3bi: distinct records with a count (no first/last ring), and the DT timing
 * read from +0x2c when the argument is 0xcc.
 *
 * Pure logic, shared by the plugin and hosttest (tools/hosttest/modelog_test.c).
 * Decoded on the host by tools/re/modelog_decode.py.
 *
 * What it records. Apple's AMDRadeonX6000 framebuffer builds the list of timings
 * it will offer as display modes. Four functions are observed (all four are
 * exported, so each is a named route; prologues checked in the journal, 3bnd-bg):
 *
 *   KIND_DT   AmdRadeonFramebuffer::validateDetailedTiming(void*, u64)
 *   KIND_NTB  AmdRadeonFramebuffer::validateNativeTimingBandwidth(timing*, u8&)
 *   KIND_ATI  AmdValidatedTimingList::addTimingInfo(timing*, info*)  (accepted)
 *   KIND_SM   AmdRadeonController::validateTimingForSafeMode(u8 fb, timing&)
 *
 * The DT timing source (3bi, journal 3bnd-bi). validateDetailedTiming copies its
 * first argument into a local with `cmp $0xcc, arg; lea 0x2c(ptr)` (verified at
 * 0xbf9c385..0xbf9c39a in build/re/fb.dis). When the u64 argument is 0xcc the
 * first argument is an IOFBDisplayModeDescription and the timing is at +0x2c;
 * otherwise it is at +0x00. The record copies from that source.
 *
 * Timing layout. Every record holds 0x58 bytes of the timing as the framebuffer
 * holds it. That is IODetailedTimingInformationV2 (third_party/MacKernelSDK,
 * IOKit/graphics/IOGraphicsTypes.h, struct at line 471), offsets from its start:
 *   +0x14 scalerFlags       +0x18 horizontalScaled   +0x1c verticalScaled
 *   +0x20 signalConfig      +0x28 pixelClock (u64, Hz)
 *   +0x40 horizontalActive  +0x44 horizontalBlanking
 *   +0x50 verticalActive    +0x54 verticalBlanking
 * Totals are active + blanking. The getters in build/re/fb.dis (0xbf71260 and
 * the others listed in the journal) read the same offsets.
 *
 * Nothing here decides anything. The DAL never reads a value from this log. Hooks
 * call the originals and return their values unchanged.
 *
 * Layout (version 2). A header of RB_MODELOG_HDR_DW dwords, then up to
 * RB_MODELOG_CAP distinct records in first-seen order. Two offers are the same
 * record when kind, fb, flags, ret and the 0x58 timing bytes all match; the
 * record then counts them (count, first and last seq and uptime). A new distinct
 * record with no free slot is counted in `dropped` and not kept. `total` counts
 * every offer.
 */
#ifndef RB_MODELOG_H
#define RB_MODELOG_H

#include <stdint.h>

#define RB_MODELOG_VER          2u

#define RB_MODELOG_KIND_DT      1u
#define RB_MODELOG_KIND_NTB     2u
#define RB_MODELOG_KIND_ATI     3u
#define RB_MODELOG_KIND_SM      4u
#define RB_MODELOG_KINDS        5u      /* index space 0..4; 0 is unused */

#define RB_MODELOG_TIMING_BYTES 0x58u   /* IODetailedTimingInformationV2 prefix */
#define RB_MODELOG_INFO_BYTES   0x18u   /* IODisplayModeInformation, written to +0x14 */
#define RB_MODELOG_RAW_DW       (RB_MODELOG_TIMING_BYTES / 4u)   /* 22 */
#define RB_MODELOG_INFO_DW      (RB_MODELOG_INFO_BYTES / 4u)     /* 6 */
#define RB_MODELOG_REC_HDR_DW   10u     /* meta ret count seq_first seq_last up_first up_last arg_lo arg_hi out */
#define RB_MODELOG_REC_DW       (RB_MODELOG_REC_HDR_DW + RB_MODELOG_RAW_DW + RB_MODELOG_INFO_DW)  /* 38 */

#define RB_MODELOG_CAP          224u    /* distinct records kept */
#define RB_MODELOG_HDR_DW       12u
#define RB_MODELOG_BLOB_DW      (RB_MODELOG_HDR_DW + RB_MODELOG_CAP * RB_MODELOG_REC_DW)

/* Record flags (the top 16 bits of meta). */
#define RB_MODELOG_F_RAW        (1u << 0)   /* timing bytes copied (heap-checked pointer) */
#define RB_MODELOG_F_INFO       (1u << 1)   /* info bytes copied */
#define RB_MODELOG_F_FB         (1u << 2)   /* fb index read from the object */
#define RB_MODELOG_F_LINK       (1u << 3)   /* ATI: fb taken from the enclosing DT */
#define RB_MODELOG_F_REF        (1u << 4)   /* NTB: out byte read after the original */

#define RB_MODELOG_FB_NONE      0xffu

/* DT: the u64 argument that selects the +0x2c timing source (3bi). */
#define RB_MODELOG_DT_CC_ARG    0xccu
#define RB_MODELOG_DT_CC_OFF    0x2cu

/* Timing field offsets (bytes), IODetailedTimingInformationV2 (see above). */
#define RB_MODELOG_T_SCALER     0x14u
#define RB_MODELOG_T_HSCALED    0x18u
#define RB_MODELOG_T_VSCALED    0x1cu
#define RB_MODELOG_T_SIGCFG     0x20u
#define RB_MODELOG_T_PCLK       0x28u
#define RB_MODELOG_T_HACT       0x40u
#define RB_MODELOG_T_HBLK       0x44u
#define RB_MODELOG_T_VACT       0x50u
#define RB_MODELOG_T_VBLK       0x54u

/* Byte offset of the timing inside the first argument of validateDetailedTiming. */
static inline uint32_t rb_modelog_timing_off(uint64_t dt_arg)
{
    return (dt_arg == RB_MODELOG_DT_CC_ARG) ? RB_MODELOG_DT_CC_OFF : 0u;
}

/* The entry prologue of a routable function: push rbp; mov rbp,rsp; (push r15).
 * Rule 2: a function whose first five bytes are a branch is refused (see the
 * header comment: populateAndSave starts 4d 85 c0 0f 84). */
static inline int rb_modelog_prologue_ok(const uint8_t *p, uint32_t n)
{
    static const uint8_t want[5] = { 0x55u, 0x48u, 0x89u, 0xe5u, 0x41u };
    uint32_t i;
    if (p == 0 || n < 5u) return 0;
    for (i = 0u; i < 5u; i++) {
        if (p[i] != want[i]) return 0;
    }
    return 1;
}

/* A copy of n bytes from p never crosses a 4 KB page (the plugin reads the
 * timing and info structs with this check in front). */
static inline int rb_modelog_span_ok(uint64_t p, uint32_t n)
{
    return n <= 0x1000u && (p & 0xfffu) + n <= 0x1000u;
}

/* Copies n bytes into dwords, little-endian: dw[i] holds bytes 4i..4i+3.
 * Reads exactly n bytes from src; the caller has checked src. */
static inline void rb_modelog_bytes_to_dw(const uint8_t *src, uint32_t n, uint32_t *dw)
{
    uint32_t i;
    for (i = 0u; i < n / 4u; i++) {
        dw[i] = (uint32_t)src[4u * i]
              | ((uint32_t)src[4u * i + 1u] << 8)
              | ((uint32_t)src[4u * i + 2u] << 16)
              | ((uint32_t)src[4u * i + 3u] << 24);
    }
}

static inline uint32_t rb_modelog_meta(uint32_t kind, uint32_t fb, uint32_t flags)
{
    return (kind & 0xffu) | ((fb & 0xffu) << 8) | ((flags & 0xffffu) << 16);
}

typedef struct {
    uint32_t meta;                      /* kind | fb << 8 | flags << 16 */
    uint32_t ret;                       /* the hooked function's return value, unchanged */
    uint32_t count;                     /* offers of this record, saturating */
    uint32_t seq_first;                 /* total at the first offer */
    uint32_t seq_last;                  /* total at the newest offer */
    uint32_t up_first;                  /* ms at the first offer */
    uint32_t up_last;                   /* ms at the newest offer */
    uint32_t arg_lo;                    /* DT: the u64 argument, low (first offer); SM: the u8 index */
    uint32_t arg_hi;                    /* DT: the u64 argument, high */
    uint32_t out;                       /* NTB: the u8& after the original returned */
    uint32_t raw[RB_MODELOG_RAW_DW];    /* IODetailedTimingInformationV2 prefix, 0x58 bytes */
    uint32_t info[RB_MODELOG_INFO_DW];  /* IODisplayModeInformation, 0x18 bytes (ATI) */
} rb_modelog_rec_t;

typedef struct {
    uint32_t total;                     /* every offer, saturating */
    uint32_t kind_n[RB_MODELOG_KINDS];  /* offers per kind, saturating */
    uint32_t n;                         /* distinct records kept, <= CAP */
    uint32_t dropped;                   /* distinct offers with no free slot */
    rb_modelog_rec_t rec[RB_MODELOG_CAP];
} rb_modelog_t;

static inline int rb_modelog_same(const rb_modelog_rec_t *r, uint32_t meta, uint32_t ret,
                                  const uint32_t *raw)
{
    uint32_t i;
    if (r->meta != meta || r->ret != ret) return 0;
    for (i = 0u; i < RB_MODELOG_RAW_DW; i++) {
        if (r->raw[i] != (raw ? raw[i] : 0u)) return 0;
    }
    return 1;
}

/* Stage one offer. raw and info may be NULL (then zero-filled, with the matching
 * flag clear). Returns 1 for a valid offer (the caller requests a publish, which
 * the refresh thread coalesces), 0 for a refused kind or NULL state. Writes only
 * into *st. No allocation, no locks. */
static inline int rb_modelog_offer(rb_modelog_t *st, uint32_t kind, uint32_t fb,
                                   uint32_t flags, uint32_t ret, uint32_t uptime,
                                   uint32_t arg_lo, uint32_t arg_hi, uint32_t out,
                                   const uint32_t *raw, const uint32_t *info)
{
    rb_modelog_rec_t *r;
    uint32_t meta, i;

    if (st == 0 || kind == 0u || kind >= RB_MODELOG_KINDS)
        return 0;
    if (st->total != 0xffffffffu)
        st->total++;
    if (st->kind_n[kind] != 0xffffffffu)
        st->kind_n[kind]++;

    meta = rb_modelog_meta(kind, fb, flags);
    for (i = 0u; i < st->n; i++) {
        if (rb_modelog_same(&st->rec[i], meta, ret, raw)) {
            r = &st->rec[i];
            if (r->count != 0xffffffffu)
                r->count++;
            r->seq_last = st->total;
            r->up_last = uptime;
            return 1;
        }
    }
    if (st->n >= RB_MODELOG_CAP) {
        if (st->dropped != 0xffffffffu)
            st->dropped++;
        return 1;
    }
    r = &st->rec[st->n++];
    r->meta = meta;
    r->ret = ret;
    r->count = 1u;
    r->seq_first = st->total;
    r->seq_last = st->total;
    r->up_first = uptime;
    r->up_last = uptime;
    r->arg_lo = arg_lo;
    r->arg_hi = arg_hi;
    r->out = out;
    for (i = 0u; i < RB_MODELOG_RAW_DW; i++)
        r->raw[i] = raw ? raw[i] : 0u;
    for (i = 0u; i < RB_MODELOG_INFO_DW; i++)
        r->info[i] = info ? info[i] : 0u;
    return 1;
}

static inline void rb_modelog_pack_rec(const rb_modelog_rec_t *r, uint32_t *w)
{
    uint32_t i;
    w[0] = r->meta;
    w[1] = r->ret;
    w[2] = r->count;
    w[3] = r->seq_first;
    w[4] = r->seq_last;
    w[5] = r->up_first;
    w[6] = r->up_last;
    w[7] = r->arg_lo;
    w[8] = r->arg_hi;
    w[9] = r->out;
    for (i = 0u; i < RB_MODELOG_RAW_DW; i++)
        w[RB_MODELOG_REC_HDR_DW + i] = r->raw[i];
    for (i = 0u; i < RB_MODELOG_INFO_DW; i++)
        w[RB_MODELOG_REC_HDR_DW + RB_MODELOG_RAW_DW + i] = r->info[i];
}

/* Header: ver, total, n, cap, dropped, 0, 0, 0, n_dt, n_ntb, n_ati, n_sm.
 * Then the n records in first-seen order. w must hold RB_MODELOG_BLOB_DW dwords. */
static inline void rb_modelog_pack(const rb_modelog_t *st, uint32_t *w)
{
    uint32_t i;
    w[0] = RB_MODELOG_VER;
    w[1] = st->total;
    w[2] = st->n;
    w[3] = RB_MODELOG_CAP;
    w[4] = st->dropped;
    w[5] = 0u;
    w[6] = 0u;
    w[7] = 0u;
    w[8] = st->kind_n[RB_MODELOG_KIND_DT];
    w[9] = st->kind_n[RB_MODELOG_KIND_NTB];
    w[10] = st->kind_n[RB_MODELOG_KIND_ATI];
    w[11] = st->kind_n[RB_MODELOG_KIND_SM];
    for (i = 0u; i < st->n; i++)
        rb_modelog_pack_rec(&st->rec[i], w + RB_MODELOG_HDR_DW + i * RB_MODELOG_REC_DW);
}

#endif /* RB_MODELOG_H */
