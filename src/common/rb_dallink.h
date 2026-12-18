/* rb_dallink.h - 3dlc: -rbgpudallinkcap, the fail-safe verified link cap in
 * AMDRadeonX6000Framebuffer (25G342).
 *
 * WHY. Our macOS trains the external sink at RBR x1 only (20 of 20 attempts,
 * no higher attempt). The Linux reference on this laptop trains HBR x2. In the
 * Apple DC code the dp_verify_link_cap fail paths write a fail-safe verified
 * link cap of {lane_count = 1, link_rate = 6} (RBR) with one instruction,
 *     movabsq $0x600000001, %rax     48 b8 01 00 00 00 06 00 00 00
 * at exactly four sites (file offsets 0x6b173, 0x192a8d, 0x192d7c, 0x192fa3
 * in build/re/AMDRadeonX6000Framebuffer). The low dword is lane_count, the
 * high dword is link_rate: the qword store at +0x70 puts the rate at +0x74, and
 * the dword at +0x78 is zeroed by its own store (3bnd-ai checked all four sites).
 *
 * WHAT. -rbgpudallinkcap rewrites those four immediates to
 *     {lane_count = 2, link_rate = 0x0a}   48 b8 02 00 00 00 0a 00 00 00
 * and nothing else. Only the exact 10-byte pattern is rewritten, and only when
 * it occurs EXACTLY four times in the loaded kext text (RB_DLC_SITES). Any
 * other count is refused, so an image with a fifth or a missing site is left
 * as Apple ships it.
 *
 * Scan and write live in the kext (rbgpu_dlc_apply in kern_start.cpp), the
 * same as 3nwt and 3smf: this file is pure C, no kernel headers, no allocation,
 * no I/O. It returns the codes; the kext does the one kernel-only thing (the
 * write under setKernelWriting) and reports through them.
 *
 * Guards (named for the break-it sweep, rule 48; tools/hosttest/dallink_test.c):
 *   P1 disarmed refuses     P2 OS not measured refuses   P3 text range refuses
 *   P4 match count != 4     S1 span shorter than pattern S2 a match must lie
 *   inside the span         W1 window compared byte for byte, all 10 bytes
 *   A1 lock failure        A2 readback mismatch         C1 changed is per byte
 *
 * Link rate note: 0x0a is HBR (2.7 Gbps per lane; link_rate * 27000 kHz, the
 * journal's own scale). The sink's DPCD reports 0x100 = 0x0a (max HBR) and
 * 0x101 = 0x82 (two lanes, enhanced framing), so Linux's "HBRx2" is HBR on two
 * lanes, the pair this patch asks for. HBR2 would be 0x14.
 */
#ifndef RB_DALLINK_H
#define RB_DALLINK_H

#include <stdint.h>
#include "rb_smufast.h"   /* shared verdict codes: RB_SMF_V_* */

#define RB_DLC_SITES          4u     /* exactly this many matches, or refuse */
#define RB_DLC_PAT_LEN        10u    /* movabsq $imm64, %rax                 */
#define RB_DLC_LANES_STOCK    1u     /* lane_count in the low dword          */
#define RB_DLC_RATE_STOCK     6u     /* link_rate in the high dword (RBR)    */
#define RB_DLC_LANES_NEW      2u
#define RB_DLC_RATE_NEW       0x0au  /* HBR, see the note above              */

#define RB_DLC_PAT_BYTES \
    0x48, 0xb8, 0x01, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00
#define RB_DLC_REP_BYTES \
    0x48, 0xb8, 0x02, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x00, 0x00

/* Verdicts. The shared ones are the 3smf codes, so one table reads them all. */
#define RB_DLC_V_UNSET            RB_SMF_V_UNSET
#define RB_DLC_V_DISARMED         RB_SMF_V_DISARMED
#define RB_DLC_V_OS_UNMEASURED    RB_SMF_V_OS_UNMEASURED
#define RB_DLC_V_TEXT_REFUSED     RB_SMF_V_TEXT_REFUSED
#define RB_DLC_V_NO_MATCH         RB_SMF_V_NO_MATCH
#define RB_DLC_V_READY            RB_SMF_V_READY
#define RB_DLC_V_LOCK_FAILED      RB_SMF_V_LOCK_FAILED
#define RB_DLC_V_READBACK         RB_SMF_V_READBACK
#define RB_DLC_V_PATCHED          RB_SMF_V_PATCHED
#define RB_DLC_V_COUNT_MISMATCH   12u    /* matches present, but not exactly 4 */

