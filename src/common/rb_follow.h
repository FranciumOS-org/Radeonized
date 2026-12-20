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

#define RB_FO_N            8u        /* candidate resources kept                       */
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
    RB_FO_W_WRITE   = 16   /* a pipe-1 write was refused or failed (stage 3)               */
};

struct rb_fo_cand {
    uint64_t res;      /* IOAccelResource2 pointer (from the IOSurface hook)       */
    uint64_t vt;       /* its vtable pointer when staged                          */
    uint64_t seq;      /* global sequence of its last complete (0 = never)        */
    uint32_t used, fmt, bpr, w, h;
    uint32_t ncomp;    /* complete calls seen for this candidate                  */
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
    const int is1080 = (w == RB_PIPE1_BIG_W && h == RB_PIPE1_BIG_H);
    const int want1080 = (want_w == RB_PIPE1_BIG_W && want_h == RB_PIPE1_BIG_H);
    if (fmt != RB_FO_PIXFMT && !(fmt == RB_FO_PIXFMT_BGRA && is1080 && want1080)) return RB_FO_W_FMT;
    /* 3bnd-dy: the candidate must be the OTG1 size (want), and that size must be one of the two
     * supported ones. The pitch is the surface's own bytes per row, checked against the width. */
    if (w != want_w || h != want_h) return RB_FO_W_SIZE;
    if (!is720 && !is1080) return RB_FO_W_SIZE;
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
    if (size != (uint64_t)w * h * RB_PIPE1_BPP) return RB_FO_W_SIZE;
    if (mask != RB_FO_MASK_OK) return RB_FO_W_SEG;
    if (seg == 0u || carve_hi == 0u || (seg >> 32) != (uint64_t)carve_hi) return RB_FO_W_SEG;
    *lo = (uint32_t)seg;
    *hi = carve_hi;
    if (rb_pipe1_addr_check(*lo, *hi, carve_hi, g) != RB_P1_A_OK) return RB_FO_W_ADDR;
    return RB_FO_OK;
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
};

/* 1 when the format pair must be written: forced, or the last written word is not this candidate's. */
static inline uint32_t rb_fo_fmt_stale(const struct rb_fo_fmt *f) {
    return (f->need || f->cur != f->val) ? 1u : 0u;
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
    if (fmt) {
        o[n].dw = RB_P1_FMT_DPP;  o[n].val = f->val; n++;
        o[n].dw = RB_P1_FMT_HUBP; o[n].val = f->val; n++;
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

#endif /* RB_FOLLOW_H */
