/* SPDX-License-Identifier: MIT */
/* rb_npz.h - 3bnd-bm: -rbgpudalnopipe0, the free-pipe picker in
 * AMDRadeonX6000Framebuffer (25G342), function c009640 (dcn-generic, 5 callers).
 *
 * WHY. The picker scans the pipe_ctx pool from index 0 (rax = r14+0x1f0,
 * stride 0x530, r13 = 0) and takes the first entry whose field at +8 is NULL.
 * Pipe 0 is the internal panel's and is walled by the plugin, so Apple's DAL
 * hands the external stream pipe 0 and the monitor stays dark (3bnd-bj).
 *
 * WHAT. The 19-byte site at c009736 is replaced; the 15-byte loop after it is
 * kept byte for byte:
 *     stock (19)  48 85 c9 | 0f 84 a7 00 00 00 | 49 8d 86 f0 01 00 00 | 45 31 ed
 *                 testq %rcx,%rcx ; je c0097e6  ; leaq 0x1f0(%r14),%rax ; xorl %r13d,%r13d
 *     new   (19)  49 8d 86 20 07 00 00 | 41 bd 01 00 00 00 | 66 0f 1f 44 00 00
 *                 leaq 0x720(%r14),%rax (= 0x1f0 + 0x530) ; movl $1,%r13d ; nopw 0x0(%rax,%rax,1)
 *     loop (15, kept)  48 83 38 00 74 13 49 ff c5 48 05 30 05 00 00
 *                 cmpq $0,(%rax) ; je c009762 ; incq %r13 ; addq $0x530,%rax
 * The test and its je are dropped: the loop's own cmpq sets the flags it needs.
 * rcx (the pipe count, 0x2a8 of the picker's object) is still loaded at
 * c00972f and is the loop bound, so the scan is pipes 1..count-1.
 *
 * The match is the whole 34-byte site+loop (the je's rel32 is position-bound,
 * so it pins the function). Exactly one match, or nothing is written.
 *
 * Guards (named for the break-it sweep, rule 48; tools/hosttest/npz_test.c):
 *   P1 disarmed refuses     P2 OS not measured refuses   P3 text range refuses
 *   P4 zero matches refuse  P5 more than one match refuses
 *   S1 span shorter than pattern   S2 a match must lie inside the span
 *   W1 window compared byte for byte, all 34 bytes (loop tail too)
 *   A1 lock failure         A2 readback mismatch         C1 changed is per byte
 *
 * Assumption (not checked at runtime, rule 34): the count at obj+0x2a8 is >= 2
 * on this chip (the dcn302 constructor stores the constant 4 at +0x2a8). The
 * stock test that guarded count 0 is gone; a count of 0 would run the loop
 * past the pool.
 *
 * Scan and write live in the kext (rbgpu_npz_apply in kern_start.cpp), the same
 * as 3dlc. This file is pure C, no kernel headers, no allocation, no I/O.
 */
#ifndef RB_NPZ_H
#define RB_NPZ_H

#include <stdint.h>
#include "rb_smufast.h"   /* shared verdict codes: RB_SMF_V_* */

#define RB_NPZ_SITES      1u     /* exactly this many matches, or refuse  */
#define RB_NPZ_SITE_LEN   19u    /* bytes replaced                        */
#define RB_NPZ_LOOP_LEN   15u    /* bytes kept, matched as the tail       */
#define RB_NPZ_PAT_LEN    (RB_NPZ_SITE_LEN + RB_NPZ_LOOP_LEN)

#define RB_NPZ_STOCK_BYTES \
    0x48, 0x85, 0xc9, 0x0f, 0x84, 0xa7, 0x00, 0x00, 0x00, \
    0x49, 0x8d, 0x86, 0xf0, 0x01, 0x00, 0x00, \
    0x45, 0x31, 0xed, \
    0x48, 0x83, 0x38, 0x00, 0x74, 0x13, 0x49, 0xff, 0xc5, \
    0x48, 0x05, 0x30, 0x05, 0x00, 0x00
#define RB_NPZ_NEW_BYTES \
    0x49, 0x8d, 0x86, 0x20, 0x07, 0x00, 0x00, \
    0x41, 0xbd, 0x01, 0x00, 0x00, 0x00, \
    0x66, 0x0f, 0x1f, 0x44, 0x00, 0x00

