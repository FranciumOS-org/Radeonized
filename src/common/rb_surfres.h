/* SPDX-License-Identifier: MIT */
/* rb_surfres.h - 3bnd-dj: -rbgpupipe1, RBSurfRes: the read-only record of IOSurface
 * resources. Pure logic: the layout, the guards, the size gate, the candidate offset and
 * the change test. The kext side (kern_start.cpp) routes the function, copies raw dwords
 * with the kernel's nofault copy and publishes the blob. tools/hosttest/surfres_test.c
 * runs this file on the host.
 *
 * WHY THIS ONE. 3bnd-dh's RBSurfRec found no 1280x720 pair in new_resource's args (12813
 * calls, 0 matches, 3bnd-di): the size lives in the IOSurface. This recorder routes
 * IOAccelResource2::newResourceWithIOSurface (static, 25G342, IOAcceleratorFamily2 at
 * 0x14b879c2) and reads the IOSurface and the new resource.
 *
 * PROVEN OFFSETS (25G342 disassembly, build/re/IOAcceleratorFamily2 and build/re/IOSurface):
 *   IOSurface getters, plain loads (no lock, no call, no allocation):
 *     getSurfaceID() = dword +0x10, getWidth() = qword +0x58, getHeight() = qword +0x60,
 *     getBytesPerRow() = qword +0x68, getPixelFormat() = dword +0x80, getAllocSize() = qword +0x90.
 *   newResourceWithIOSurface stores into the new IOAccelResource2:
 *     +0xf8 = plane argument (dword), +0xfc = getPlaneOffset(plane) + getClientAlignedOffset().
 *   AMDRadeonX6000 address helper (the flip path's read of the same fields): offset is
 *     qword +0xf8 when byte +0x14 is 0 or 0x80, dword +0xfc when it is 0x82, else 0.
 *     The mem object is +0x88, or +0x80 when +0x88 is null. The base (a vtable call) is NOT
 *     proven, so the recorder never calls it: it records the raw dwords of both objects
 *     and the decoder searches them for the live MC address (journal 3bnd-dj).
 *
 * WHAT IS RECORDED. 3bnd-el: every resource whose IOSurface size is 1280x720 or 1920x1080
 * (rb_surfres_size_kind), whatever the OTG1 active size is. F_MATCH marks the ones that equal
 * the OTG1 size at that call (rb_surfres_gate). Those are the only ones tracked (up to 8,
 * re-read on each refresh). A fixed ring of the last 16 sizes (w, h, bpr, format) is kept for
 * every call, so a boot shows what sizes do arrive (rule 14). A change in an address candidate,
 * or a change of vtable (freed or reused), of a tracked resource is recorded.
 *
 * HOOK RULES. The hook copies dwords and bumps indices. No allocation, no log, no lock.
 * A torn ring entry has seq 0 (the decoder skips it). The publisher is requested with
 * rbgpu_pub_request and runs on the refresh thread.
 */
#ifndef RB_SURFRES_H
#define RB_SURFRES_H

#include <stdint.h>
#include "rb_pipe1.h"

#define RB_SURFRES_MAGIC      0x31535253u   /* "SRS1" */
#define RB_SURFRES_K_720      1u            /* size kind: 1280x720                  */
#define RB_SURFRES_K_1080     2u            /* size kind: 1920x1080                 */
#define RB_SURFRES_K_1440     3u            /* size kind: 2560x1440, -rbgpu1440   */
#define RB_SURFRES_PUB_BIT    12u           /* rbgpu_pub_run mask bit (11 SURFREC) */
#define RB_SURFRES_N_MATCH    16u           /* size-matched calls kept                 */
#define RB_SURFRES_N_CHG      8u            /* change records kept                     */
#define RB_SURFRES_N_TRACK    8u            /* resources followed after a match        */
#define RB_SURFRES_N_SIZE     16u           /* last sizes, every call                  */
#define RB_SURFRES_SIZE_DW    4u            /* w, h, bpr, format                       */
#define RB_SURFRES_CHG_PER    4u            /* change records per tracked resource     */
#define RB_SURFRES_RES_DW     128u          /* IOAccelResource2 bytes 0x000..0x200     */
#define RB_SURFRES_MEM_DW     64u           /* mem object (+0x88 or +0x80) 0x000..0x100 */
#define RB_SURFRES_OBJ_DW     64u           /* object at res+0x40, 0x000..0x100         */
#define RB_SURFRES_HDR        16u           /* entry header dwords                     */
#define RB_SURFRES_ENTRY      (RB_SURFRES_HDR + RB_SURFRES_RES_DW + RB_SURFRES_MEM_DW + RB_SURFRES_OBJ_DW)
#define RB_SURFRES_BLOB_HDR   12u
#define RB_SURFRES_BLOB_DW    (RB_SURFRES_BLOB_HDR + RB_SURFRES_N_SIZE * RB_SURFRES_SIZE_DW + \
                               (RB_SURFRES_N_MATCH + RB_SURFRES_N_CHG) * RB_SURFRES_ENTRY)
