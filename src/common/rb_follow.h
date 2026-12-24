/* SPDX-License-Identifier: MIT */
/* rb_follow.h - 3bnd-dr: -rbgpufollow, the HUBP1 newest-buffer follow (needs -rbgpupipe1).
 *
 * Pure logic. The kext (kern_start.cpp) owns the reads, the hook routes and the writes;
 * tools/hosttest/follow_test.c runs every function here on the host.
 *
 * WHAT IT DOES. The external (1280x720) has two l10r IOSurfaces (3bnd-dj, 3bnd-dp). WindowServer
 * draws into them and submits no flip, so HUBP1 keeps one address. This follow picks the
 * candidate whose AMDAccelResource::complete ran most recently (the hook stages only: it
 * compares the pointer with the candidate list and bumps a sequence number) and, on the refresh
 * thread, reads its VRAM segment through the chain (3bnd-dp):
 *     res +0x70 -> p1 (p1 +0x40 = alloc size, must be 1280*720*4)
 *     p1 +0x118 -> p2 (p2 +0x20 = segment address 0xf4_<lo>, p2 +0x28 = 0xfff)
 * and writes HUBP1 only when the chosen segment differs from HUBP1 now.
 *
 * REFUSE, NEVER GUESS. Any failed check on the newest candidate refuses the whole follow for
 * that refresh (no fallback to an older buffer). A stale candidate (its vtable changed, or its
 * size is no longer the frame) is dropped. Pipe 0 is never written: every write goes through
 * rb_pipe1_dw_ok (the pipe-1 table in rb_pipe1.h, which has no pipe-0 dword).
 *
 * TILING. Not read from the kernel. The follow assumes linear (rb_pipe1.h tile_known = 1), as
 * measured for these surfaces in 3bnd-de. The diag key fo_tile_assumed says so.
 *
 * HOOK RULES. rb_fo_stage runs from the IOSurface hook (3bnd-dj), rb_fo_note from the complete
 * hook. Both only read and write dwords and bump counters: no allocation, no log, no lock.
 * A racy read at worst orders two completions wrongly for one call; the refresh verifies the
 * chain before any write.
 */
#ifndef RB_FOLLOW_H
#define RB_FOLLOW_H

#include <stdint.h>
#include "rb_pipe1.h"

#define RB_FO_N            8u        /* BGRA candidate ring (slots 0..RB_FO_N-1)        */
/* 3bnd-eq: the 'l10r' ring, its own slots after the BGRA ring in the candidate array. BGRA
 * traffic is staged into the first RB_FO_N slots only, so it can never overwrite an 'l10r'. */
#define RB_FO_L10R_N       4u
#define RB_FO_ALL          (RB_FO_N + RB_FO_L10R_N)   /* the whole candidate array     */
#define RB_FO_RES_BYTES    0x80u     /* res: vtable qword +0x00, p1 qword +0x70         */
#define RB_FO_P1_BYTES     0x128u    /* p1: alloc size +0x40, p2 qword +0x118            */
#define RB_FO_P2_BYTES     0x30u     /* p2: segment +0x20, mask +0x28                    */
#define RB_FO_R_P1         0x70u
#define RB_FO_P1_SIZE      0x40u
#define RB_FO_P1_P2        0x118u
#define RB_FO_P2_SEG       0x20u
#define RB_FO_P2_MASK      0x28u
#define RB_FO_MASK_OK      0xfffull  /* page mask of one segment */
#define RB_FO_PIXFMT       RB_PIPE1_PIXFMT
#define RB_FO_PIXFMT_BGRA  RB_PIPE1_PIXFMT_BGRA   /* 3bnd-eo: 8-bit, 1920x1080 only */
#define RB_FO_FRAME_BYTES  (RB_PIPE1_MEAS_W * RB_PIPE1_MEAS_H * RB_PIPE1_BPP)   /* 0x384000 */

