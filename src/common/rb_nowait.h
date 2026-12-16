/* rb_nowait.h - 3nwt: make Apple's register-wait loops stop waiting.
 * Opt-in token -rbgpudalnowait (default OFF, not in rb_defaults.h).
 *
 * FIVE SITES, TWO MECHANISMS. Every site is an exact byte pattern in the
 * kext's text, scanned for, required to occur ONCE, and patched only when its
 * own gates pass. The patch window is always a wildcard for the scan and is
 * checked separately against the stock bytes (P6), so an already-patched site
 * is refused rather than matched.
 *
 *  SITE A  generic register wait, 0xc064d23 (25G342). Entry patch: the first
 *          byte, 0x55 (push %rbp) -> 0xc3 (ret). The function returns with the
 *          eax it was entered with: STALE, neither the expected field nor a
 *          timeout. Its AGDC preamble is skipped too. (Unchanged from 3nwt.)
 *  SITE B  pure poll, 0xc066a3f. Entry patch, same bytes. (Unchanged.)
 *
 *  SITES C, D1, D2  COUNT PATCHES, in the CALLERS of the two counted register
 *          polls that the powerUp subtree reaches (3nwt-b, boot C). Each poll is
 *          called with its iteration count as an immediate, 0x186a0 (100000):
 *            0xc103edb  movl $0x186a0,%esi ; callq 0xc02b717   (site C)
 *            0xbfdcc44  movl $0x186a0,%esi ; callq 0xbfdcea8   (site D1)
 *            0xbfdcc44  movl $0x186a0,%esi ; callq 0xc02b6be   (site D2)
 *          The immediate is rewritten to a small count, so the poll makes 17
 *          reads instead of the stock 100001 (C) or 1001 (D1, D2) and then
 *          times out with its OWN code 3.
 *
 *  WHY NOT THE ENTRY PATCH FOR THE POLLS (3nwt-b). The obvious patch for
 *  0xc02b717 and 0xc02b6be is `xor eax,eax; ret` (0 = success). It changes the
 *  OUTCOME, not only the time:
 *   - the two poll callers test the code and take the SUCCESS branch on 0, so
 *     powerUp would proceed as if the register had settled, which it never does
 *     in this boot (writes are dropped). Rule 13: a return code is not a result.
 *   - 0xc02b717 also stores its last read at 0x138(%r14) and 0x13c(%r14). One
 *     caller (0xc02b8ad, not in the powerUp subtree) then uses 0x138 as a
 *     table index on success. Returning early leaves that index stale.
 *  A count patch keeps the stock outcome (a timeout, code 3, with the poll's
 *  own bookkeeping) and only shortens the wait. The stock outcome is what the
 *  boot measured: every stock poll in the spindump ran its full count.
 *
 * WHAT THE SITES DO NOT COVER. 0xc0ffd2f (the rn SMU sender, whose loop
 * count is the 3smf site 2 immediate at 0xc0ffdb3) returns the echoed
 * parameter, which callers store. It is NOT a nowait site: its count is
 * shortened by -rbgpudalsmufast, a separate token. 0xc02b779 contains a register
 * WRITE (an indirect call through 0xf8) and is not in the powerUp subtree. The
 * counted poll 0xc02b8ea -> 0xc02b717 in 0xc02b8ad is NOT patched (not in the
 * subtree; see the 3nwt-b report). See the report for the full list.
 *
 * Freestanding and pure, like rb_smufast.h: no kernel headers, no allocation,
 * no I/O. The kext does the one kernel-only thing (the write under
 * setKernelWriting) and reports through the codes here.
 */
#ifndef RB_NOWAIT_H
#define RB_NOWAIT_H

#include <stdint.h>
#include "rb_smufast.h"   /* shared verdict codes: RB_SMF_V_* */

