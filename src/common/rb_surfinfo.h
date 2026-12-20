/* rb_surfinfo.h - 3bnd-es: a READ-ONLY record of AMDRadeonX6000_AmdDalHelper::updateSurfaceInfo,
 * the last Apple function before the DAL core receives a plane update (3bnd-er, section 2e).
 * Pure logic, shared by the plugin (src/plugin/kern_start.cpp, hooked_upd_surf) and hosttest
 * (tools/hosttest/surfinfo_test.c). Decoder: tools/re/surfinfo_decode.py.
 *
 * The hook copies the plane's first 0x100 bytes with the kernel's non-faulting copy BEFORE it
 * calls the original, so the record is the argument as passed. Nothing here touches memory it
 * was not given, writes a register, allocates, or locks. The plugin publishes "RBSurfInfo"
 * from the refresh thread; the blob carries kernel pointers, so it is on the withheld list in
 * rb_blobgate.h (published only with -rbgpudbgptr).
 *
 * ARGUMENTS (SysV, member function): rdi = this (AmdDalHelper), rsi = plane
 * (const AmdFalconUpdatePlane *), rdx = path (const AmdFbDisplayPath *). Returns IOReturn.
 *
 * READ, PROVEN (disassembly of 0xbf9e190, 25G342 AMDRadeonX6000Framebuffer, 32 instructions):
 *   rsi null test (-> E00002C2), this+0x2cc bit 0 (-> E00002D8), then a tail jump to
 *   (this+0x48)->vtable[0x180]. The function itself reads NO plane field and NO path field.
 * INFERRED (not read by this function): the plane layout is the one processFlipTransaction
 *   fills from the flip record (3bnd-er d, CODE): plane+0x58 byte, +0x59 byte, +0x60 qword
 *   (base+offset address, = flip+0x58), +0x68 qword (pitch pair, = flip+0x60), +0x70 dword
 *   (format, = flip+0x68), rect at +0x24. The DAL core reads these; that read is not located.
 * READ BY US, NOT BY APPLE: the 0x100 plane bytes (raw dwords), and the 4 address-looking
 *   qwords below, found by scanning every 8-byte offset 0x00..0xf8 of those bytes. Whether a
 *   found qword IS the flip address is INFERRED: it is a page-aligned value with a high dword
 *   of 0x01..0xff (an MC address of the 0xF4_xxxxxxxx kind seen in 3bnd-dl), nothing more.
 * PATH INDEX: derived, not read. The path object's contents are not read. Up to four distinct
 *   path pointers are numbered in first-seen order (slot 0..3); any further path is counted in
 *   `other`. The numbering is ours; the DAL's own display index is not established here.
 *
 * Limits (rule 14): the copy is the plane as passed (before the call), not during it. Each
 * slot is one path ordinal. A null plane is counted in its path slot and copies nothing.
 */
#ifndef RB_SURFINFO_H
#define RB_SURFINFO_H

#include <stdint.h>
#include <string.h>

#define RB_SURFINFO_MAGIC   0x52425349u   /* 'RBSI' as read from the blob's first dword */
#define RB_SURFINFO_VER     1u
#define RB_SURFINFO_PATHS   4u            /* distinct path pointers, first-seen order */
#define RB_SURFINFO_RAW_B   0x100u        /* plane bytes copied (0x60, 0x68, 0x70 all inside) */
#define RB_SURFINFO_RAW_DW  (RB_SURFINFO_RAW_B / 4u)
#define RB_SURFINFO_RING    4u            /* last 4 distinct address-looking qwords */
#define RB_SURFINFO_EVERY   256u          /* publish request period per path slot */

/* Which copies the hook managed (rb_surfinfo_note's `ok`). */
#define RB_SURFINFO_OK_PLANE  0x1u

/* rb_surfinfo_note() return bits: why the hook should request a publish. */
#define RB_SURFINFO_WANT_FIRST  0x1u
#define RB_SURFINFO_WANT_RING   0x2u
#define RB_SURFINFO_WANT_EVERY  0x4u

/* Offsets read from the plane copy. These are the presenter's store offsets (3bnd-er d),
 * INFERRED as the DAL core's read offsets. */
#define RB_SURFINFO_OFF_ADDR    0x60u     /* qword: base+offset address */
#define RB_SURFINFO_OFF_PITCH   0x68u     /* qword: pitch/size pair */
#define RB_SURFINFO_OFF_FMT     0x70u     /* dword: format */
#define RB_SURFINFO_OFF_SEC58   0x58u     /* byte */
#define RB_SURFINFO_OFF_SEC59   0x59u     /* byte */