/* Why codes: the refresh's verdict (diag fo_why) and the boot-time arm (fo_boot_why). */
enum rb_fo_why {
    RB_FO_OK        = 0,
    RB_FO_W_DISARMED = 1,  /* no -rbgpufollow, stock boot, or -rbgpupipe1 absent        */
    RB_FO_W_DIAL    = 2,   /* the RBGPUFollow dial is 0                                */
    RB_FO_W_NOROUTE = 3,   /* the complete hook is not routed (or the surface route)    */
    RB_FO_W_NOPIPE  = 4,   /* pipe 1 not in its bring-up stage, or the preflight failed */
    RB_FO_W_NOCAND  = 5,   /* no candidate resource staged                              */
    RB_FO_W_NOSEQ   = 6,   /* the newest candidate has never completed                    */
    RB_FO_W_READ    = 7,   /* a kernel read of the chain failed (stale pointer or fault) */
    RB_FO_W_SIZE    = 8,   /* p1 alloc size is not 1280x720x4                            */
    RB_FO_W_SEG     = 9,   /* segment mask, zero, or high dword is not the carve-out     */
    RB_FO_W_FMT     = 10,  /* not 'l10r' (720p or 1080p), nor 'BGRA' at 1080p (3bnd-eo)    */
    RB_FO_W_PITCH   = 11,  /* the candidate's bytes per row is not 1280 * 4                */
    RB_FO_W_ADDR    = 12,  /* rb_pipe1_addr_check refused (alignment or range)           */
    RB_FO_W_NOSYM   = 13,  /* AMDAccelResource::complete not solved                       */
    RB_FO_W_PRO     = 14,  /* complete prologue or text range not as expected             */
    RB_FO_W_ROUTE   = 15,  /* routeMultiple refused                                       */
    RB_FO_W_WRITE   = 16,  /* a pipe-1 write was refused or failed (stage 3)               */
    RB_FO_W_SELOOB  = 17   /* 3bnd-ep: sel k is above the accepted distinct count (or > RB_FO_N) */
};

struct rb_fo_cand {
    uint64_t res;      /* IOAccelResource2 pointer (from the IOSurface hook)       */
    uint64_t vt;       /* its vtable pointer when staged                          */
    uint64_t seq;      /* global sequence of its last complete (0 = never)        */
    uint32_t used, fmt, bpr, w, h;
    uint32_t ncomp;    /* complete calls seen for this candidate                  */
    uint64_t stg;      /* 3bnd-eq: l10r ring staging order (newest = largest)     */
};

/* 3bnd-eo: the hardware format word of a candidate's format (the same 7-bit enum for the HUBP1
 * DCSURF_SURFACE_CONFIG and the CNVC_CFG1 format, rb_pipe1.h). 0 when the format is not followed. */
static inline uint32_t rb_fo_fmt_val(uint32_t fmt) {
    if (fmt == RB_FO_PIXFMT) return RB_P1_FMT_VAL;
    if (fmt == RB_FO_PIXFMT_BGRA) return RB_P1_FMT_BGRA;
    return 0u;
}

/* The candidate shape (the IOSurface facts the hook read): 'l10r' at 720p or 1080p, or (3bnd-eo)
 * 'BGRA' at 1080p only, the OTG1 size (1280x720 or 1920x1080 under -rbgpu1080), bytes per row
 * w * 4. Returns RB_FO_OK, or the refusal. */
static inline uint32_t rb_fo_shape(uint32_t fmt, uint32_t bpr, uint32_t w, uint32_t h,
                                   uint32_t want_w, uint32_t want_h) {
    const int is720  = (w == RB_PIPE1_MEAS_W && h == RB_PIPE1_MEAS_H);
    /* 3bnd-ht: "big" is 1080p or 1440p. A 1440p want exists only under -rbgpu1440. */
    const int is_big = (int)rb_pipe1_big_ok(w, h, 1u, 1u);
    const int want_big = (int)rb_pipe1_big_ok(want_w, want_h, 1u, 1u);
    if (fmt != RB_FO_PIXFMT && !(fmt == RB_FO_PIXFMT_BGRA && is_big && want_big)) return RB_FO_W_FMT;
    /* 3bnd-dy: the candidate must be the OTG1 size (want), and that size must be one of the two
     * supported ones. The pitch is the surface's own bytes per row, checked against the width. */
    if (w != want_w || h != want_h) return RB_FO_W_SIZE;
    if (!is720 && !is_big) return RB_FO_W_SIZE;
    if (bpr != w * RB_PIPE1_BPP) return RB_FO_W_PITCH;
    return RB_FO_OK;
}

