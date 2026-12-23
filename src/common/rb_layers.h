/* SPDX-License-Identifier: MIT */
/* rb_layers.h - 3bnd-ey / 3bnd-ez: -rbgpupipe1, RBLayers: the read-only recorder of the IOSurface
 * resources the desktop composes from (any size in the bounds below, 'BGRA' or 'l10r'), with the
 * VRAM address each one resolves to.
 *
 * Pure logic. The kext (kern_start.cpp) calls rb_layers_stage from the IOSurface hook (3bnd-dj,
 * armed by -rbgpupipe1), rb_layers_note from the complete hook (3bnd-dr, armed by -rbgpufollow),
 * and on the refresh thread it reads each entry through the chain (the same reads as the follower,
 * rbgpu_chain_p1 / rbgpu_chain_p2 in kern_start.cpp) and publishes RBLayers (rb_layers_blob).
 * Nothing here writes a register. tools/hosttest/layers_test.c runs this file on the host.
 *
 * WHY. The follower (3bnd-dr, 3bnd-ep) stages only the sizes its OTG1 check accepts (1280x720 and
 * 1920x1080). The MSI desktop has layers of other sizes (1920x984, 1683x895, 1920x989, and a
 * 1920x30 menu bar, journal 3bnd-ex), so this records them.
 *
 * FILTER (3bnd-ez). Width 1024..4096 and height 16..2200. Icon-sized surfaces churned the ring
 * (3bnd-ey live: 1088 evictions) and are not counted here (ly_refused_size).
 *
 * RESOLVE (3bnd-ez). The chain's reads, then the segment: nonzero and high dword 0xf4 (the
 * carve-out). No OTG1 size, page-mask, alignment or range check: those are scanout rules for the
 * follower's candidate (rb_fo_chain, rb_follow.h), not for a layer that is only recorded.
 *
 * HOOK RULES. rb_layers_stage and rb_layers_note copy dwords, bump indices and counters. No
 * allocation, no log, no lock (the same rules as rb_follow.h).
 *
 * STALE ENTRIES. An entry is keyed by its resource pointer. A new resource at a held pointer
 * replaces the entry (counts restart, the address is unresolved until the refresh runs). A new
 * resource at a held pointer that the bounds refuse drops the held entry: the object there is no
 * longer the one recorded. Every refresh re-resolves every valid entry; a vtable change is STALE.
 * RESIDUAL RISK: a freed object whose memory is reused without a new IOSurface resource call is
 * not seen by the stage, and its address is re-resolved from whatever now sits there. A failing
 * step (RES, VT, P1, P2) marks an object that is gone or never was readable (journal 3bnd-ez).
 *
 * EVICTION. A full ring evicts the entry with the smallest last_seq: the last stage or complete
 * that touched it.
 */
#ifndef RB_LAYERS_H
#define RB_LAYERS_H

#include <stdint.h>
#include "rb_follow.h"

#define RB_LY_N            32u           /* ring entries                                   */
#define RB_LY_MAGIC        0x594c4252u   /* "RBLY" as bytes 52 42 4c 59 (little endian)    */
#define RB_LY_VER          1u
#define RB_LY_HDR_DW       6u            /* magic, ver, seq lo, seq hi, valid, ring size   */
#define RB_LY_ENT_DW       12u           /* per entry, see rb_layers_blob                  */
#define RB_LY_BLOB_DW      (RB_LY_HDR_DW + RB_LY_N * RB_LY_ENT_DW)
#define RB_LAYERS_PUB_BIT  17u           /* rbgpu_pub_run mask bit (16 H1ADDR)             */
#define RB_LY_SZ_N         8u            /* distinct sizes counted (diagnostics)           */
#define RB_LY_TOP          6u            /* sizes named in the diag keys ly_sz_<w>x<h>     */
#define RB_LY_MIN_W        1024u         /* bounds on one call (3bnd-ez: the desktop layers) */
#define RB_LY_MIN_H        16u           /* keeps the 1920x30 menu bar                      */
#define RB_LY_MAX_W        4096u
#define RB_LY_MAX_H        2200u
#define RB_LY_PITCH_SLACK  4096u         /* bytes per row: w * 4 .. w * 4 + 4096           */
#define RB_LY_HI_CARVE     0xf4u         /* the carve-out high dword (0xf4_00000000..)     */