/* One path slot. Every field is a uint32 so the blob has no padding. 64-bit values are
 * lo, hi pairs. */
typedef struct {
    uint32_t valid;                       /* 1 once a call with this slot's path was seen */
    uint32_t calls[2];
    uint32_t path[2];                     /* the AmdFbDisplayPath pointer */
    uint32_t plane[2];                    /* the AmdFalconUpdatePlane pointer (0 = null) */
    uint32_t ok;                          /* RB_SURFINFO_OK_* of the last copy */
    uint32_t addr60[2];                   /* plane+0x60 qword, read from the copy */
    uint32_t ring_n;                      /* filled entries of ring, at most RB_SURFINFO_RING */
    uint32_t ring_val[RB_SURFINFO_RING][2];   /* address-looking qwords, most recent first */
    uint32_t ring_off[RB_SURFINFO_RING];      /* plane byte offset where each was last seen */
    uint32_t raw_at[2];                   /* calls value at the last raw capture */
    uint32_t raw[RB_SURFINFO_RAW_DW];     /* the plane's 0x100 bytes as copied */
} rb_surfinfo_slot_t;

typedef struct {
    uint32_t magic;                       /* RB_SURFINFO_MAGIC */
    uint32_t ver;                         /* RB_SURFINFO_VER */
    uint32_t seq[2];                      /* every call */
    uint32_t other[2];                    /* calls whose path is a fifth distinct pointer */
    uint32_t bad_ptr;                     /* a pointer refused by the kalloc bounds check */
    uint32_t nocopy;                      /* a non-faulting copy came back short */
    uint32_t copy_ok;                     /* 1 when the copy symbol resolved at arm time */
    uint32_t npath;                       /* path pointers numbered so far, at most 4 */
    uint32_t path_key[RB_SURFINFO_PATHS][2];   /* the numbered path pointers */
    rb_surfinfo_slot_t slot[RB_SURFINFO_PATHS];
} rb_surfinfo_state_t;

#define RB_SURFINFO_SLOT_DW  ((uint32_t)(sizeof(rb_surfinfo_slot_t) / 4u))
#define RB_SURFINFO_BLOB_DW  ((uint32_t)(sizeof(rb_surfinfo_state_t) / 4u))

/* Kernel heap / zone pointers only (rule 19; the same test as rb_flipraw.h). */
static inline int rb_surfinfo_ptr_ok(uint64_t p) {
    return p >= 0xffffff8000000000ULL;
}

static inline void rb_surfinfo_set64(uint32_t *lohi, uint64_t v) {
    lohi[0] = (uint32_t)(v & 0xffffffffu);
    lohi[1] = (uint32_t)(v >> 32);
}

static inline uint64_t rb_surfinfo_get64(const uint32_t *lohi) {
    return ((uint64_t)lohi[1] << 32) | (uint64_t)lohi[0];
}

static inline void rb_surfinfo_inc64(uint32_t *lohi) {
    rb_surfinfo_set64(lohi, rb_surfinfo_get64(lohi) + 1u);
}

/* 1 when v looks like a GPU MC address the flip could carry: page aligned, nonzero, with a
 * high dword of 0x01..0xff (the 0xF4_xxxxxxxx form of 3bnd-dl). Kernel pointers are not
 * MC addresses and are refused here. */
static inline int rb_surfinfo_mc_like(uint64_t v) {
    const uint64_t hi = v >> 32;
    return (hi >= 1u && hi <= 0xffu && (v & 0xfffu) == 0u) ? 1 : 0;
}

static inline uint64_t rb_surfinfo_rd64(const uint8_t *b, uint32_t len, uint32_t off) {
    uint64_t v = 0;
    if (!b || off + 8u > len) return 0u;
    memcpy(&v, b + off, 8);
    return v;
}

/* Last-4 ring of distinct values, most recent first. A value already in the ring is moved
 * to the front with its new offset and does not count as a change. Returns 1 when the
 * ring changed (a new value entered). */
