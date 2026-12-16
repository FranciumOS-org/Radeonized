/* rb_nowait.h - 3nwt: make two of Apple's register-wait loops return at once.
 * Opt-in token -rbgpudalnowait (default OFF, not in rb_defaults.h).
 *
 * WHAT IS PATCHED. The FIRST BYTE of each site's function, 0x55 (push %rbp),
 * is replaced by 0xc3 (ret). The function then returns before it touches its
 * stack, so the caller's stack cleanup is unchanged. The rest of each pattern
 * verifies identity; nothing else in the function is written. The address of
 * each function is NOT written here (rule 41): it was measured per OS in
 * build/re/AMDRadeonX6000Framebuffer (macOS 26.7.3, 25G342) and the byte
 * pattern is what authorises the write.
 *
 * SITE A, generic register wait (0xc064d23 in 25G342). Called from 118 direct
 * sites. Prologue (disk bytes, +0x00..):
 *   push rbp; mov rbp,rsp; push r15,r14,r13,r12,rbx; sub $0x38,rsp;
 *   ...; movq 0x88(%rdi),%rax      <- the AGDC services pointer, tested first
 * Its shape: if 0x88(this) is set AND its enabled byte is set, it writes a
 * notification struct and returns (the early exit, +0xa..). Otherwise it is a
 * counted poll: counter from -1 counting up to the 7th argument, usdelay(arg6)
 * per miss, exit when ((reg & mask) >> shift) == expected, and on timeout a
 * log call (tail jump). The value it returns on a match is the expected field;
 * on timeout it is whatever the log call returns.
 *
 * SITE B, pure poll (0xc066a3f in 25G342). Two direct callers: one ignores eax,
 * one tail-jumps from c06689c. Prologue: push rbp; mov rbp,rsp; push r15,r14,
 * r12,rbx; the 0x2a3 register read; usdelay(100) per miss; 1000 misses; exit
 * on the expected bit; both exits tail-jump to a log call (no return value of
 * its own). It has NO write and NO AGDC branch.
 *
 * The patch is applied from processX6000FB's -rbgpudal gate, after the 3smf
 * patch (the callers of each site are everywhere in the kext; only the entry
 * is written). Independent of -rbgpudalsmufast: either, both or neither may be
 * armed.
 *
 * WHAT IS NOT A SITE, AND WHY (3nwt report, static walk of 25G342):
 *   0xbfe46f0  the dcn30 SMU wait: its return IS used by the post-wait caller
 *              (0xbfe410e stores it in r13d and tests ==1 / ==0xfe).
 *   0xc0ffd2f  the rn SMU sender: returns the echoed parameter, which callers
 *              store (0xc084b3e). Its return is data.
 *   0xc031968, 0xc03d388, 0xc05dc61, 0xc065b0c, 0xc066ad2, 0xc083fd2,
 *   0xc08ae47, 0xc0d9040: each contains a register WRITE (a direct write call,
 *   or the variadic read-modify-write setter at 0xc0643b2). Skipping them would
 *   skip the write, which matters when -rbgpudalpass is armed.
 *   0xc064ef8  the register WRITE wrapper, not a wait.
 *   0xc06495e  a read with an out parameter and no loop.
 *
 * WHAT THE EARLY RETURN CHANGES, NOT WAIVED.
 *  (1) The return value is whatever eax held at entry: STALE, neither the
 *      expected field (a real success) nor the logger's return (a real timeout).
 *      The static walk found that NO direct caller reads eax. Some callers pass
 *      it up to a function that has no direct caller (reached only by a virtual
 *      call), and the static walk cannot see whether that caller reads it.
 *  (2) Site A also skips its AGDC preamble (the notification write), on any
 *      call where 0x88(this) is set and enabled. Whether that branch runs on
 *      this board is NOT measured here.
 *  Both are the price of a one-byte patch; the hosttest and the boot decide
 *  whether the price is acceptable.
 *
 * Freestanding and pure, like rb_smufast.h: no kernel headers, no allocation,
 * no I/O. The kext does the one kernel-only thing (the write under
 * setKernelWriting) and reports through the codes here.
 */
#ifndef RB_NOWAIT_H
#define RB_NOWAIT_H