/* Refusal reasons (rb_layers_refuse). Index into rb_ly_stat.refused. */
#define RB_LY_REF_NONE     0u
#define RB_LY_REF_RES      1u            /* res pointer is 0                               */
#define RB_LY_REF_SIZE     2u            /* width or height outside the bounds             */
#define RB_LY_REF_FMT      3u            /* not 'BGRA' and not 'l10r'                      */
#define RB_LY_REF_PITCH    4u            /* bytes per row outside w * 4 .. w * 4 + slack   */
#define RB_LY_REF_N        5u

/* Resolve codes (the resolved field; blob dword 11). 0 = not resolved yet. The failing codes name
 * the chain step that stopped: RES = the resource object (vtable and p1 pointer, 0x80 bytes),
 * VT = the vtable word is zero, P1 = the p1 object (0x128 bytes) or its pointer, P2 = the p2
 * object (0x30 bytes) or its pointer, SEG = the segment is zero or its high dword is not 0xf4. */
#define RB_LY_R_PENDING    0u
#define RB_LY_R_OK         1u
#define RB_LY_R_STALE      2u            /* the vtable changed since the stage              */
#define RB_LY_R_RES        3u
#define RB_LY_R_VT         4u
#define RB_LY_R_P1         5u
#define RB_LY_R_P2         6u
#define RB_LY_R_SEG        7u
#define RB_LY_R_N          8u

struct rb_ly_ent {
    uint64_t res;        /* IOAccelResource2 pointer (0 = not used)                        */
    uint64_t vt;         /* its vtable pointer at the stage                                */
    uint64_t first_seq;  /* sequence of the stage that took this pointer (restarts on reuse) */
    uint64_t last_seq;   /* sequence of the last stage or complete                          */
    uint32_t used, w, h, bpr, fmt, ncomp;
    uint32_t resolved;   /* RB_LY_R_*, set by the refresh                                  */
    uint32_t lo, hi;     /* segment address when resolved == RB_LY_R_OK                    */
};

struct rb_ly_sz {
    uint32_t w, h, count;
};

/* The counters and the distinct-size table. Written by the hook and the refresh (no lock:
 * the counters are diagnostics, a racy increment at worst miscounts by one). */
struct rb_ly_stat {
    uint64_t seen;                       /* stage calls, every size and format               */
    uint32_t refused[RB_LY_REF_N];       /* refusals by reason                               */
    uint32_t staged, evict, dropped;     /* entries taken, evicted, dropped by a refusal     */
    uint32_t sz_n, sz_over;              /* distinct sizes kept, calls whose size was not kept */
    struct rb_ly_sz sz[RB_LY_SZ_N];
};

/* The bounds on one call. Returns RB_LY_REF_NONE when the call is staged. */
static inline uint32_t rb_layers_refuse(uint64_t res, uint64_t w, uint64_t h, uint64_t bpr,
                                        uint32_t fmt) {
    if (res == 0u) return RB_LY_REF_RES;
    if (w < RB_LY_MIN_W || h < RB_LY_MIN_H || w > RB_LY_MAX_W || h > RB_LY_MAX_H)
        return RB_LY_REF_SIZE;
    if (fmt != RB_FO_PIXFMT && fmt != RB_FO_PIXFMT_BGRA) return RB_LY_REF_FMT;
    if (bpr < w * RB_PIPE1_BPP || bpr > w * RB_PIPE1_BPP + RB_LY_PITCH_SLACK) return RB_LY_REF_PITCH;
    return RB_LY_REF_NONE;
}

/* Index of the used entry with this pointer in r[0..n), or n. */
static inline uint32_t rb_layers_find(const struct rb_ly_ent *r, uint32_t n, uint64_t res) {
    uint32_t i;
    if (res == 0u) return n;
    for (i = 0u; i < n; i++) {
        if (r[i].used && r[i].res == res) return i;
    }
    return n;
}

