/* SPDX-License-Identifier: MIT */
/* rb_surfrec.h - 3bnd-dh: -rbgpupipe1, the read-only record of IOAccelSharedUserClient2::
 * new_resource (RBSurfRec). Pure logic: the layout, the guards and the match flag. The
 * kext side (kern_start.cpp) routes the function, copies the raw dwords into the ring
 * and publishes the blob. tools/hosttest/surfrec_test.c runs this file on the host.
 *
 * WHAT IT RECORDS. Every call to new_resource: the call index, the caller pid, the
 * return code, a match flag, the first RB_SURFREC_ARGS dwords of IOAccelNewResourceArgs
 * and the first RB_SURFREC_RET dwords of IOAccelNewResourceReturnData. Offsets inside
 * those structs are NOT known yet, so nothing is decoded in the kernel. The decoder
 * (tools/re/surfrec_decode.py) searches the raw dwords for the live address afterwards.
 *
 * TWO RINGS. A general ring keeps the last RB_SURFREC_N calls. A match ring keeps the
 * last RB_SURFREC_M calls whose args hold the measured external pair 1280 and 720, so a
 * busy WindowServer cannot evict the candidates. Both are written from the hook and read
 * by the refresh thread (torn copies show as a seq mismatch; the decoder ignores them).
 *
 * HOOK RULES. The hook only copies dwords and bumps indices. No allocation, no log, no
 * lock; the publisher is requested with rbgpu_pub_request and runs on the refresh thread.
 */
#ifndef RB_SURFREC_H
#define RB_SURFREC_H

#include <stdint.h>

#define RB_SURFREC_N        48u
#define RB_SURFREC_M        16u
#define RB_SURFREC_ARGS     24u
#define RB_SURFREC_RET      16u
/* entry: seq, pid, ret, flags, args[ARGS], ret[RET] */
#define RB_SURFREC_ENTRY    (4u + RB_SURFREC_ARGS + RB_SURFREC_RET)
/* header: magic, total, routed, why, matched, entry dwords, general count, match count */
#define RB_SURFREC_HDR      8u
#define RB_SURFREC_MAGIC    0x31524353u   /* "SCR1" */
#define RB_SURFREC_PUB_BIT  11u           /* rbgpu_pub_run mask bit (10 TXLOG) */
#define RB_SURFREC_PRO_N    5u
#define RB_SURFREC_KALLOC_FLOOR 0xffffff8000000000ull   /* rule 19 */

/* The measured external pair: MSI surfaces are 1280 x 720 (journal 3bnd-df/dg). */
#define RB_SURFREC_W        1280u
#define RB_SURFREC_HGT      720u

#define RB_SURFREC_F_MATCH  0x1u   /* args hold 1280 and 720 as two dwords */
#define RB_SURFREC_F_PTRBAD 0x2u   /* args or return pointer refused       */
#define RB_SURFREC_F_RETBAD 0x4u   /* return pointer refused (ret dwords zero) */

enum rb_surfrec_why {
    RB_SURFREC_WHY_OK      = 0,
    RB_SURFREC_WHY_DISARMED = 1,  /* -rbgpupipe1 absent or stock boot  */
    RB_SURFREC_WHY_NOSYM   = 2,   /* new_resource not solved           */
    RB_SURFREC_WHY_PRO     = 3,   /* prologue bytes not 55 48 89 e5 41 */
    RB_SURFREC_WHY_ROUTE   = 4    /* routeMultiple refused             */
};

/* Rule 9: the entry bytes are push rbp; mov rsp,rbp; push r15 (none is a branch). */
static inline int rb_surfrec_prologue_ok(const uint8_t *p)
{
    static const uint8_t want[RB_SURFREC_PRO_N] = { 0x55u, 0x48u, 0x89u, 0xe5u, 0x41u };
    uint32_t i;
    if (p == 0)
        return 0;
    for (i = 0u; i < RB_SURFREC_PRO_N; i++) {
        if (p[i] != want[i])
            return 0;
    }
    return 1;
}

/* A pointer the hook may read: kernel heap, not NULL, and not an unaligned address. */
static inline int rb_surfrec_ptr_ok(uint64_t p)
{
    return p >= RB_SURFREC_KALLOC_FLOOR && (p & 3u) == 0u;
}

/* The match flag: 1 when the args hold the pair (W, H) as two dwords, either order. */
static inline uint32_t rb_surfrec_match(const uint32_t *args, uint32_t n)
{
    uint32_t i;
    int seenW = 0, seenH = 0;
    if (args == 0)
        return 0u;
    for (i = 0u; i < n; i++) {
        if (args[i] == RB_SURFREC_W) seenW = 1;
        if (args[i] == RB_SURFREC_HGT) seenH = 1;
    }
    /* A bare pair of values is weak; the flag records that both are present at all.
     * The decoder does the exact search, so this stays a cheap ring filter. */
    return (seenW && seenH) ? RB_SURFREC_F_MATCH : 0u;
}

/* Ring slot for call number total (0-based). */
static inline uint32_t rb_surfrec_slot(uint64_t total, uint32_t ringN)
{
    return (uint32_t)(total % (uint64_t)ringN);
}

/* Bytes the blob takes: header plus both rings. */
#define RB_SURFREC_BLOB_DW   (RB_SURFREC_HDR + (RB_SURFREC_N + RB_SURFREC_M) * RB_SURFREC_ENTRY)

/* Pack the header in front of the two rings (already copied by the caller). Returns the
 * dword count. Entries are copied by the caller; this writes only the header. */
static inline uint32_t rb_surfrec_header(uint32_t *out, uint32_t routed, uint32_t why,
                                         uint32_t total, uint32_t matched,
                                         uint32_t gcount, uint32_t mcount)
{
    out[0] = RB_SURFREC_MAGIC;
    out[1] = total;
    out[2] = routed;
    out[3] = why;
    out[4] = matched;
    out[5] = RB_SURFREC_ENTRY;
    out[6] = gcount;
    out[7] = mcount;
    return RB_SURFREC_HDR;
}

#endif /* RB_SURFREC_H */