#include <stdint.h>
#include "rb_smufast.h"   /* shared verdict codes, rb_smf_after, rb_smf_changed */

#define RB_NWT_SITES        2u
#define RB_NWT_SITE_A       0u     /* generic register wait                   */
#define RB_NWT_SITE_B       1u     /* pure poll                               */
#define RB_NWT_LEN_A        54u    /* +0x00..+0x35                            */
#define RB_NWT_LEN_B        45u    /* +0x00..+0x2c                            */
#define RB_NWT_STOCK_BYTE   0x55u  /* push %rbp: the byte a stock build holds  */
#define RB_NWT_PATCH_BYTE   0xc3u  /* ret: the byte written                   */

/* Verdicts are the 3smf codes (rb_smufast.h), so a reader learns one table.
 * The byte check is the IMM_UNEXPECTED code, renamed for this site. */
#define RB_NWT_V_DISARMED         RB_SMF_V_DISARMED
#define RB_NWT_V_OS_UNMEASURED    RB_SMF_V_OS_UNMEASURED
#define RB_NWT_V_TEXT_REFUSED     RB_SMF_V_TEXT_REFUSED
#define RB_NWT_V_NO_MATCH         RB_SMF_V_NO_MATCH
#define RB_NWT_V_AMBIGUOUS        RB_SMF_V_AMBIGUOUS
#define RB_NWT_V_BYTE_UNEXPECTED  RB_SMF_V_IMM_UNEXPECTED  /* already ret, or another build */
#define RB_NWT_V_READY            RB_SMF_V_READY
#define RB_NWT_V_LOCK_FAILED      RB_SMF_V_LOCK_FAILED
#define RB_NWT_V_READBACK         RB_SMF_V_READBACK
#define RB_NWT_V_PATCHED          RB_SMF_V_PATCHED

/* Pattern bytes. Site A: 54 bytes through the movq 0x88(%rdi) load. Site B: 45
 * bytes through the call to the register read. Literal copies from the disk
 * binary; the two wildcard windows of site B are the rip-relative lea and the
 * call rel32, both layout-dependent. Immediates are kept as identity: they
 * name the register or the struct field. Verified against the disk binary
 * (3nwt report): exactly one match in the kext's text for each site, zero when
 * one identity byte is flipped, and unchanged when a wildcard byte or byte 0
 * is changed. */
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

/* Site B's wildcard windows (offsets into the pattern). */
#define RB_NWT_B_LEA_LO    25u   /* lea disp32, bytes 25..28  */
#define RB_NWT_B_LEA_HI    29u
#define RB_NWT_B_CALL_LO   41u   /* call rel32, bytes 41..44  */
#define RB_NWT_B_CALL_HI   45u

/* Packing of the diag values. One key per quantity (rule 14: each is a
 * number that can say "not this one"). */
#define RB_NWT_COUNT_CAP   255u  /* a per-site match count saturates here      */

/* The pattern length for a site, or 0 for a site this build does not know.
 * G:L0 - a zero refuses every later check. */
static inline uint32_t rb_nwt_len(uint32_t site)
{
    if (site == RB_NWT_SITE_A) { return RB_NWT_LEN_A; }
    if (site == RB_NWT_SITE_B) { return RB_NWT_LEN_B; }
    return 0u;                                                    /* G:L0 */
}

/* 1 when byte i must match the pattern, 0 when it is a wildcard. Byte 0 is the
 * patched byte and is a wildcard for both sites: an already-patched function
 * still matches the rest, so the byte is checked separately (P6). */
static inline uint32_t rb_nwt_care(uint32_t site, uint32_t i)
{
    if (i == 0u) { return 0u; }                                   /* W1 */
    if (site == RB_NWT_SITE_B) {
        if (i >= RB_NWT_B_LEA_LO  && i < RB_NWT_B_LEA_HI)  { return 0u; } /* W2 */
        if (i >= RB_NWT_B_CALL_LO && i < RB_NWT_B_CALL_HI) { return 0u; } /* W3 */
    }
    return 1u;
}

/* 1 if the pattern matches the bytes at `live`. A NULL pointer, a zero length
 * or a length other than the site's own is a refusal, not a match. */