/* Clears every used entry at this pointer (a new object there replaces it). Returns the count. */
static inline uint32_t rb_layers_drop(struct rb_ly_ent *r, uint32_t n, uint64_t res) {
    uint32_t i, k = 0u;
    if (res == 0u) return 0u;
    for (i = 0u; i < n; i++) {
        if (r[i].used && r[i].res == res) { r[i].used = 0u; k++; }
    }
    return k;
}

/* Counts one call's size in the distinct-size table (all calls, refused or not). */
static inline void rb_layers_sz_note(struct rb_ly_stat *st, uint64_t w, uint64_t h) {
    uint32_t i;
    if (w > 0xffffffffu || h > 0xffffffffu) { st->sz_over++; return; }
    const uint32_t cnt = *(volatile uint32_t *)&st->sz_n;   /* read once: callers race */
    for (i = 0u; i < cnt && i < RB_LY_SZ_N; i++) {
        if (st->sz[i].w == (uint32_t)w && st->sz[i].h == (uint32_t)h) { st->sz[i].count++; return; }
    }
    if (cnt >= RB_LY_SZ_N) { st->sz_over++; return; }
    st->sz[cnt].w = (uint32_t)w;
    st->sz[cnt].h = (uint32_t)h;
    st->sz[cnt].count = 1u;
    st->sz_n = cnt + 1u;
}

/* Stage one IOSurface resource call (the hook). A held entry at this pointer is updated in place
 * (a new object: its counts restart). Otherwise the first free slot, else the entry with the
 * smallest last_seq is evicted. A refused call drops any held entry at its pointer. seq is the
 * one global sequence (stage and complete share it). Returns the slot, or n when refused or the
 * arguments are not valid (then nothing is counted and nothing is written). */
static inline uint32_t rb_layers_stage(struct rb_ly_ent *r, uint32_t n, struct rb_ly_stat *st,
                                       uint64_t *seq, uint64_t res, uint64_t vt,
                                       uint64_t w, uint64_t h, uint64_t bpr, uint32_t fmt) {
    uint32_t why, slot, i, oldest;
    uint64_t oldest_seq = 0u;
    if (r == NULL || st == NULL || seq == NULL || n == 0u || n > RB_LY_N) return n;
    st->seen++;
    rb_layers_sz_note(st, w, h);
    why = rb_layers_refuse(res, w, h, bpr, fmt);
    if (why != RB_LY_REF_NONE) {
        st->refused[why]++;
        st->dropped += rb_layers_drop(r, n, res);
        return n;
    }
    *seq = *seq + 1u;
    slot = rb_layers_find(r, n, res);
    if (slot == n) {
        for (i = 0u; i < n; i++) {
            if (!r[i].used) { slot = i; break; }
        }
    }
    if (slot == n) {
        oldest = n;
        for (i = 0u; i < n; i++) {
            if (oldest == n || r[i].last_seq < oldest_seq) { oldest = i; oldest_seq = r[i].last_seq; }
        }
        slot = oldest;
        st->evict++;
    }
    if (slot >= n) return n;
    r[slot].res = res;
    r[slot].vt = vt;
    r[slot].first_seq = *seq;
    r[slot].last_seq = *seq;
    r[slot].used = 1u;
    r[slot].w = (uint32_t)w;
    r[slot].h = (uint32_t)h;
    r[slot].bpr = (uint32_t)bpr;
    r[slot].fmt = fmt;
    r[slot].ncomp = 0u;
    r[slot].resolved = RB_LY_R_PENDING;
    r[slot].lo = 0u;
    r[slot].hi = 0u;
    st->staged++;
    return slot;
}

/* The complete hook: a held entry at this pointer gets the next sequence and one more complete.
 * Returns 1 for a held entry, 0 otherwise. Same rules as rb_fo_note (rb_follow.h). */
static inline uint32_t rb_layers_note(struct rb_ly_ent *r, uint32_t n, uint64_t *seq, uint64_t res) {
    uint32_t i;
    if (r == NULL || seq == NULL || n == 0u || n > RB_LY_N) return 0u;
    i = rb_layers_find(r, n, res);
    if (i >= n) return 0u;
    *seq = *seq + 1u;
    r[i].last_seq = *seq;
    r[i].ncomp++;
    return 1u;
}