/* The complete prologue of AMDAccelResource::complete (25G342): push rbp; mov rbp,rsp. */
static inline int rb_fo_prologue_ok(const uint8_t *p) {
    if (p == 0) return 0;
    return p[0] == 0x55u && p[1] == 0x48u && p[2] == 0x89u && p[3] == 0xe5u;
}

/* Stage a candidate from the IOSurface hook. A candidate already held for this pointer is
 * updated (its sequence restarts: the pointer was reused for a new resource). Otherwise the
 * first free slot, else the least recently completed one. Returns the slot, or n. */
static inline uint32_t rb_fo_stage(struct rb_fo_cand *c, uint32_t n, uint64_t res, uint64_t vt,
                                   uint32_t fmt, uint32_t bpr, uint32_t w, uint32_t h) {
    uint32_t i, slot = n, oldest = n;
    uint64_t oldest_seq = 0;
    if (res == 0u) return n;
    for (i = 0u; i < n; i++) {
        if (c[i].used && c[i].res == res) { slot = i; break; }
    }
    if (slot == n) {
        for (i = 0u; i < n; i++) {
            if (!c[i].used) { slot = i; break; }
        }
    }
    if (slot == n) {
        for (i = 0u; i < n; i++) {
            if (oldest == n || c[i].seq < oldest_seq) { oldest = i; oldest_seq = c[i].seq; }
        }
        slot = oldest;
    }
    if (slot >= n) return n;
    c[slot].res = res;
    c[slot].vt = vt;
    c[slot].seq = 0u;
    c[slot].ncomp = 0u;
    c[slot].fmt = fmt;
    c[slot].bpr = bpr;
    c[slot].w = w;
    c[slot].h = h;
    c[slot].used = 1u;
    return slot;
}

/* 3bnd-eq: index of the held candidate with this pointer in c[0..n), or n. */
static inline uint32_t rb_fo_find(const struct rb_fo_cand *c, uint32_t n, uint64_t res) {
    uint32_t i;
    if (res == 0u) return n;
    for (i = 0u; i < n; i++) {
        if (c[i].used && c[i].res == res) return i;
    }
    return n;
}

/* 3bnd-eq: a new resource exists at this address, so any held entry with the pointer is gone
 * (the old object was freed). Clears it and returns the count. Only the hook calls it. */
static inline uint32_t rb_fo_drop_res(struct rb_fo_cand *c, uint32_t n, uint64_t res) {
    uint32_t i, k = 0u;
    if (res == 0u) return 0u;
    for (i = 0u; i < n; i++) {
        if (c[i].used && c[i].res == res) { c[i].used = 0u; k++; }
    }
    return k;
}

/* 3bnd-eq: stage an 'l10r' into its own ring r[0..n) (n = RB_FO_L10R_N). A held entry for the
 * same pointer is replaced in place (a newer 'l10r' at that address: its sequence restarts).
 * Otherwise the first free slot. Otherwise the least recently completed entry is overwritten
 * (never-completed entries count as least recent) and *evict is 1. BGRA never reaches this
 * ring, so no BGRA traffic can evict an entry. stgseq is the ring's staging counter. Returns
 * the slot, or n. */
static inline uint32_t rb_fo_l10r_stage(struct rb_fo_cand *r, uint32_t n, uint64_t *stgseq,
                                        uint64_t res, uint64_t vt, uint32_t bpr, uint32_t w,
                                        uint32_t h, uint32_t *evict) {
    uint32_t i, slot, oldest = n;
    uint64_t oldest_seq = 0;
    *evict = 0u;
    if (res == 0u) return n;
    slot = rb_fo_find(r, n, res);
    if (slot == n) {
        for (i = 0u; i < n; i++) {
            if (!r[i].used) { slot = i; break; }
        }
    }
    if (slot == n) {
        for (i = 0u; i < n; i++) {
            if (oldest == n || r[i].seq < oldest_seq) { oldest = i; oldest_seq = r[i].seq; }
        }
        slot = oldest;
        *evict = 1u;
    }
    if (slot >= n) return n;
    *stgseq = *stgseq + 1u;
    r[slot].res = res;
    r[slot].vt = vt;
    r[slot].seq = 0u;
    r[slot].ncomp = 0u;
    r[slot].fmt = RB_FO_PIXFMT;
    r[slot].bpr = bpr;
    r[slot].w = w;
    r[slot].h = h;
    r[slot].used = 1u;
    r[slot].stg = *stgseq;
    return slot;
}

