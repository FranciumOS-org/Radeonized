/* SPDX-License-Identifier: MIT */
/* rb_modelog.h - 3bnd-bg: the display-mode validation log (recording only).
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
 * Each record holds the return value of the hooked function, the timing bytes
 * the function was offered (0x58 bytes, verbatim), and for ATI the first 0x18
 * bytes of the IODisplayModeInformation it wrote. The framebuffer index is the
 * byte at framebuffer+0x1e0 (rb_dalbind.h, measured in 3bnd), or the u8 argument
 * for SM. For ATI the framebuffer is the one whose validateDetailedTiming is
 * active on the same thread (F_LINK); with no such call it is FB_NONE.
 *
 * NOT ROUTED: populateAndSaveDisplayModeInformation (the function that runs the
 * per-candidate check and then calls addTimingInfo). Its first five bytes are
 * 4d 85 c0 0f 84, a branch, which rule 2 refuses. So the check's own return code
 * is not read. ATI is the accepted side of that check: a record of ATI means the
 * check passed (or the fb flag at +0x89a4, bit 0x8, let a refused candidate
 * through, which populateAndSave's own branch allows). A DT record with no ATI after
 * it is a candidate the check refused. The decoder shows both.
 *
 * Timing field offsets (AmdDetailedTimingInformation; read by the getters at
 * 0xbf71260, 0xbf713aa, 0xbf710f4, 0xbf71340, 0xbf712f0, 0xbf712a8, 0xbf7132a in
 * build/re/fb.dis):
 *   +0x14 u32 flags (bit 0x10 swaps the active size)
 *   +0x18 u32 H active          +0x1c u32 V active
 *   +0x20 u8  bits (0x04 and 0x18 are tested by the getters)
 *   +0x28 u64 pixel clock       (Hz: 27000000 for 720x576 at 50 Hz)
 *   +0x40 u32 H active (alternate, the "source" pair)   +0x44 u32 H blank
 *   +0x50 u32 V active (alternate)                      +0x54 u32 V blank
 *   H total = +0x40 + +0x44; V total = +0x50 + +0x54 (0x713aa computes refresh
 *   as round(clock / (Htotal * Vtotal)), which is the same formula).
 *
 * Nothing here decides anything. The DAL never reads a value from this log. Hooks
 * call the originals and return their values unchanged.
 *
 * Layout. A header (RB_MODELOG_HDR_DW dwords), then the first RB_MODELOG_FIRST_CAP
 * records in order, then the last RB_MODELOG_LAST_CAP records as a ring in slot
 * order (`last_head` is the next slot to write). `total` counts every offer.
 * `dropped` counts records that left the ring because it was full.
 */
#ifndef RB_MODELOG_H
#define RB_MODELOG_H

#include <stdint.h>

#define RB_MODELOG_VER          1u

#define RB_MODELOG_KIND_DT      1u
#define RB_MODELOG_KIND_NTB     2u
#define RB_MODELOG_KIND_ATI     3u
#define RB_MODELOG_KIND_SM      4u
#define RB_MODELOG_KINDS        5u      /* index space 0..4; 0 is unused */

#define RB_MODELOG_TIMING_BYTES 0x58u   /* AmdDetailedTimingInformation, read to +0x58 */
#define RB_MODELOG_INFO_BYTES   0x18u   /* IODisplayModeInformation, written to +0x14 */
#define RB_MODELOG_RAW_DW       (RB_MODELOG_TIMING_BYTES / 4u)   /* 22 */
#define RB_MODELOG_INFO_DW      (RB_MODELOG_INFO_BYTES / 4u)     /* 6 */
#define RB_MODELOG_REC_HDR_DW   7u      /* meta, seq, ret, uptime, arg lo, arg hi, out */
#define RB_MODELOG_REC_DW       (RB_MODELOG_REC_HDR_DW + RB_MODELOG_RAW_DW + RB_MODELOG_INFO_DW)  /* 35 */

#define RB_MODELOG_FIRST_CAP    128u
#define RB_MODELOG_LAST_CAP     128u
#define RB_MODELOG_HDR_DW       12u
#define RB_MODELOG_BLOB_DW      (RB_MODELOG_HDR_DW + (RB_MODELOG_FIRST_CAP + RB_MODELOG_LAST_CAP) * RB_MODELOG_REC_DW)

/* Record flags (the top 16 bits of meta). */
#define RB_MODELOG_F_RAW        (1u << 0)   /* timing bytes copied (heap-checked pointer) */
#define RB_MODELOG_F_INFO       (1u << 1)   /* info bytes copied */
#define RB_MODELOG_F_FB         (1u << 2)   /* fb index read from the object */
#define RB_MODELOG_F_LINK       (1u << 3)   /* ATI: fb taken from the enclosing DT */
#define RB_MODELOG_F_REF        (1u << 4)   /* NTB: out byte read after the original */

#define RB_MODELOG_FB_NONE      0xffu