/* Verdicts. The shared ones are the 3smf codes; the rest follow dallink. */
#define RB_NPZ_V_UNSET            RB_SMF_V_UNSET
#define RB_NPZ_V_DISARMED         RB_SMF_V_DISARMED
#define RB_NPZ_V_OS_UNMEASURED    RB_SMF_V_OS_UNMEASURED
#define RB_NPZ_V_TEXT_REFUSED     RB_SMF_V_TEXT_REFUSED
#define RB_NPZ_V_NO_MATCH         RB_SMF_V_NO_MATCH
#define RB_NPZ_V_AMBIGUOUS        RB_SMF_V_AMBIGUOUS
#define RB_NPZ_V_READY            RB_SMF_V_READY
#define RB_NPZ_V_LOCK_FAILED      RB_SMF_V_LOCK_FAILED
#define RB_NPZ_V_READBACK         RB_SMF_V_READBACK
#define RB_NPZ_V_PATCHED          RB_SMF_V_PATCHED

static const uint8_t rb_npz_stock[RB_NPZ_PAT_LEN] = { RB_NPZ_STOCK_BYTES };
static const uint8_t rb_npz_new[RB_NPZ_SITE_LEN]   = { RB_NPZ_NEW_BYTES };

/* Count every occurrence of the 34-byte stock pattern lying ENTIRELY inside
 * [base, base + span). The first RB_NPZ_SITES offsets go to offs[] (may be
 * NULL). Returns the full count; the caller refuses anything but one. */
static inline uint32_t rb_npz_scan(const uint8_t *base, uint64_t span,
                                   uint64_t *offs)
{
    uint32_t count = 0u;
    uint64_t off;
    uint32_t j;
    if (offs) {
        for (j = 0u; j < RB_NPZ_SITES; j++) { offs[j] = 0u; }
    }
    if (!base || span < RB_NPZ_PAT_LEN) { return 0u; }                    /* S1 */
    for (off = 0u; off + RB_NPZ_PAT_LEN <= span; off++) {                 /* S2 */
        uint32_t same = 1u;
        for (j = 0u; j < RB_NPZ_PAT_LEN; j++) {
            if (base[off + j] != rb_npz_stock[j]) { same = 0u; break; }
        }
        if (same) {
            if (offs && count < RB_NPZ_SITES) { offs[count] = off; }
            count++;
        }
    }
    return count;
}

/* The pre-write decision. `matches` is rb_npz_scan's full count. */
static inline uint32_t rb_npz_plan(uint32_t armed, uint32_t osOk,
                                   uint32_t textOk, uint32_t matches)
{
    if (!armed)                  { return RB_NPZ_V_DISARMED; }        /* P1 */
    if (!osOk)                   { return RB_NPZ_V_OS_UNMEASURED; }   /* P2 */
    if (!textOk)                 { return RB_NPZ_V_TEXT_REFUSED; }    /* P3 */
    if (matches == 0u)           { return RB_NPZ_V_NO_MATCH; }        /* P4 */
    if (matches != RB_NPZ_SITES) { return RB_NPZ_V_AMBIGUOUS; }       /* P5 */
    return RB_NPZ_V_READY;
}

/* 1 when the 34 bytes at `live` hold the stock pattern (useNow 0), or the new
 * site with the stock loop tail (useNow 1). All bytes, or none (W1). */
static inline uint32_t rb_npz_window_eq(const uint8_t *live, uint32_t useNow)
{
    uint32_t j;
    if (!live) { return 0u; }
    for (j = 0u; j < RB_NPZ_PAT_LEN; j++) {                              /* W1 */
        uint8_t want = rb_npz_stock[j];
        if (useNow && j < RB_NPZ_SITE_LEN) { want = rb_npz_new[j]; }
        if (live[j] != want) { return 0u; }
    }
    return 1u;
}

/* The post-write verdict. lockOk is setKernelWriting's result; allNowOk is 1
 * only when the site reads back as the new bytes (rb_npz_window_eq(.., 1)). */
static inline uint32_t rb_npz_after(uint32_t lockOk, uint32_t allNowOk)
{
    if (!lockOk)   { return RB_NPZ_V_LOCK_FAILED; }                      /* A1 */
    if (!allNowOk) { return RB_NPZ_V_READBACK; }                          /* A2 */
    return RB_NPZ_V_PATCHED;
}

/* 1 when any byte of the n-byte windows differs before and after (rule 20). */
static inline uint32_t rb_npz_changed(const uint8_t *was, const uint8_t *now,
                                      uint32_t n)
{
    uint32_t j;
    if (!was || !now || n == 0u) { return 0u; }                           /* C0 */
    for (j = 0u; j < n; j++) {
        if (was[j] != now[j]) { return 1u; }                              /* C1 */
    }
    return 0u;
}

#endif /* RB_NPZ_H */