/* The complete hook: if res is a held candidate, stamp it with the next sequence number.
 * gseq is the one global counter. Returns 1 for a candidate. */
static inline uint32_t rb_fo_note(struct rb_fo_cand *c, uint32_t n, uint64_t *gseq, uint64_t res) {
    uint32_t i;
    for (i = 0u; i < n; i++) {
        if (c[i].used && c[i].res == res) {
            *gseq = *gseq + 1u;
            c[i].seq = *gseq;
            c[i].ncomp++;
            return 1u;
        }
    }
    return 0u;
}

/* Index of the used candidate with the largest sequence, or n when none is used. Ties keep
 * the lower index (both zero means nothing has completed: the caller refuses with NOSEQ). */
static inline uint32_t rb_fo_newest(const struct rb_fo_cand *c, uint32_t n) {
    uint32_t i, best = n;
    for (i = 0u; i < n; i++) {
        if (!c[i].used) continue;
        if (best == n || c[i].seq > c[best].seq) best = i;
    }
    return best;
}

/* 1 when the candidate is no longer the frame it was staged as: its vtable changed (freed or
 * reused as another class) or its allocation size is not the frame. The caller drops it. */
static inline uint32_t rb_fo_stale(uint64_t vt_then, uint64_t vt_now, uint64_t alloc, uint64_t frame) {
    if (vt_then != vt_now) return 1u;
    return alloc != frame ? 1u : 0u;
}

/* 3bnd-el: stale against the candidate's own frame (its staged size), not the OTG1 size. A
 * 1920x1080 candidate is kept while the OTG1 size is 1280x720 (it waits for its size). */
static inline uint32_t rb_fo_stale_cand(const struct rb_fo_cand *c, uint64_t vt_now, uint64_t alloc) {
    return rb_fo_stale(c->vt, vt_now, alloc, (uint64_t)c->w * c->h * RB_PIPE1_BPP);
}

/* 3bnd-el: the newest held candidate of the OTG1 size (want_w x want_h). Candidates of another
 * size stay held and are not followed. Returns n when none has the want size. */
static inline uint32_t rb_fo_newest_want(const struct rb_fo_cand *c, uint32_t n,
                                         uint32_t want_w, uint32_t want_h) {
    uint32_t i, best = n;
    for (i = 0u; i < n; i++) {
        if (!c[i].used || c[i].w != want_w || c[i].h != want_h) continue;
        if (best == n || c[i].seq > c[best].seq) best = i;
    }
    return best;
}

/* 3bnd-el: held candidates of one size (diag fo_cand_1080 counts 1920x1080). */
static inline uint32_t rb_fo_count_size(const struct rb_fo_cand *c, uint32_t n,
                                        uint32_t w, uint32_t h) {
    uint32_t i, k = 0u;
    for (i = 0u; i < n; i++) {
        if (c[i].used && c[i].w == w && c[i].h == h) k++;
    }
    return k;
}

/* 3bnd-ey: the address step of the chain, for a w x h 'l10r' or BGRA frame of any size. The
 * allocation size (p1 +0x40), the segment mask (p2 +0x28), the segment (p2 +0x20) and the
 * carve-out high dword decide it; no geometry and no shape. rb_fo_chain runs it after the
 * OTG1 shape check, so the follower's verdicts are the same as before. On RB_FO_OK, *lo and
 * *hi hold the segment address. */
static inline uint32_t rb_fo_addr_of(uint64_t size, uint64_t mask, uint64_t seg, uint32_t carve_hi,
                                     uint32_t w, uint32_t h, uint32_t *lo, uint32_t *hi) {
    const uint64_t frame = (uint64_t)w * h * RB_PIPE1_BPP;
    *lo = 0u; *hi = 0u;
    if (size != frame) return RB_FO_W_SIZE;
    if (mask != RB_FO_MASK_OK) return RB_FO_W_SEG;
    if (seg == 0u || carve_hi == 0u || (seg >> 32) != (uint64_t)carve_hi) return RB_FO_W_SEG;
    *lo = (uint32_t)seg;
    *hi = carve_hi;
    if (rb_pipe1_addr_frame(*lo, *hi, carve_hi, frame) != RB_P1_A_OK) return RB_FO_W_ADDR;
    return RB_FO_OK;
}