static inline uint32_t rb_nwt_match_at(uint32_t site, const uint8_t *live,
                                       const uint8_t *pat, uint32_t len)
{
    uint32_t i;

    if (!live || !pat || len == 0u || len != rb_nwt_len(site)) { return 0u; } /* L1 */
    for (i = 0u; i < len; i++) {
        if (rb_nwt_care(site, i) && live[i] != pat[i]) { return 0u; }        /* L2 */
    }
    return 1u;
}

/* Count every occurrence lying ENTIRELY inside [base, base + span). A pattern
 * straddling the end is not an occurrence. The first offset goes to *firstOff
 * (0 when none). */
static inline uint32_t rb_nwt_scan(uint32_t site, const uint8_t *base,
                                   uint64_t span, const uint8_t *pat,
                                   uint32_t len, uint64_t *firstOff)
{
    uint64_t off;
    uint32_t count = 0u;

    if (firstOff) { *firstOff = 0u; }
    if (!base || !pat || len == 0u || span < len) { return 0u; }          /* S1 */
    for (off = 0u; off + len <= span; off++) {                            /* S2 */
        if (rb_nwt_match_at(site, base + off, pat, len)) {
            if (count == 0u && firstOff) { *firstOff = off; }             /* S3 */
            count++;
        }
    }
    return count;
}

/* The pre-write decision for one site. Every refusal is a distinct code.
 * `liveByte` is only meaningful when matches == 1. */
static inline uint32_t rb_nwt_plan(uint32_t armed, uint32_t osOk,
                                   uint32_t textOk, uint32_t matches,
                                   uint32_t liveByte)
{
    if (!armed)                       { return RB_NWT_V_DISARMED; }        /* P1 */
    if (!osOk)                        { return RB_NWT_V_OS_UNMEASURED; }   /* P2 */
    if (!textOk)                      { return RB_NWT_V_TEXT_REFUSED; }    /* P3 */
    if (matches == 0u)                { return RB_NWT_V_NO_MATCH; }        /* P4 */
    if (matches > 1u)                 { return RB_NWT_V_AMBIGUOUS; }       /* P5 */
    if (liveByte != RB_NWT_STOCK_BYTE){ return RB_NWT_V_BYTE_UNEXPECTED; } /* P6 */
    return RB_NWT_V_READY;
}

/* The post-write verdict: the shared 3smf one, with this site's target. */
static inline uint32_t rb_nwt_after(uint32_t lockOk, uint32_t readback)
{
    return rb_smf_after(lockOk, RB_NWT_PATCH_BYTE, readback);            /* A1, A2 (rb_smufast.h) */
}

/* 1 when the byte differs before and after: the write CHANGED it (rule 20). */
static inline uint32_t rb_nwt_changed(uint32_t was, uint32_t now)
{
    return rb_smf_changed(was, now);                                      /* C1 (rb_smufast.h) */
}

/* One bit per site: the mask keys (nwt_sites, nwt_applied, nwt_changed). */
static inline uint32_t rb_nwt_bit(uint32_t site)
{
    if (site >= RB_NWT_SITES) { return 0u; }                              /* M1 */
    return 1u << site;                                                    /* M2 */
}

/* nwt_matches: one count byte per site, site A in bits 0..7, site B in 8..15.
 * Saturates at 255 so a count of 2 and a count of 300 are never the same. */
static inline uint32_t rb_nwt_pack_counts(uint32_t cA, uint32_t cB)
{
    uint32_t a = cA > RB_NWT_COUNT_CAP ? RB_NWT_COUNT_CAP : cA;          /* K1 */
    uint32_t b = cB > RB_NWT_COUNT_CAP ? RB_NWT_COUNT_CAP : cB;          /* K2 */
    return a | (b << 8);                                                  /* K3 */
}

/* nwt_verdict: one verdict byte per site, site A in bits 0..7, site B 8..15. */
static inline uint32_t rb_nwt_pack_verdicts(uint32_t vA, uint32_t vB)
{
    return (vA & 0xffu) | ((vB & 0xffu) << 8);                            /* V1 */
}

#endif /* RB_NOWAIT_H */