#define RB_NWT_SITES        5u
#define RB_NWT_SITE_A       0u
#define RB_NWT_SITE_B       1u
#define RB_NWT_SITE_C       2u     /* 0xc103edb count -> poll 0xc02b717 */
#define RB_NWT_SITE_D1      3u     /* 0xbfdcc44 count -> poll 0xbfdcea8 */
#define RB_NWT_SITE_D2      4u     /* 0xbfdcc44 count -> poll 0xc02b6be */
#define RB_NWT_LEN_A        54u    /* +0x00..+0x35                     */
#define RB_NWT_LEN_B        45u    /* +0x00..+0x2c                     */
#define RB_NWT_LEN_C        42u    /* 0xc103edb..0xc103f04             */
#define RB_NWT_LEN_D        94u    /* 0xbfdcc44..0xbfdcca1, sites D1/D2 */
#define RB_NWT_MAX_LEN      RB_NWT_LEN_D
#define RB_NWT_MAX_WILD     3u     /* wildcard windows per site        */
#define RB_NWT_PATCH_MAX    4u     /* bytes in one patch window        */
#define RB_NWT_STOCK_BYTE   0x55u  /* push %rbp, site A and B entry    */
#define RB_NWT_PATCH_BYTE   0xc3u  /* ret                              */
#define RB_NWT_COUNT_STOCK  100000u   /* 0x186a0, the stock immediate  */
#define RB_NWT_C_STEP       1u     /* site C: the count is in reads    */
#define RB_NWT_C_NEW        16u    /* site C new count: 17 reads        */
#define RB_NWT_D_STEP       100u   /* sites D: the count is in us, +100 per miss */
#define RB_NWT_D_NEW        1600u  /* sites D new count: 17 reads       */
#define RB_NWT_COUNT_CAP   255u    /* a packed count saturates here     */

/* Verdicts are the 3smf codes (rb_smufast.h), so a reader learns one table.
 * The byte check is the IMM_UNEXPECTED code, renamed for this site. */
#define RB_NWT_V_DISARMED         RB_SMF_V_DISARMED
#define RB_NWT_V_OS_UNMEASURED    RB_SMF_V_OS_UNMEASURED
#define RB_NWT_V_TEXT_REFUSED     RB_SMF_V_TEXT_REFUSED
#define RB_NWT_V_NO_MATCH         RB_SMF_V_NO_MATCH
#define RB_NWT_V_AMBIGUOUS        RB_SMF_V_AMBIGUOUS
#define RB_NWT_V_BYTE_UNEXPECTED  RB_SMF_V_IMM_UNEXPECTED  /* already patched, or another build */
#define RB_NWT_V_READY            RB_SMF_V_READY
#define RB_NWT_V_LOCK_FAILED      RB_SMF_V_LOCK_FAILED
#define RB_NWT_V_READBACK         RB_SMF_V_READBACK
#define RB_NWT_V_PATCHED          RB_SMF_V_PATCHED

/* Pattern bytes, one macro per pattern. Sites D1 and D2 share S4. Literal
 * copies from the disk binary (tools/re/nwtscan.c verifies each one there). */
#define RB_NWT_S1_BYTES \
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, \
    0x53, 0x48, 0x83, 0xec, 0x38, 0x45, 0x89, 0xcd, 0x45, 0x89, 0xc6, 0x89, \
    0x4d, 0xc8, 0x89, 0x55, 0xcc, 0x89, 0x75, 0xd0, 0x8b, 0x55, 0x20, 0x48, \
    0x8b, 0x4d, 0x18, 0x44, 0x8b, 0x7d, 0x10, 0x48, 0x89, 0x7d, 0xc0, 0x48, \
    0x8b, 0x87, 0x88, 0x00, 0x00, 0x00

#define RB_NWT_S2_BYTES \
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x89, \
    0xf3, 0x49, 0x89, 0xfe, 0x41, 0xbc, 0xe8, 0x03, 0x00, 0x00, 0x4c, 0x8d, \
    0x3d, 0x69, 0x59, 0x10, 0x00, 0x49, 0x8b, 0x3e, 0xbe, 0xa3, 0x02, 0x00, \
    0x00, 0x4c, 0x89, 0xfa, 0xe8, 0xc9, 0xdc, 0xff, 0xff

#define RB_NWT_S3_BYTES \
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x89, 0xfb, 0x48, 0x8b, \
    0x3f, 0x4c, 0x8b, 0x73, 0x58, 0xbe, 0xa0, 0x86, 0x01, 0x00, 0xe8, 0x21, \
    0x78, 0xf2, 0xff, 0x85, 0xc0, 0x74, 0x22, 0x49, 0x8b, 0x7e, 0x10, 0x48, \
    0x8d, 0x15, 0x42, 0x31, 0x07, 0x00