/* The chain verdict for one candidate, given the values the kernel read. carve_hi is pipe 0's
 * address high dword (read live). On RB_FO_OK, *lo and *hi hold the segment address. */
static inline uint32_t rb_fo_chain(uint64_t size, uint64_t mask, uint64_t seg, uint32_t carve_hi,
                                   const struct rb_pipe1_geom *g, uint32_t fmt, uint32_t bpr,
                                   uint32_t w, uint32_t h, uint32_t *lo, uint32_t *hi) {
    uint32_t why;
    *lo = 0u; *hi = 0u;
    if (!g->measured) return RB_FO_W_NOPIPE;
    why = rb_fo_shape(fmt, bpr, w, h, g->hact, g->vact);
    if (why != RB_FO_OK) return why;
    return rb_fo_addr_of(size, mask, seg, carve_hi, w, h, lo, hi);
}

/* The arm verdict: every condition the refresh and the hooks need, in order. */
static inline uint32_t rb_fo_arm(uint32_t want, uint32_t pipe1, uint32_t stock, uint32_t routed) {
    if (!want || !pipe1 || stock) return RB_FO_W_DISARMED;
    if (!routed) return RB_FO_W_NOROUTE;
    return RB_FO_OK;
}

/* 3bnd-eo: the format pair the follow writes for the candidate it follows. val is the word for
 * that candidate (rb_fo_fmt_val; never 0 here, rb_fo_chain's shape check guarantees it). cur is
 * the word the pair was last written with (0 = never written, or lost). need forces the pair
 * (stage 0 re-apply, or a marked-lost format). The pair follows the candidate, so a switch from
 * an 8-bit candidate to an l10r one (or back) rewrites it even at the same address. */
struct rb_fo_fmt {
    uint32_t val, cur, need;
    uint32_t flip;   /* 3bnd-ev: RBGPUFollowFlip, 1 = OR RB_P1_FMT_VFLIP into the HUBP1 word */
};

/* 3bnd-ev: the HUBP1 format word the follower writes: the format, with the vertical flip when the
 * flip dial is on. The DPP word is always the bare format (rb_fo_plan). 0 stays 0 (not followed). */
static inline uint32_t rb_fo_fmt_word(const struct rb_fo_fmt *f) {
    return (f->flip && f->val != 0u) ? (f->val | RB_P1_FMT_VFLIP) : f->val;
}

/* 3bnd-ev: the only HUBP1 format words the follower may write, exact values: 0x8 and 0xa, each
 * alone or with the vertical flip 0x600 (0x608, 0x60a). Anything else (0x1608, 0x300, ...) is refused. */
static inline uint32_t rb_fo_hubp_word_ok(uint32_t w) {
    return (w == 0x8u || w == 0xau || w == 0x608u || w == 0x60au) ? 1u : 0u;
}

/* 1 when the format pair must be written: forced, or the last written word is not this candidate's. */
static inline uint32_t rb_fo_fmt_stale(const struct rb_fo_fmt *f) {
    return (f->need || f->cur != rb_fo_fmt_word(f)) ? 1u : 0u;
}

/* 3bnd-ev: RBGPUFollowFlip. 0 off, 1 on (the default). Other values are refused (returns 1). */
static inline uint32_t rb_fo_flip_dial(uint32_t *flip, uint32_t v) {
    if (v > 1u) return 1u;
    *flip = v;
    return 0u;
}

/* The word the plan writes to one format register (0 when the plan has none). */
static inline uint32_t rb_fo_plan_word(const struct rb_pipe1_w *o, uint32_t n, uint32_t dw) {
    uint32_t i;
    for (i = 0u; i < n; i++) {
        if (o[i].dw == dw) return o[i].val;
    }
    return 0u;
}

/* The writes for one follow step, in the order the hardware needs: format pair (only with a
 * surface change, or when the format pair is stale, rb_fo_fmt_stale), pitch (when HUBP1 holds
 * another), then the surface high and low dwords (MPCC top once, on the first surface write).
 * Returns the count; 0 means nothing to write. Every dword is in the pipe-1 table (rb_pipe1_dw_ok). */
