/* SPDX-License-Identifier: MIT */
/* rb_surfsizes.h - 3bnd-en: diagnostics for the 1920x1080 follow candidates (no behaviour).
 *
 * Pure logic, shared by the plugin (kern_start.cpp) and tools/hosttest/surfres_test.c.
 *
 * WHY. Boot 761 (-rbgpu1080): the IOSurface hook saw 275 resources of 1920x1080 and staged
 * no follow candidate (fo_cands 0). This header carries three things the hook can record
 * without a pointer:
 *   1. the first failing reason per 1080p call (rb_ss_reject): RESBAD, or the rb_fo_shape code;
 *   2. the table of distinct (w, h, bpr, fmt) tuples seen at ANY size, with counts, published
 *      as blob RBSurfSizes (not withheld: it holds sizes and a format, no pointers);
 *   3. the decoder-facing blob layout (magic, count, overflow, then the rows).
 *
 * HOOK RULES. rb_ss_note is hook-safe: a linear scan of 16 rows, one increment or one write,
 * no allocation, no lock. A call that finds the table full counts in `over` and is not kept.
 */
#ifndef RB_SURFSIZES_H
#define RB_SURFSIZES_H

#include <stdint.h>
#include "rb_follow.h"

#define RB_SS_MAGIC      0x315a5353u   /* "SSZ1" */
#define RB_SS_N          16u           /* distinct tuples kept                    */
#define RB_SS_DW         5u            /* w, h, bpr, fmt, count                   */
#define RB_SS_BLOB_HDR   3u            /* magic, distinct, over                   */
#define RB_SS_BLOB_DW    (RB_SS_BLOB_HDR + RB_SS_N * RB_SS_DW)

/* First-failure classes for a 1920x1080 call (0 = no failure: shape passed, not RESBAD). */
#define RB_SS_REJ_NONE     0u
#define RB_SS_REJ_RESBAD   1u   /* the res pointer or its vtable could not be read          */
#define RB_SS_REJ_FMT      2u   /* rb_fo_shape: format is not followed (3bnd-eo: 'BGRA' at 1080p is)  */
#define RB_SS_REJ_SIZE     3u   /* rb_fo_shape: size is not the OTG1 size of this call     */
#define RB_SS_REJ_PITCH    4u   /* rb_fo_shape: bytes per row is not w * 4                 */
#define RB_SS_REJ_OTHER    5u   /* any other rb_fo_shape code (not reachable as written)   */
#define RB_SS_REJ_N        6u   /* array size, index 0 unused                              */

/* The reason a 1080p call failed to become a candidate. RESBAD is checked first, as the
 * staging gate checks it first; otherwise the first failing rb_fo_shape check. */
static inline uint32_t rb_ss_reject(uint32_t resbad, uint32_t shape) {
    if (resbad) return RB_SS_REJ_RESBAD;
    if (shape == RB_FO_OK) return RB_SS_REJ_NONE;
    if (shape == RB_FO_W_FMT) return RB_SS_REJ_FMT;
    if (shape == RB_FO_W_SIZE) return RB_SS_REJ_SIZE;
    if (shape == RB_FO_W_PITCH) return RB_SS_REJ_PITCH;
    return RB_SS_REJ_OTHER;
}

/* Record one call's (w, h, bpr, fmt). An existing row gets its count bumped; a new tuple
 * takes the next row while there is room; otherwise over is bumped. Returns the row, or
 * RB_SS_N when not kept. tab is RB_SS_N rows of RB_SS_DW dwords. */
static inline uint32_t rb_ss_note(uint32_t tab[][RB_SS_DW], uint32_t *n, uint32_t *over,
                                  uint32_t w, uint32_t h, uint32_t bpr, uint32_t fmt) {
    uint32_t i;
    const uint32_t cnt = *(volatile uint32_t *)n;   /* read once: callers race */
    for (i = 0u; i < cnt && i < RB_SS_N; i++) {
        if (tab[i][0] == w && tab[i][1] == h && tab[i][2] == bpr && tab[i][3] == fmt) {
            tab[i][4]++;
            return i;
        }
    }
    if (cnt >= RB_SS_N) {
        (*over)++;
        return RB_SS_N;
    }
    tab[cnt][0] = w;
    tab[cnt][1] = h;
    tab[cnt][2] = bpr;
    tab[cnt][3] = fmt;
    tab[cnt][4] = 1u;
    *n = cnt + 1u;
    return cnt;
}

/* The RBSurfSizes blob: magic, distinct rows, overflow count, then RB_SS_N rows of 5 dwords
 * (unused rows are zero). Returns the dword count written (RB_SS_BLOB_DW). */
static inline uint32_t rb_ss_blob(uint32_t *out, const uint32_t tab[][RB_SS_DW], uint32_t n,
                                  uint32_t over) {
    uint32_t i, j;
    out[0] = RB_SS_MAGIC;
    out[1] = n;
    out[2] = over;
    for (i = 0u; i < RB_SS_N; i++) {
        for (j = 0u; j < RB_SS_DW; j++)
            out[RB_SS_BLOB_HDR + i * RB_SS_DW + j] = (i < n) ? tab[i][j] : 0u;
    }
    return RB_SS_BLOB_DW;
}

#endif /* RB_SURFSIZES_H */