#define RB_NWT_S4_BYTES \
    0x55, 0x48, 0x89, 0xe5, 0x53, 0x48, 0x83, 0xec, 0x18, 0x31, 0xc0, 0x48, \
    0x89, 0x45, 0xe8, 0x48, 0x89, 0x45, 0xf0, 0x80, 0xbf, 0xc9, 0x01, 0x00, \
    0x00, 0x00, 0x74, 0x24, 0x48, 0x89, 0xfb, 0x48, 0x8d, 0x7d, 0xe8, 0xe8, \
    0x60, 0x34, 0x03, 0xf4, 0x80, 0xbb, 0xd2, 0x02, 0x00, 0x00, 0x00, 0x74, \
    0x16, 0x48, 0x89, 0xdf, 0xbe, 0xa0, 0x86, 0x01, 0x00, 0xe8, 0x26, 0x02, \
    0x00, 0x00, 0xeb, 0x18, 0xbb, 0x04, 0x00, 0x00, 0x00, 0xeb, 0x1c, 0x48, \
    0x83, 0xc3, 0x20, 0x48, 0x89, 0xdf, 0xbe, 0xa0, 0x86, 0x01, 0x00, 0xe8, \
    0x22, 0xea, 0x04, 0x00, 0x89, 0xc3, 0x48, 0x8d, 0x7d, 0xf0

/* Pattern ids: which RB_NWT_S*_BYTES a site scans. */
#define RB_NWT_PAT_S1  0u
#define RB_NWT_PAT_S2  1u
#define RB_NWT_PAT_S3  2u
#define RB_NWT_PAT_S4  3u

/* One site's definition. `len` 0 is an unknown site (G:L0). The patch window
 * [poff, poff + plen) is inside the pattern; its stock bytes are what a stock
 * build holds there, and `now` is what the write leaves. */
typedef struct {
    uint32_t pat;                          /* RB_NWT_PAT_*                 */
    uint32_t len;                          /* pattern length               */
    uint32_t nwild;                        /* wildcard windows in use      */
    uint32_t wlo[RB_NWT_MAX_WILD];         /* [wlo, whi) per window        */
    uint32_t whi[RB_NWT_MAX_WILD];
    uint32_t poff;                         /* patch window offset          */
    uint32_t plen;                         /* patch window length (1 or 4) */
    uint8_t  stock[RB_NWT_PATCH_MAX];
    uint8_t  now[RB_NWT_PATCH_MAX];
} rb_nwt_def_t;

/* Little-endian bytes of a value into the window arrays. */
static inline void rb_nwt_put(rb_nwt_def_t *d, uint32_t sv, uint32_t nv)
{
    uint32_t j;
    for (j = 0u; j < d->plen && j < RB_NWT_PATCH_MAX; j++) {
        d->stock[j] = (uint8_t)((sv >> (8u * j)) & 0xffu);
        d->now[j]   = (uint8_t)((nv >> (8u * j)) & 0xffu);
    }
}

static inline rb_nwt_def_t rb_nwt_def(uint32_t site)
{
    rb_nwt_def_t d = {0};
    switch (site) {
    case RB_NWT_SITE_A:
        d.pat = RB_NWT_PAT_S1; d.len = RB_NWT_LEN_A;
        d.poff = 0u; d.plen = 1u;
        rb_nwt_put(&d, RB_NWT_STOCK_BYTE, RB_NWT_PATCH_BYTE);
        break;
    case RB_NWT_SITE_B:
        d.pat = RB_NWT_PAT_S2; d.len = RB_NWT_LEN_B;
        d.nwild = 2u;
        d.wlo[0] = 25u; d.whi[0] = 29u;        /* lea disp32  */
        d.wlo[1] = 41u; d.whi[1] = 45u;        /* call rel32  */
        d.poff = 0u; d.plen = 1u;
        rb_nwt_put(&d, RB_NWT_STOCK_BYTE, RB_NWT_PATCH_BYTE);
        break;
    case RB_NWT_SITE_C:
        d.pat = RB_NWT_PAT_S3; d.len = RB_NWT_LEN_C;
        d.nwild = 2u;
        d.wlo[0] = 23u; d.whi[0] = 27u;        /* call rel32 0xc02b717 */
        d.wlo[1] = 38u; d.whi[1] = 42u;        /* lea disp32 (rip)     */
        d.poff = 18u; d.plen = 4u;             /* the count immediate  */
        rb_nwt_put(&d, RB_NWT_COUNT_STOCK, RB_NWT_C_NEW);
        break;
    case RB_NWT_SITE_D1:
    case RB_NWT_SITE_D2:
        d.pat = RB_NWT_PAT_S4; d.len = RB_NWT_LEN_D;
        d.nwild = 3u;
        d.wlo[0] = 36u; d.whi[0] = 40u;        /* call rel32 0x100cc (bfdcc67)        */
        d.wlo[1] = 58u; d.whi[1] = 62u;        /* call rel32 0xbfdcea8 (bfdcc7d, D1)  */
        d.wlo[2] = 84u; d.whi[2] = 88u;        /* call rel32 0xc02b6be (bfdcc97, D2)  */
        d.poff = (site == RB_NWT_SITE_D1) ? 53u : 79u;
        d.plen = 4u;
        rb_nwt_put(&d, RB_NWT_COUNT_STOCK, RB_NWT_D_NEW);
        break;
    default:
        break;                                  /* len 0: G:L0 */
    }
    return d;
}