static inline uint32_t rb_fo_plan(uint32_t lo, uint32_t hi, uint32_t cur_lo, uint32_t cur_hi,
                                  uint32_t first, const struct rb_fo_fmt *f, uint32_t pitch_m1,
                                  uint32_t cur_pitch, struct rb_pipe1_w *o, uint32_t cap) {
    const uint32_t surf = (lo != cur_lo || hi != cur_hi) ? 1u : 0u;
    const uint32_t pitch = (cur_pitch != pitch_m1) ? 1u : 0u;
    const uint32_t fmt = (surf || rb_fo_fmt_stale(f)) ? 1u : 0u;
    const uint32_t need = (fmt ? 2u : 0u) + (pitch ? 1u : 0u) + (surf ? (first ? 3u : 2u) : 0u);
    uint32_t n = 0u;
    if (!surf && !pitch && !fmt) return 0u;
    if (need > cap) return 0u;
    /* 3bnd-ev: a HUBP1 word outside the allowed set is refused: nothing is written. */
    if (fmt && !rb_fo_hubp_word_ok(rb_fo_fmt_word(f))) return 0u;
    if (fmt) {
        o[n].dw = RB_P1_FMT_DPP;  o[n].val = f->val; n++;
        o[n].dw = RB_P1_FMT_HUBP; o[n].val = rb_fo_fmt_word(f); n++;
    }
    if (pitch) {
        o[n].dw = RB_P1_HUBP1_PITCH; o[n].val = pitch_m1; n++;
    }
    if (surf) {
        o[n].dw = RB_P1_HUBP1_HI; o[n].val = hi; n++;
        o[n].dw = RB_P1_HUBP1_LO; o[n].val = lo; n++;
        if (first) { o[n].dw = RB_P1_MPCC1_TOP; o[n].val = 1u; n++; }
    }
    return n;
}

/* The dial (RBGPUFollow): 0 disarms, 1 re-arms when the complete hook is routed. Returns 1
 * when a value is refused. disarm is the state the refresh reads (1 = off). */
static inline uint32_t rb_fo_dial(uint32_t *disarm, uint32_t routed, uint32_t v) {
    if (v == 0u) { *disarm = 1u; return 0u; }
    if (v != 1u) return 1u;
    if (!routed) return 1u;
    *disarm = 0u;
    return 0u;
}

/* 3bnd-ep: the selection dials. RBGPUFollowFmt filters the candidates by format, RBGPUFollowSel
 * picks one. sel 0 = the newest (the 3bnd-dr refusal rule applies to it); sel k >= 1 = the k-th
 * newest distinct accepted candidate. Accepted = the chain verdict is RB_FO_OK; distinct = by the
 * segment address the chain gave (two candidates on one address are one buffer). Ranking uses
 * completion order (seq), so a candidate that never completed is accepted but cannot be ranked.
 * The fmt dial values double as the format filter: RB_FO_FMT_L10R keeps 'l10r' only, BGRA 'BGRA'. */
#define RB_FO_FMT_AUTO  0u
#define RB_FO_FMT_L10R  1u
#define RB_FO_FMT_BGRA  2u
#define RB_FO_SEL_MAX   RB_FO_N

/* Stores v and returns 0, or returns 1 and leaves *sel as it was (v above the ring). */
static inline uint32_t rb_fo_sel_dial(uint32_t *sel, uint32_t v) {
    if (v > RB_FO_SEL_MAX) return 1u;
    *sel = v;
    return 0u;
}

/* Stores v and returns 0, or returns 1 for a value that is not auto, l10r or bgra. */
static inline uint32_t rb_fo_fmt_dial(uint32_t *fmt, uint32_t v) {
    if (v > RB_FO_FMT_BGRA) return 1u;
    *fmt = v;
    return 0u;
}

/* 1 when candidate i is held at the want size and passes the fmt dial (no chain verdict). */
static inline uint32_t rb_fo_pool(const struct rb_fo_cand *c, uint32_t i, uint32_t want_w,
                                  uint32_t want_h, uint32_t dial) {
    if (!c[i].used || c[i].w != want_w || c[i].h != want_h) return 0u;
    if (dial == RB_FO_FMT_L10R) return c[i].fmt == RB_FO_PIXFMT ? 1u : 0u;
    if (dial == RB_FO_FMT_BGRA) return c[i].fmt == RB_FO_PIXFMT_BGRA ? 1u : 0u;
    return 1u;
}