#define RB_SURFRES_KALLOC_FLOOR 0xffffff8000000000ull   /* rule 19 */

/* IOSurface fields read by the hook (byte offsets, proven above). */
#define RB_SURFRES_S_ID       0x10u
#define RB_SURFRES_S_W        0x58u
#define RB_SURFRES_S_H        0x60u
#define RB_SURFRES_S_BPR      0x68u
#define RB_SURFRES_S_FMT      0x80u
#define RB_SURFRES_S_ALLOC    0x90u
#define RB_SURFRES_S_READ     0x98u   /* bytes copied from the IOSurface */

/* IOAccelResource2 fields. */
#define RB_SURFRES_R_OBJ      0x40u   /* object pointer, read as an object */
#define RB_SURFRES_R_MEM2     0x80u   /* mem object when +0x88 is null     */
#define RB_SURFRES_R_MEM      0x88u   /* mem object                        */
#define RB_SURFRES_R_KIND     0x14u   /* byte: selects the offset          */
#define RB_SURFRES_R_OFF64    0xf8u   /* qword offset (kind 0 or 0x80)     */
#define RB_SURFRES_R_OFF32    0xfcu   /* dword offset (kind 0x82)          */

/* Entry header dwords (RB_SURFRES_HDR). */
#define RB_SURFRES_E_SEQ      0u
#define RB_SURFRES_E_FLAGS    1u
#define RB_SURFRES_E_W        2u
#define RB_SURFRES_E_H        3u
#define RB_SURFRES_E_BPR      4u
#define RB_SURFRES_E_FMT      5u
#define RB_SURFRES_E_SID      6u
#define RB_SURFRES_E_ALLOC_LO 7u
#define RB_SURFRES_E_ALLOC_HI 8u
#define RB_SURFRES_E_PLANE    9u
#define RB_SURFRES_E_A5       10u
#define RB_SURFRES_E_SLOT     11u
#define RB_SURFRES_E_RES_LO   12u
#define RB_SURFRES_E_RES_HI   13u
#define RB_SURFRES_E_MEM_LO   14u
#define RB_SURFRES_E_MEM_HI   15u

/* Entry flags. */
#define RB_SURFRES_F_MATCH    0x1u   /* width and height equal the OTG1 size            */
#define RB_SURFRES_F_CHANGE   0x2u   /* an address candidate of a tracked resource moved */
#define RB_SURFRES_F_GONE     0x4u   /* its vtable pointer changed: freed or reused      */
#define RB_SURFRES_F_MEM80    0x8u   /* mem object is +0x80 (+0x88 was null)              */
#define RB_SURFRES_F_RESBAD   0x10u  /* res pointer refused: res dwords zero              */
#define RB_SURFRES_F_MEMBAD   0x20u  /* mem pointer refused: mem dwords zero              */
#define RB_SURFRES_F_OBJBAD   0x40u  /* res+0x40 refused: object dwords zero              */
#define RB_SURFRES_F_PITCH    0x80u  /* bytes per row == width * 4                        */