/* The 10-byte patterns, one for the stock bytes and one for the new bytes. */
static const uint8_t rb_dlc_stock[RB_DLC_PAT_LEN] = { RB_DLC_PAT_BYTES };
static const uint8_t rb_dlc_new[RB_DLC_PAT_LEN]   = { RB_DLC_REP_BYTES };

/* Count every occurrence of the stock pattern lying ENTIRELY inside
 * [base, base + span). A pattern straddling the end is not an occurrence (S2).
 * The first RB_DLC_SITES offsets go to offs[] in scan order (offs may be NULL).
 * Returns the full count; the caller refuses anything but RB_DLC_SITES. */
static inline uint32_t rb_dlc_scan(const uint8_t *base, uint64_t span,
                                   uint64_t *offs)
{
    uint32_t count = 0u;
    uint64_t off;
    uint32_t j;
    if (offs) {
        for (j = 0u; j < RB_DLC_SITES; j++) { offs[j] = 0u; }
    }
    if (!base || span < RB_DLC_PAT_LEN) { return 0u; }                    /* S1 */
    for (off = 0u; off + RB_DLC_PAT_LEN <= span; off++) {                 /* S2 */
        uint32_t same = 1u;
        for (j = 0u; j < RB_DLC_PAT_LEN; j++) {
            if (base[off + j] != rb_dlc_stock[j]) { same = 0u; break; }
        }
        if (same) {
            if (offs && count < RB_DLC_SITES) { offs[count] = off; }
            count++;
        }
    }
    return count;
}

/* The pre-write decision. Every refusal is a distinct code. `matches` is
 * rb_dlc_scan's full count. */
static inline uint32_t rb_dlc_plan(uint32_t armed, uint32_t osOk,
                                   uint32_t textOk, uint32_t matches)
{
    if (!armed)                       { return RB_DLC_V_DISARMED; }        /* P1 */
    if (!osOk)                        { return RB_DLC_V_OS_UNMEASURED; }   /* P2 */
    if (!textOk)                      { return RB_DLC_V_TEXT_REFUSED; }    /* P3 */
    if (matches == 0u)                { return RB_DLC_V_NO_MATCH; }        /* P4 */
    if (matches != RB_DLC_SITES)      { return RB_DLC_V_COUNT_MISMATCH; }  /* P4 */
    return RB_DLC_V_READY;
}

/* 1 when the 10 bytes at `live` hold the stock pattern (useNow 0) or the new
 * one (useNow 1). All ten bytes, or none (W1). */
static inline uint32_t rb_dlc_window_eq(const uint8_t *live, uint32_t useNow)
{
    uint32_t j;
    if (!live) { return 0u; }
    for (j = 0u; j < RB_DLC_PAT_LEN; j++) {                              /* W1 */
        const uint8_t want = useNow ? rb_dlc_new[j] : rb_dlc_stock[j];
        if (live[j] != want) { return 0u; }
    }
    return 1u;
}

/* The post-write verdict. lockOk is setKernelWriting's result; allNowOk is 1
 * only when every site reads back as the new bytes. */
static inline uint32_t rb_dlc_after(uint32_t lockOk, uint32_t allNowOk)
{
    if (!lockOk)   { return RB_DLC_V_LOCK_FAILED; }                       /* A1 */
    if (!allNowOk) { return RB_DLC_V_READBACK; }                          /* A2 */
    return RB_DLC_V_PATCHED;
}

/* 1 when any byte of the RB_DLC_SITES windows differs before and after: the
 * write CHANGED the image (rule 20). `n` is RB_DLC_SITES * RB_DLC_PAT_LEN. */
static inline uint32_t rb_dlc_changed(const uint8_t *was, const uint8_t *now,
                                      uint32_t n)
{
    uint32_t j;
    if (!was || !now || n == 0u) { return 0u; }                           /* C0 */
    for (j = 0u; j < n; j++) {
        if (was[j] != now[j]) { return 1u; }                              /* C1 */
    }
    return 0u;
}

/* The lane count and link rate a pattern carries (the two dwords of the
 * immediate, little-endian). Used by the test to check the new bytes say what
 * the flag says. */
static inline uint32_t rb_dlc_imm_lo(const uint8_t *p) {
    return (uint32_t)p[2] | ((uint32_t)p[3] << 8) |
           ((uint32_t)p[4] << 16) | ((uint32_t)p[5] << 24);
}
static inline uint32_t rb_dlc_imm_hi(const uint8_t *p) {
    return (uint32_t)p[6] | ((uint32_t)p[7] << 8) |
           ((uint32_t)p[8] << 16) | ((uint32_t)p[9] << 24);
}

#endif /* RB_DALLINK_H */