/* 1 when candidate i is in the pool and its chain verdict passed. */
static inline uint32_t rb_fo_accepted(const struct rb_fo_cand *c, uint32_t i, uint32_t want_w,
                                      uint32_t want_h, uint32_t dial, const uint32_t *vc) {
    return (rb_fo_pool(c, i, want_w, want_h, dial) && vc[i] == RB_FO_OK) ? 1u : 0u;
}

/* 1 when candidate i can be ranked by sel k: accepted, completed, and the newest accepted
 * candidate of its segment address (an older one on the same address is not a rank of its own). */
static inline uint32_t rb_fo_ranked(const struct rb_fo_cand *c, uint32_t n, uint32_t i,
                                    uint32_t want_w, uint32_t want_h, uint32_t dial,
                                    const uint32_t *vc, const uint32_t *vlo, const uint32_t *vhi) {
    uint32_t j;
    if (!rb_fo_accepted(c, i, want_w, want_h, dial, vc) || c[i].seq == 0u) return 0u;
    for (j = 0u; j < n; j++) {
        if (j == i || !rb_fo_accepted(c, j, want_w, want_h, dial, vc)) continue;
        if (vlo[j] == vlo[i] && vhi[j] == vhi[i] && c[j].seq > c[i].seq) return 0u;
    }
    return 1u;
}

/* Distinct accepted segment addresses of one format at the want size (diag fo_cand_n_l10r,
 * fo_cand_n_bgra). The dial argument names the format: RB_FO_FMT_L10R or RB_FO_FMT_BGRA. */
static inline uint32_t rb_fo_count_distinct(const struct rb_fo_cand *c, uint32_t n, const uint32_t *vc,
                                            const uint32_t *vlo, const uint32_t *vhi,
                                            uint32_t want_w, uint32_t want_h, uint32_t dial) {
    uint32_t i, j, k = 0u;
    for (i = 0u; i < n; i++) {
        if (!rb_fo_accepted(c, i, want_w, want_h, dial, vc)) continue;
        for (j = 0u; j < i; j++) {
            if (rb_fo_accepted(c, j, want_w, want_h, dial, vc) && vlo[j] == vlo[i] && vhi[j] == vhi[i])
                break;
        }
        if (j == i) k++;
    }
    return k;
}

/* 3bnd-eq: the rank class. With the class-first rule (auto dial at 1920x1080) an 'l10r'
 * ranks before a 'BGRA'; otherwise every candidate is in one class and only completion order
 * (seq) ranks. */
static inline uint32_t rb_fo_class_first(uint32_t dial, uint32_t want_w, uint32_t want_h) {
    return (dial == RB_FO_FMT_AUTO && rb_pipe1_big_ok(want_w, want_h, 1u, 1u)) ? 1u : 0u;
}

/* 1 when candidate a ranks before candidate b: the better class, then the newer completion.
 * Ranked candidates have distinct sequences (the global counter), so this is a total order. */
static inline uint32_t rb_fo_before(const struct rb_fo_cand *c, uint32_t a, uint32_t b, uint32_t cf) {
    const uint32_t ca = (cf && c[a].fmt == RB_FO_PIXFMT_BGRA) ? 1u : 0u;
    const uint32_t cb = (cf && c[b].fmt == RB_FO_PIXFMT_BGRA) ? 1u : 0u;
    if (ca != cb) return ca < cb ? 1u : 0u;
    return c[a].seq > c[b].seq ? 1u : 0u;
}