/* Timing field offsets (bytes), from the getters listed above. */
#define RB_MODELOG_T_FLAGS      0x14u
#define RB_MODELOG_T_HACT       0x18u
#define RB_MODELOG_T_VACT       0x1cu
#define RB_MODELOG_T_BITS20     0x20u
#define RB_MODELOG_T_PCLK       0x28u
#define RB_MODELOG_T_HACT_ALT   0x40u
#define RB_MODELOG_T_HBLK       0x44u
#define RB_MODELOG_T_VACT_ALT   0x50u
#define RB_MODELOG_T_VBLK       0x54u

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
    uint32_t seq;                       /* 1-based, saturating */
    uint32_t ret;                       /* the hooked function's return value, unchanged */
    uint32_t uptime;                    /* ms at the offer */
    uint32_t arg_lo;                    /* DT: the u64 argument, low; SM: the u8 index */
    uint32_t arg_hi;                    /* DT: the u64 argument, high */
    uint32_t out;                       /* NTB: the u8& after the original returned */
    uint32_t raw[RB_MODELOG_RAW_DW];    /* AmdDetailedTimingInformation, 0x58 bytes */
    uint32_t info[RB_MODELOG_INFO_DW];  /* IODisplayModeInformation, 0x18 bytes (ATI) */
} rb_modelog_rec_t;

typedef struct {
    uint32_t total;                     /* every offer, saturating */
    uint32_t kind_n[RB_MODELOG_KINDS];  /* offers per kind, saturating */
    uint32_t first_n;                   /* records in the first window, <= FIRST_CAP */
    uint32_t last_n;                    /* records in the ring, <= LAST_CAP */
    uint32_t last_head;                 /* next ring slot to write */
    uint32_t dropped;                   /* records overwritten in the ring */
    rb_modelog_rec_t first[RB_MODELOG_FIRST_CAP];
    rb_modelog_rec_t last[RB_MODELOG_LAST_CAP];
} rb_modelog_t;

/* Stage one offer. raw and info may be NULL (then zero-filled, with the matching
 * flag clear). Returns 1 always: the caller requests a publish, which the refresh
 * thread coalesces. Writes only into *st. No allocation, no locks. */
static inline int rb_modelog_offer(rb_modelog_t *st, uint32_t kind, uint32_t fb,
                                   uint32_t flags, uint32_t ret, uint32_t uptime,
                                   uint32_t arg_lo, uint32_t arg_hi, uint32_t out,
                                   const uint32_t *raw, const uint32_t *info)
{
    rb_modelog_rec_t r;
    uint32_t i;

    if (st == 0 || kind == 0u || kind >= RB_MODELOG_KINDS)
        return 0;
    if (st->total != 0xffffffffu)
        st->total++;
    if (st->kind_n[kind] != 0xffffffffu)
        st->kind_n[kind]++;

    r.meta = rb_modelog_meta(kind, fb, flags);
    r.seq = st->total;
    r.ret = ret;
    r.uptime = uptime;
    r.arg_lo = arg_lo;
    r.arg_hi = arg_hi;
    r.out = out;
    for (i = 0u; i < RB_MODELOG_RAW_DW; i++)
        r.raw[i] = raw ? raw[i] : 0u;
    for (i = 0u; i < RB_MODELOG_INFO_DW; i++)
        r.info[i] = info ? info[i] : 0u;

    if (st->first_n < RB_MODELOG_FIRST_CAP) {
        st->first[st->first_n++] = r;
        return 1;
    }
    if (st->last_n < RB_MODELOG_LAST_CAP) {
        st->last_n++;
    } else {
        st->dropped++;                  /* the slot's old record is gone */
    }
    st->last[st->last_head] = r;
    st->last_head = (st->last_head + 1u) % RB_MODELOG_LAST_CAP;
    return 1;
}

static inline void rb_modelog_pack_rec(const rb_modelog_rec_t *r, uint32_t *w)
{
    uint32_t i;
    w[0] = r->meta;
    w[1] = r->seq;
    w[2] = r->ret;
    w[3] = r->uptime;
    w[4] = r->arg_lo;
    w[5] = r->arg_hi;
    w[6] = r->out;
    for (i = 0u; i < RB_MODELOG_RAW_DW; i++)
        w[RB_MODELOG_REC_HDR_DW + i] = r->raw[i];
    for (i = 0u; i < RB_MODELOG_INFO_DW; i++)
        w[RB_MODELOG_REC_HDR_DW + RB_MODELOG_RAW_DW + i] = r->info[i];
}

/* Header: ver, total, first_n, last_n, last_head, dropped, cap_first, cap_last,
 * n_dt, n_ntb, n_ati, n_sm. Then first records, then ring slots in slot order.
 * w must hold RB_MODELOG_BLOB_DW dwords. */
static inline void rb_modelog_pack(const rb_modelog_t *st, uint32_t *w)
{
    uint32_t i;
    w[0] = RB_MODELOG_VER;
    w[1] = st->total;
    w[2] = st->first_n;
    w[3] = st->last_n;
    w[4] = st->last_head;
    w[5] = st->dropped;
    w[6] = RB_MODELOG_FIRST_CAP;
    w[7] = RB_MODELOG_LAST_CAP;
    w[8] = st->kind_n[RB_MODELOG_KIND_DT];
    w[9] = st->kind_n[RB_MODELOG_KIND_NTB];
    w[10] = st->kind_n[RB_MODELOG_KIND_ATI];
    w[11] = st->kind_n[RB_MODELOG_KIND_SM];
    for (i = 0u; i < RB_MODELOG_FIRST_CAP; i++)
        rb_modelog_pack_rec(&st->first[i], w + RB_MODELOG_HDR_DW + i * RB_MODELOG_REC_DW);
    for (i = 0u; i < RB_MODELOG_LAST_CAP; i++)
        rb_modelog_pack_rec(&st->last[i],
            w + RB_MODELOG_HDR_DW + (RB_MODELOG_FIRST_CAP + i) * RB_MODELOG_REC_DW);
}

#endif /* RB_MODELOG_H */