/* The pattern length for a site, or 0 for a site this build does not know. */
static inline uint32_t rb_nwt_len(uint32_t site)
{
    return rb_nwt_def(site).len;                                          /* L0 */
}

/* The pattern id a site scans. */
static inline uint32_t rb_nwt_pat(uint32_t site)
{
    return rb_nwt_def(site).pat;
}

/* 1 when byte i must match the pattern, 0 when it is a wildcard. The patch
 * window is always a wildcard (W1); each wildcard window is one of the site's
 * displacement or immediate windows (W2). */
static inline uint32_t rb_nwt_care_def(const rb_nwt_def_t *d, uint32_t i)
{
    uint32_t k;
    if (i >= d->poff && i < d->poff + d->plen) { return 0u; }             /* W1 */
    for (k = 0u; k < d->nwild; k++) {
        if (i >= d->wlo[k] && i < d->whi[k]) { return 0u; }               /* W2 */
    }
    return 1u;
}

static inline uint32_t rb_nwt_care(uint32_t site, uint32_t i)
{
    rb_nwt_def_t d = rb_nwt_def(site);
    if (i >= d.len) { return 0u; }
    return rb_nwt_care_def(&d, i);
}

/* 1 if the pattern matches the bytes at `live` under definition d. A NULL
 * pointer, a zero length or a length other than the site's own is a refusal. */
static inline uint32_t rb_nwt_match_def(const rb_nwt_def_t *d, const uint8_t *live,
                                        const uint8_t *pat, uint32_t len)
{
    uint32_t i;
    if (!live || !pat || len == 0u || len != d->len) { return 0u; }     /* L1 */
    for (i = 0u; i < len; i++) {
        if (rb_nwt_care_def(d, i) && live[i] != pat[i]) { return 0u; }   /* L2 */
    }
    return 1u;
}

static inline uint32_t rb_nwt_match_at(uint32_t site, const uint8_t *live,
                                       const uint8_t *pat, uint32_t len)
{
    rb_nwt_def_t d = rb_nwt_def(site);
    return rb_nwt_match_def(&d, live, pat, len);
}

/* Count every occurrence lying ENTIRELY inside [base, base + span). A pattern
 * straddling the end is not an occurrence. The first offset goes to *firstOff
 * (0 when none). */
static inline uint32_t rb_nwt_scan(uint32_t site, const uint8_t *base,
                                   uint64_t span, const uint8_t *pat,
                                   uint32_t len, uint64_t *firstOff)
{
    rb_nwt_def_t d = rb_nwt_def(site);
    uint64_t off;
    uint32_t count = 0u;

    if (firstOff) { *firstOff = 0u; }
    if (!base || !pat || len == 0u || span < len) { return 0u; }          /* S1 */
    if (len != d.len) { return 0u; }                                       /* L1 */
    for (off = 0u; off + len <= span; off++) {                            /* S2 */
        if (rb_nwt_match_def(&d, base + off, pat, len)) {
            if (count == 0u && firstOff) { *firstOff = off; }             /* S3 */
            count++;
        }
    }
    return count;
}

/* 1 when the patch window at `live` (a match location) holds the stock bytes
 * (useNow 0) or the new bytes (useNow 1). All of them, or none (W3, W4). */
static inline uint32_t rb_nwt_window_eq(uint32_t site, const uint8_t *live,
                                        uint32_t useNow)
{
    rb_nwt_def_t d = rb_nwt_def(site);
    uint32_t j;
    if (!live || d.plen == 0u) { return 0u; }                             /* W3 */
    for (j = 0u; j < d.plen; j++) {
        const uint8_t want = useNow ? d.now[j] : d.stock[j];
        if (live[d.poff + j] != want) { return 0u; }                      /* W4 */
    }
    return 1u;
}