static inline int rb_surfinfo_ring_note(rb_surfinfo_slot_t *s, uint64_t v, uint32_t off) {
    uint32_t i, n = s->ring_n, hit = RB_SURFINFO_RING;
    int changed = 0;
    if (n > RB_SURFINFO_RING) n = RB_SURFINFO_RING;
    for (i = 0u; i < n; i++)
        if (rb_surfinfo_get64(s->ring_val[i]) == v) { hit = i; break; }
    if (hit == RB_SURFINFO_RING) {
        /* new value: shift everything down, dropping the oldest when full */
        for (i = RB_SURFINFO_RING - 1u; i > 0u; i--) {
            s->ring_val[i][0] = s->ring_val[i - 1u][0];
            s->ring_val[i][1] = s->ring_val[i - 1u][1];
            s->ring_off[i] = s->ring_off[i - 1u];
        }
        if (n < RB_SURFINFO_RING) n++;
        changed = 1;
        hit = 0u;
    } else {
        /* existing value: move it to the front */
        for (i = hit; i > 0u; i--) {
            s->ring_val[i][0] = s->ring_val[i - 1u][0];
            s->ring_val[i][1] = s->ring_val[i - 1u][1];
            s->ring_off[i] = s->ring_off[i - 1u];
        }
    }
    rb_surfinfo_set64(s->ring_val[0], v);
    s->ring_off[0] = off;
    s->ring_n = n;
    return changed;
}

/* Path ordinal for `path`: 0..RB_SURFINFO_PATHS-1 when it is one of the first four distinct
 * non-null pointers, RB_SURFINFO_PATHS when it is none of them (a fifth path, or null). A
 * new pointer is numbered here when there is room. */
static inline uint32_t rb_surfinfo_path_slot(rb_surfinfo_state_t *st, uint64_t path) {
    uint32_t i;
    if (path == 0u)
        return RB_SURFINFO_PATHS;
    for (i = 0u; i < st->npath; i++)
        if (rb_surfinfo_get64(st->path_key[i]) == path)
            return i;
    if (st->npath < RB_SURFINFO_PATHS) {
        rb_surfinfo_set64(st->path_key[st->npath], path);
        return st->npath++;
    }
    return RB_SURFINFO_PATHS;
}

/* Record one call. `raw` is the plane copy (RB_SURFINFO_RAW_B bytes) when `ok` has
 * RB_SURFINFO_OK_PLANE, else it is ignored. Returns RB_SURFINFO_WANT_* bits. Pure: the
 * only writes are into st. */
static inline uint32_t rb_surfinfo_note(rb_surfinfo_state_t *st, uint64_t path, uint64_t plane,
                                        const uint8_t *raw, uint32_t ok) {
    rb_surfinfo_slot_t *s;
    uint32_t pi, want = 0u, off;
    int ring_changed = 0;
    uint64_t calls;

    rb_surfinfo_inc64(st->seq);
    pi = rb_surfinfo_path_slot(st, path);
    if (pi >= RB_SURFINFO_PATHS) {
        rb_surfinfo_inc64(st->other);
        return 0u;
    }
    s = &st->slot[pi];
    rb_surfinfo_inc64(s->calls);
    calls = rb_surfinfo_get64(s->calls);
    s->valid = 1u;
    rb_surfinfo_set64(s->path, path);
    rb_surfinfo_set64(s->plane, plane);
    s->ok = ok & RB_SURFINFO_OK_PLANE;

    if (ok & RB_SURFINFO_OK_PLANE) {
        /* Every 8-byte offset is looked at; the order is ascending, so the ring's most
         * recent entry is the highest address-looking offset of this call. */
        for (off = 0u; off + 8u <= RB_SURFINFO_RAW_B; off += 8u) {
            const uint64_t v = rb_surfinfo_rd64(raw, RB_SURFINFO_RAW_B, off);
            if (rb_surfinfo_mc_like(v))
                ring_changed |= rb_surfinfo_ring_note(s, v, off);
        }
        rb_surfinfo_set64(s->addr60, rb_surfinfo_rd64(raw, RB_SURFINFO_RAW_B, RB_SURFINFO_OFF_ADDR));
        memcpy(s->raw, raw, RB_SURFINFO_RAW_B);
        rb_surfinfo_set64(s->raw_at, calls);
    } else {
        memset(s->raw, 0, sizeof(s->raw));
        memset(s->addr60, 0, sizeof(s->addr60));
    }

    if (calls == 1u)
        want |= RB_SURFINFO_WANT_FIRST;
    if (ring_changed)
        want |= RB_SURFINFO_WANT_RING;
    if ((calls & (RB_SURFINFO_EVERY - 1u)) == 0u)
        want |= RB_SURFINFO_WANT_EVERY;
    return want;
}

/* Fresh state: magic, version, everything else zero. */
static inline void rb_surfinfo_init(rb_surfinfo_state_t *st, uint32_t copy_ok) {
    memset(st, 0, sizeof(*st));
    st->magic = RB_SURFINFO_MAGIC;
    st->ver = RB_SURFINFO_VER;
    st->copy_ok = copy_ok ? 1u : 0u;
}

#endif /* RB_SURFINFO_H */