/* Why codes (blob header, diag sr_why). */
enum rb_surfres_why {
    RB_SURFRES_WHY_OK      = 0,
    RB_SURFRES_WHY_DISARMED = 1,  /* -rbgpupipe1 absent or stock boot */
    RB_SURFRES_WHY_NOSYM   = 2,   /* newResourceWithIOSurface not solved */
    RB_SURFRES_WHY_PRO     = 3,   /* prologue bytes not 55 48 89 e5 41  */
    RB_SURFRES_WHY_ROUTE   = 4,   /* routeMultiple refused              */
    RB_SURFRES_WHY_NOCOPY  = 5    /* _ml_nofault_copy not solved        */
};

/* Change compare: the address candidates of IOAccelResource2 (dword indices): +0x14 (5),
 * +0x40 (16), +0x80 (32), +0x88 (34), +0xf8 (62), +0xfc (63). The mem object compares whole. */
static const uint32_t rb_surfres_cmp_res[] = { 5u, 16u, 17u, 32u, 33u, 34u, 35u, 62u, 63u };
#define RB_SURFRES_CMP_N (sizeof(rb_surfres_cmp_res) / sizeof(rb_surfres_cmp_res[0]))

/* A pointer the hook may read: kernel heap, not NULL, 4-byte aligned. */
static inline int rb_surfres_ptr_ok(uint64_t p) {
    return p >= RB_SURFRES_KALLOC_FLOOR && (p & 3u) == 0u;
}

/* The size gate: 1 when the IOSurface is the external's size. want 0 (no OTG1 timing)
 * matches nothing. Widths above 32 bits never match. */
static inline uint32_t rb_surfres_gate(uint64_t w, uint64_t h, uint32_t want_w, uint32_t want_h) {
    if (want_w == 0u || want_h == 0u) return 0u;
    return (w == (uint64_t)want_w && h == (uint64_t)want_h) ? 1u : 0u;
}

/* 3bnd-el: the record gate, independent of the OTG1 size. 1 = 1280x720, 2 = 1920x1080,
 * 0 = any other size (not recorded). */
static inline uint32_t rb_surfres_size_kind(uint64_t w, uint64_t h, uint32_t cfg1440) {
    if (w == RB_PIPE1_MEAS_W && h == RB_PIPE1_MEAS_H) return RB_SURFRES_K_720;
    if (w == RB_PIPE1_BIG_W && h == RB_PIPE1_BIG_H) return RB_SURFRES_K_1080;
    if (cfg1440 && w == RB_PIPE1_QHD_W && h == RB_PIPE1_QHD_H) return RB_SURFRES_K_1440;
    return 0u;
}

/* bytes per row == width * 4 (ARGB2101010 linear, 1280 wide reads 5120). */
static inline uint32_t rb_surfres_pitch_ok(uint64_t w, uint64_t bpr) {
    return (w != 0u && bpr == w * 4u) ? 1u : 0u;
}

/* The mem object pointer: +0x88, or +0x80 when +0x88 is null. flags gets F_MEM80 in that case. */
static inline uint64_t rb_surfres_mem_ptr(uint64_t p88, uint64_t p80, uint32_t *flags) {
    if (p88 != 0u) return p88;
    if (flags) *flags |= RB_SURFRES_F_MEM80;
    return p80;
}

/* The candidate offset, as the AMD helper reads it. Returns 1 when the kind is one the
 * helper reads (0 or 0x80: qword +0xf8; 0x82: dword +0xfc), 0 otherwise (off = 0). */
static inline uint32_t rb_surfres_addr_off(uint32_t kind, uint64_t off64, uint32_t off32, uint64_t *off) {
    if (off) *off = 0u;
    if (kind == 0u || kind == 0x80u) { if (off) *off = off64; return 1u; }
    if (kind == 0x82u) { if (off) *off = (uint64_t)off32; return 1u; }
    return 0u;
}

/* 1 when any dword of a and b differs over n dwords. */
static inline uint32_t rb_surfres_diff(const uint32_t *a, const uint32_t *b, uint32_t n) {
    uint32_t i;
    for (i = 0u; i < n; i++) {
        if (a[i] != b[i]) return 1u;
    }
    return 0u;
}