/* The pre-write decision for one site. Every refusal is a distinct code.
 * `stockOk` is rb_nwt_window_eq(site, live, 0) at the single match. */
static inline uint32_t rb_nwt_plan(uint32_t armed, uint32_t osOk,
                                   uint32_t textOk, uint32_t matches,
                                   uint32_t stockOk)
{
    if (!armed)                       { return RB_NWT_V_DISARMED; }        /* P1 */
    if (!osOk)                        { return RB_NWT_V_OS_UNMEASURED; }   /* P2 */
    if (!textOk)                      { return RB_NWT_V_TEXT_REFUSED; }    /* P3 */
    if (matches == 0u)                { return RB_NWT_V_NO_MATCH; }        /* P4 */
    if (matches > 1u)                 { return RB_NWT_V_AMBIGUOUS; }       /* P5 */
    if (!stockOk)                     { return RB_NWT_V_BYTE_UNEXPECTED; } /* P6 */
    return RB_NWT_V_READY;
}

/* The post-write verdict. lockOk is setKernelWriting's result; nowOk is
 * rb_nwt_window_eq(site, live, 1) read back after the write. */
static inline uint32_t rb_nwt_after(uint32_t lockOk, uint32_t nowOk)
{
    if (!lockOk) { return RB_NWT_V_LOCK_FAILED; }                         /* A1 */
    if (!nowOk)  { return RB_NWT_V_READBACK; }                            /* A2 */
    return RB_NWT_V_PATCHED;
}

/* 1 when the window differs before and after: the write CHANGED it (rule 20).
 * Compared over the window's n bytes, not as one value. */
static inline uint32_t rb_nwt_changed(const uint8_t *was, const uint8_t *now,
                                      uint32_t n)
{
    uint32_t j;
    if (!was || !now || n == 0u) { return 0u; }                           /* C0 */
    for (j = 0u; j < n; j++) {
        if (was[j] != now[j]) { return 1u; }                              /* C1 */
    }
    return 0u;
}

/* One bit per site: the mask keys (nwt_sites, nwt_applied, nwt_changed). */
static inline uint32_t rb_nwt_bit(uint32_t site)
{
    if (site >= RB_NWT_SITES) { return 0u; }                              /* M1 */
    return 1u << site;                                                    /* M2 */
}

/* Packed diag words, one byte per site: site s in bits 8s..8s+7 (K2). Five
 * sites fit one uint64 key each, so no new key is needed. */
static inline uint64_t rb_nwt_pack_count(uint64_t word, uint32_t site, uint32_t count)
{
    uint32_t c;
    if (site >= RB_NWT_SITES) { return word; }                            /* K3 */
    c = count > RB_NWT_COUNT_CAP ? RB_NWT_COUNT_CAP : count;              /* K1 */
    return word | ((uint64_t)c << (8u * site));                           /* K2 */
}

static inline uint64_t rb_nwt_pack_verdict(uint64_t word, uint32_t site, uint32_t v)
{
    if (site >= RB_NWT_SITES) { return word; }                            /* V2 */
    return word | ((uint64_t)(v & 0xffu) << (8u * site));                 /* V1 */
}

/* The read count of a counted poll with stock step s and count n: the loop
 * body runs once, then again while the running counter is within n. Sites C
 * (step 1) and D (step 100) are the two loop shapes in the kext (see the table
 * tools/hosttest/nowait_test.c holds the transcriptions). 0 for a zero step (PM1). */
static inline uint64_t rb_nwt_reads(uint32_t step, uint32_t count)
{
    if (step == 0u) { return 0u; }                                        /* PM1 */
    return 1u + (uint64_t)(count / step);
}

/* The 32-bit little-endian value of a count immediate, into four bytes. */
static inline void rb_nwt_imm_bytes(uint32_t v, uint8_t out[4])
{
    out[0] = (uint8_t)(v & 0xffu);
    out[1] = (uint8_t)((v >> 8) & 0xffu);
    out[2] = (uint8_t)((v >> 16) & 0xffu);
    out[3] = (uint8_t)((v >> 24) & 0xffu);
}

#endif /* RB_NOWAIT_H */