/* The selection. Returns the chosen index (n when refused; *why says why, RB_FO_OK otherwise).
 * n is the whole candidate array (RB_FO_ALL: the BGRA ring then the l10r ring, 3bnd-eq).
 *   sel 0, auto dial, 1920x1080 only (the class-first rule, cf below): the newest accepted,
 *     completed 'l10r' candidate when one exists (3bnd-ep). Otherwise the 'l10r' step below,
 *     then the 3bnd-dr rule.
 *   sel 0, dial not BGRA (3bnd-eq): when no 'l10r' of the pool has completed, the newest-staged
 *     'l10r' of the pool is used although it never completed (*unseen = 1). Its own chain verdict
 *     decides (a refusal is not replaced by another candidate). Otherwise the 3bnd-dr rule: the
 *     newest of the pool; NOCAND / NOSEQ, or its own verdict refuses (no fallback).
 *   sel k >= 1: the k-th ranked candidate (rb_fo_ranked). Under the class-first rule the 'l10r'
 *     candidates rank before the 'BGRA' ones, each newest first; otherwise by completion only.
 *     SELOOB when there are fewer.
 *   sel above RB_FO_SEL_MAX: SELOOB, nothing is read for it. */
static inline uint32_t rb_fo_select_x(const struct rb_fo_cand *c, uint32_t n, const uint32_t *vc,
                                      const uint32_t *vlo, const uint32_t *vhi,
                                      uint32_t want_w, uint32_t want_h, uint32_t dial,
                                      uint32_t sel, uint32_t *why, uint32_t *unseen) {
    uint32_t i, r, best = n, prev = n, done = 0u;
    const uint32_t cf = rb_fo_class_first(dial, want_w, want_h);
    *unseen = 0u;
    if (sel > RB_FO_SEL_MAX) { *why = RB_FO_W_SELOOB; return n; }
    if (sel == 0u) {
        if (dial != RB_FO_FMT_BGRA) {
            if (cf) {
                for (i = 0u; i < n; i++) {
                    if (!rb_fo_accepted(c, i, want_w, want_h, RB_FO_FMT_L10R, vc) || c[i].seq == 0u) continue;
                    if (best == n || c[i].seq > c[best].seq) best = i;
                }
                if (best != n) { *why = RB_FO_OK; return best; }
            }
            for (i = 0u; i < n; i++) {
                if (rb_fo_pool(c, i, want_w, want_h, RB_FO_FMT_L10R) && c[i].seq != 0u) done = 1u;
            }
            if (!done) {
                for (i = 0u; i < n; i++) {
                    if (!rb_fo_pool(c, i, want_w, want_h, RB_FO_FMT_L10R)) continue;
                    if (best == n || c[i].stg > c[best].stg) best = i;
                }
                if (best != n) {
                    if (vc[best] != RB_FO_OK) { *why = vc[best]; return n; }
                    *unseen = 1u;
                    *why = RB_FO_OK;
                    return best;
                }
            }
        }
        best = n;
        for (i = 0u; i < n; i++) {
            if (!rb_fo_pool(c, i, want_w, want_h, dial)) continue;
            if (best == n || c[i].seq > c[best].seq) best = i;
        }
        if (best == n) { *why = RB_FO_W_NOCAND; return n; }
        if (c[best].seq == 0u) { *why = RB_FO_W_NOSEQ; return n; }
        if (vc[best] != RB_FO_OK) { *why = vc[best]; return n; }
        *why = RB_FO_OK;
        return best;
    }
    /* Each round takes the newest ranked candidate ranked after the previous pick. */
    for (r = 1u; r <= sel; r++) {
        best = n;
        for (i = 0u; i < n; i++) {
            if (!rb_fo_ranked(c, n, i, want_w, want_h, dial, vc, vlo, vhi)) continue;
            if (prev != n && !rb_fo_before(c, prev, i, cf)) continue;
            if (best == n || rb_fo_before(c, i, best, cf)) best = i;
        }
        if (best == n) { *why = RB_FO_W_SELOOB; return n; }
        prev = best;
    }
    *why = RB_FO_OK;
    return best;
}

/* The selection without the 3bnd-eq unseen flag (hosttest and the 3bnd-ep callers). */
static inline uint32_t rb_fo_select(const struct rb_fo_cand *c, uint32_t n, const uint32_t *vc,
                                    const uint32_t *vlo, const uint32_t *vhi,
                                    uint32_t want_w, uint32_t want_h, uint32_t dial,
                                    uint32_t sel, uint32_t *why) {
    uint32_t unseen = 0u;
    return rb_fo_select_x(c, n, vc, vlo, vhi, want_w, want_h, dial, sel, why, &unseen);
}

#endif /* RB_FOLLOW_H */