/* 1 when an address candidate of the resource moved: the listed res dwords, or the mem
 * object (compared whole). */
static inline uint32_t rb_surfres_moved(const uint32_t *res_a, const uint32_t *res_b,
                                        const uint32_t *mem_a, const uint32_t *mem_b) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)RB_SURFRES_CMP_N; i++) {
        const uint32_t d = rb_surfres_cmp_res[i];
        if (res_a[d] != res_b[d]) return 1u;
    }
    return rb_surfres_diff(mem_a, mem_b, RB_SURFRES_MEM_DW);
}

/* 1 when the vtable pointer changed: the resource was freed or its memory reused. */
static inline uint32_t rb_surfres_gone(uint64_t vt_then, uint64_t vt_now) {
    return vt_then != vt_now ? 1u : 0u;
}

/* Ring slot for call number total (0-based). */
static inline uint32_t rb_surfres_slot(uint64_t total, uint32_t ringN) {
    return (uint32_t)(total % (uint64_t)ringN);
}

/* First free tracking slot (active == 0), or n when all are in use. */
static inline uint32_t rb_surfres_free_slot(const uint32_t *active, uint32_t n) {
    uint32_t i;
    for (i = 0u; i < n; i++) {
        if (active[i] == 0u) return i;
    }
    return n;
}

/* Fill the 16 header dwords of an entry (seq last, so a torn copy reads 0). */
static inline void rb_surfres_entry_hdr(uint32_t *e, uint32_t seq, uint32_t flags,
                                        uint64_t w, uint64_t h, uint64_t bpr, uint32_t fmt,
                                        uint32_t sid, uint64_t alloc, uint32_t plane,
                                        uint32_t a5, uint32_t slot, uint64_t res, uint64_t mem) {
    e[RB_SURFRES_E_FLAGS]    = flags;
    e[RB_SURFRES_E_W]        = (uint32_t)w;
    e[RB_SURFRES_E_H]        = (uint32_t)h;
    e[RB_SURFRES_E_BPR]      = (uint32_t)bpr;
    e[RB_SURFRES_E_FMT]      = fmt;
    e[RB_SURFRES_E_SID]      = sid;
    e[RB_SURFRES_E_ALLOC_LO] = (uint32_t)alloc;
    e[RB_SURFRES_E_ALLOC_HI] = (uint32_t)(alloc >> 32);
    e[RB_SURFRES_E_PLANE]    = plane;
    e[RB_SURFRES_E_A5]       = a5;
    e[RB_SURFRES_E_SLOT]     = slot;
    e[RB_SURFRES_E_RES_LO]   = (uint32_t)res;
    e[RB_SURFRES_E_RES_HI]   = (uint32_t)(res >> 32);
    e[RB_SURFRES_E_MEM_LO]   = (uint32_t)mem;
    e[RB_SURFRES_E_MEM_HI]   = (uint32_t)(mem >> 32);
    e[RB_SURFRES_E_SEQ]      = seq;
}

/* Blob header, 12 dwords: magic, calls, matched, routed, why, want w, want h, tracked
 * active, change total, change refused, gone total, entry dwords. Returns the size. */
static inline uint32_t rb_surfres_blob_hdr(uint32_t *out, uint64_t calls, uint64_t matched,
                                           uint32_t routed, uint32_t why, uint32_t want_w,
                                           uint32_t want_h, uint32_t tracked, uint64_t chg,
                                           uint64_t chg_over, uint64_t gone) {
    out[0] = RB_SURFRES_MAGIC;
    out[1] = (uint32_t)calls;
    out[2] = (uint32_t)matched;
    out[3] = routed;
    out[4] = why;
    out[5] = want_w;
    out[6] = want_h;
    out[7] = tracked;
    out[8] = (uint32_t)chg;
    out[9] = (uint32_t)chg_over;
    out[10] = (uint32_t)gone;
    out[11] = RB_SURFRES_ENTRY;
    return RB_SURFRES_BLOB_HDR;
}

#endif /* RB_SURFRES_H */