/* The verdict for one entry (3bnd-ez). read_fail is 0 when the kernel read the whole chain, or
 * the failing step (RB_LY_R_RES, RB_LY_R_P1, RB_LY_R_P2) from the shared chain reads. vt_now is
 * the vtable word now, seg the p2 segment. Checks in order: the step; the vtable (zero, then
 * changed since the stage: STALE); the segment (nonzero, high dword 0xf4). No size, page-mask,
 * alignment or OTG1 check. On RB_LY_R_OK, *lo and *hi hold the segment address; otherwise both
 * are 0. */
static inline uint32_t rb_layers_resolve(const struct rb_ly_ent *e, uint32_t read_fail,
                                         uint64_t vt_now, uint64_t seg,
                                         uint32_t *lo, uint32_t *hi) {
    if (lo == NULL || hi == NULL) return RB_LY_R_PENDING;
    *lo = 0u; *hi = 0u;
    if (e == NULL) return RB_LY_R_PENDING;
    if (read_fail != 0u) return read_fail;
    if (vt_now == 0u) return RB_LY_R_VT;
    if (vt_now != e->vt) return RB_LY_R_STALE;
    if (seg == 0u || (seg >> 32) != (uint64_t)RB_LY_HI_CARVE) return RB_LY_R_SEG;
    *lo = (uint32_t)seg;
    *hi = RB_LY_HI_CARVE;
    return RB_LY_R_OK;
}

/* Up to k indices of the most counted sizes, most first (ties keep the lower index). Returns
 * how many were written. */
static inline uint32_t rb_layers_sz_top(const struct rb_ly_stat *st, uint32_t *idx, uint32_t k) {
    uint32_t got = 0u, g, i, best, chosen = 0u;
    if (st == NULL || idx == NULL) return 0u;
    for (g = 0u; g < k; g++) {
        best = RB_LY_SZ_N;
        for (i = 0u; i < st->sz_n && i < RB_LY_SZ_N; i++) {
            if ((chosen >> i) & 1u) continue;
            if (st->sz[i].count == 0u) continue;
            if (best == RB_LY_SZ_N || st->sz[i].count > st->sz[best].count) best = i;
        }
        if (best == RB_LY_SZ_N) break;
        idx[got++] = best;
        chosen |= 1u << best;
    }
    return got;
}

/* The RBLayers blob: header (magic, ver, seq lo, seq hi, valid count, ring size), then
 * RB_LY_N entries of RB_LY_ENT_DW dwords: res lo, res hi, w, h, bpr, fmt, ncomp, first_seq lo,
 * last_seq lo, lo, hi, resolved (the verdict; a failing verdict is the step that failed). Unused
 * entries are all zero. The vtable is not in the blob. Returns the dword count, or 0 when out or
 * cap is not usable. */
static inline uint32_t rb_layers_blob(uint32_t *out, uint32_t cap, const struct rb_ly_ent *r,
                                      uint32_t n, uint64_t seq) {
    uint32_t i, k, valid = 0u, *e;
    if (out == NULL || r == NULL || n != RB_LY_N || cap < RB_LY_BLOB_DW) return 0u;
    for (i = 0u; i < n; i++) {
        if (r[i].used) valid++;
    }
    out[0] = RB_LY_MAGIC;
    out[1] = RB_LY_VER;
    out[2] = (uint32_t)seq;
    out[3] = (uint32_t)(seq >> 32);
    out[4] = valid;
    out[5] = n;
    for (i = 0u; i < n; i++) {
        e = out + RB_LY_HDR_DW + i * RB_LY_ENT_DW;
        for (k = 0u; k < RB_LY_ENT_DW; k++) e[k] = 0u;
        if (!r[i].used) continue;
        e[0] = (uint32_t)r[i].res;
        e[1] = (uint32_t)(r[i].res >> 32);
        e[2] = r[i].w;
        e[3] = r[i].h;
        e[4] = r[i].bpr;
        e[5] = r[i].fmt;
        e[6] = r[i].ncomp;
        e[7] = (uint32_t)r[i].first_seq;
        e[8] = (uint32_t)r[i].last_seq;
        e[9] = r[i].lo;
        e[10] = r[i].hi;
        e[11] = r[i].resolved;
    }
    return RB_LY_BLOB_DW;
}

#endif /* RB_LAYERS_H */
