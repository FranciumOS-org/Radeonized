/* rb_wrangler.h - 3bnd-ck: READ-ONLY recorder of what AppleGPUWrangler's user client
 * returns to the CoreDisplay association builder (ioPresentmentCreateAssociationMap,
 * 3bnd-ce/cg/ci) for selectors 0xa0000001 and 0xa0000002. Pure logic, shared by the
 * plugin (src/plugin/rbgpu_agdc.cpp) and hosttest (tools/hosttest/wrangler_test.c).
 * Decoder: tools/re/wrangler_decode.py.
 *
 * WHERE THE CALL IS SEEN. AppleGPUWrangler is an AppleGraphicsDeviceControl subclass
 * (com.apple.AppleGPUWrangler, SystemKernelExtensions.kc). Its type-0 client forwards
 * every selector to AppleGraphicsDeviceControl::UserKernelTransfer, which calls
 * AppleGraphicsDeviceControl::filtered_doDeviceAttribute(api 3, attribute = selector,
 * in, inSize, out, &outSize, state). Disassembled in 3bnd-ck: the reply buffer is `out`
 * (kernel VA, the struct buffer or the descriptor mapping), its capacity is *outSize on
 * entry, and its length is *outSize on return. The recorder only reads `out`.
 *
 * ALTERS NOTHING. The hook calls Apple's function with the same arguments, returns its
 * result, and copies from `out` after the return. Nothing is written to the caller's
 * buffers. Hooks never block (3bnd-af): a capture takes a try-lock and drops itself if
 * the lock is held; publishing is requested with rbgpu_pub_request(RB_WR_PUB_BIT) and
 * run on the refresh thread.
 *
 * ORDER OF EVENTS (per call, in the hook):
 *   rb_wr_call()                       every filter() entry while routed
 *   cap = *outSize                     before Apple runs
 *   rc  = Apple's filter(...)
 *   rb_wr_begin()  ... rb_wr_commit() ... rb_wr_end()   the seqlock write, one slot
 *
 * ON THE REFRESH THREAD: rb_wr_snapshot() copies under the seqlock (retried 4 times,
 * else 0 = torn, nothing published).
 *
 * BLOB `RBWrangler` (dwords, little-endian):
 *   0 magic  1 version  2 seq at snapshot  3 route  4 filter() entries while routed
 *   5 captures dropped (lock held or torn)  6..7 zero  8..17 slot A  18..27 slot B
 *   28..31 zero  32 slot A payload (4 bytes)  33.. slot B payload (0x23bc bytes)
 *   Slot fields, in order: hits, rc, cap, len, in, copied, cut, badptr, outhi, api.
 *   `copied` says how many payload bytes are real; the rest is zero.
 *
 * Rule 14: a route status and the calls counter are published on every refresh, so an
 * empty blob is explained by the counters (see wrangler_decode.py).
 */
#ifndef RB_WRANGLER_H
#define RB_WRANGLER_H

#include <stdint.h>

#define RB_WR_SEL_A          0xa0000001u
#define RB_WR_SEL_B          0xa0000002u
#define RB_WR_REPLY_MAX      0x23bcu                  /* 9148: the builder's reply buffer (3bnd-ci) */
#define RB_WR_REPLY_DW       (RB_WR_REPLY_MAX / 4u)   /* 2287, exact */
#define RB_WR_A_MAX          4u                       /* the builder's 0xa0000001 buffer (3bnd-cg) */
#define RB_WR_API            3u                       /* UserKernelTransfer passes api 3 */
#define RB_WR_PUB_BIT        8u                       /* rbgpu_pub_run mask bit (7 = FLIPRAW) */

#define RB_WR_MAGIC          0x52425752u              /* dword 0 */
#define RB_WR_VER            1u

#define RB_WR_W_MAGIC        0u
#define RB_WR_W_VER          1u
#define RB_WR_W_SEQ          2u
#define RB_WR_W_ROUTE        3u
#define RB_WR_W_CALLS        4u
#define RB_WR_W_DROPPED      5u
#define RB_WR_W_SLOT_A       8u
#define RB_WR_W_SLOT_B       18u
#define RB_WR_SLOT_N         10u
#define RB_WR_F_HITS         0u
#define RB_WR_F_RC           1u
#define RB_WR_F_CAP          2u
#define RB_WR_F_LEN          3u
#define RB_WR_F_IN           4u
#define RB_WR_F_COPIED       5u
#define RB_WR_F_CUT          6u
#define RB_WR_F_BADPTR       7u
#define RB_WR_F_OUTHI        8u
#define RB_WR_F_API          9u
#define RB_WR_HDR_DW         32u
#define RB_WR_PAY_A          RB_WR_HDR_DW
#define RB_WR_PAY_B          (RB_WR_HDR_DW + 1u)
#define RB_WR_BLOB_DW        (RB_WR_PAY_B + RB_WR_REPLY_DW)

/* Route status (rb_wr_state_t.route, wr_route in RBGPUDiag). */
#define RB_WR_ROUTE_OFF          0u   /* not wanted: no -rbgpudalbind, or -rbgpunowranglerlog */
#define RB_WR_ROUTE_ON           1u   /* recorder-only route installed on filtered_doDeviceAttribute */
#define RB_WR_ROUTE_AGDC         2u   /* installed by the AGDC bridge's own route (-rbgpuagdc) */
#define RB_WR_ROUTE_WAIT         8u   /* wanted; the AGDC kext has not reported yet */
#define RB_WR_ROUTE_AGDC_PEND    9u   /* -rbgpuagdc path entered; its route not yet made */
#define RB_WR_ROUTE_NOSYM       10u   /* filtered_doDeviceAttribute did not resolve */
#define RB_WR_ROUTE_PROLOGUE    11u   /* prologue bytes differ from the measured 55 48 89 e5 41 57 41 56 */
#define RB_WR_ROUTE_FAILED      12u   /* routeMultiple refused */

/* Kernel VA window for the reply pointer: kalloc (0xffffff80..) and kernel_map
 * (above it). Anything outside is refused and counted in badptr, never read. */
#define RB_WR_KVA_LO         0xffffff7f80000000ULL
#define RB_WR_KVA_HI         0xffffffff00000000ULL

typedef struct rb_wr_slot {
    uint32_t hits;      /* calls with this selector while routed */
    uint32_t rc;        /* Apple's return */
    uint32_t cap;       /* *outSize on entry: the caller's buffer */
    uint32_t len;       /* *outSize on return: the reply Apple wrote */
    uint32_t in;        /* inSize */
    uint32_t copied;    /* bytes of this slot's payload that are real */
    uint32_t cut;       /* 1 when len > copied (capacity or the max stopped the copy) */
    uint32_t badptr;    /* 1 when the reply pointer was refused by rb_wr_ptr_ok */
    uint32_t outhi;     /* high 32 bits of the reply pointer (0xffffff80 kalloc, 0xffffff7f kext) */
    uint32_t api;       /* api of the last call */
} rb_wr_slot_t;

typedef struct rb_wr_state {
    volatile uint32_t busy;     /* try-lock: a hook that finds it held drops its capture */
    volatile uint32_t seq;      /* seqlock: odd while a capture is being written */
    uint32_t route;             /* RB_WR_ROUTE_* */
    uint32_t calls;             /* filter() entries while routed, any attribute */
    uint32_t dropped;           /* captures dropped (lock held) */
    rb_wr_slot_t s[2];          /* [0] = 0xa0000001, [1] = 0xa0000002 */
    uint8_t bytes[2][RB_WR_REPLY_MAX];
} rb_wr_state_t;

/* -rbgpudalbind arms it, -rbgpunowranglerlog disarms it. Nothing else changes it. */
static inline int rb_wr_wanted(int dalbind, int disarmed) {
    return (dalbind && !disarmed) ? 1 : 0;
}

/* Slot index for a selector, -1 for every other attribute. */
static inline int rb_wr_slot_of(uint32_t attr) {
    if (attr == RB_WR_SEL_A) return 0;
    if (attr == RB_WR_SEL_B) return 1;
    return -1;
}

/* Largest reply the recorder keeps for a slot. */
static inline uint32_t rb_wr_max(int slot) {
    return slot == 0 ? RB_WR_A_MAX : RB_WR_REPLY_MAX;
}

/* Bytes to copy: the smaller of what Apple wrote and the caller's capacity, capped at
 * the slot maximum. cut is set when the copy is shorter than the reply Apple wrote. */
static inline uint32_t rb_wr_copy_len(uint64_t len, uint64_t cap, int slot, uint32_t *cut) {
    uint64_t n = len < cap ? len : cap;
    const uint64_t max = rb_wr_max(slot);
    if (n > max) n = max;
    *cut = (len > n) ? 1u : 0u;
    return (uint32_t)n;
}

/* The reply pointer is a kernel address and the whole copy fits below the window top.
 * A zero-length copy needs no pointer. */
static inline int rb_wr_ptr_ok(uint64_t p, uint64_t n) {
    if (n == 0u) return 1;
    if (p < RB_WR_KVA_LO || p >= RB_WR_KVA_HI) return 0;
    return n <= RB_WR_KVA_HI - p ? 1 : 0;
}

static inline void rb_wr_call(rb_wr_state_t *st) {
    __sync_fetch_and_add(&st->calls, 1u);
}

static inline void rb_wr_set_route(rb_wr_state_t *st, uint32_t route) {
    st->route = route;
}

/* Begin one capture. Returns 0 (and counts a drop) if another capture holds the lock.
 * The seqlock goes odd here. */
static inline int rb_wr_begin(rb_wr_state_t *st) {
    if (__sync_lock_test_and_set(&st->busy, 1u)) {
        __sync_fetch_and_add(&st->dropped, 1u);
        return 0;
    }
    __sync_fetch_and_add(&st->seq, 1u);
    return 1;
}

/* Record one call's facts into its slot. Only between rb_wr_begin and rb_wr_end. */
static inline void rb_wr_commit(rb_wr_state_t *st, int slot, uint32_t rc, uint32_t api,
                                uint32_t in, uint32_t cap, uint32_t len, uint32_t copied,
                                uint32_t cut, uint32_t badptr, uint32_t outhi) {
    rb_wr_slot_t *s = &st->s[slot];
    s->hits++;
    s->rc = rc;
    s->cap = cap;
    s->len = len;
    s->in = in;
    s->copied = copied;
    s->cut = cut;
    s->badptr = badptr;
    s->outhi = outhi;
    s->api = api;
}

/* End one capture. The seqlock goes even again and the lock is released. */
static inline void rb_wr_end(rb_wr_state_t *st) {
    __sync_fetch_and_add(&st->seq, 1u);
    __sync_lock_release(&st->busy);
}

/* Copy the state into dw[0..RB_WR_BLOB_DW). Returns RB_WR_BLOB_DW, or 0 when the state
 * is mid-write (seq odd) or changed under the copy on every one of four attempts. */
static inline uint32_t rb_wr_snapshot(const rb_wr_state_t *st, uint32_t *dw, uint32_t cap) {
    uint32_t attempt, i, k, s1, s2;
    if (cap < RB_WR_BLOB_DW)
        return 0u;
    for (attempt = 0u; attempt < 4u; attempt++) {
        s1 = st->seq;
        if (s1 & 1u)
            continue;
        __sync_synchronize();
        for (i = 0u; i < RB_WR_BLOB_DW; i++)
            dw[i] = 0u;
        dw[RB_WR_W_MAGIC] = RB_WR_MAGIC;
        dw[RB_WR_W_VER] = RB_WR_VER;
        dw[RB_WR_W_SEQ] = s1;
        dw[RB_WR_W_ROUTE] = st->route;
        dw[RB_WR_W_CALLS] = st->calls;
        dw[RB_WR_W_DROPPED] = st->dropped;
        for (k = 0u; k < 2u; k++) {
            const uint32_t base = k == 0u ? RB_WR_W_SLOT_A : RB_WR_W_SLOT_B;
            const rb_wr_slot_t *sl = &st->s[k];
            dw[base + RB_WR_F_HITS] = sl->hits;
            dw[base + RB_WR_F_RC] = sl->rc;
            dw[base + RB_WR_F_CAP] = sl->cap;
            dw[base + RB_WR_F_LEN] = sl->len;
            dw[base + RB_WR_F_IN] = sl->in;
            dw[base + RB_WR_F_COPIED] = sl->copied;
            dw[base + RB_WR_F_CUT] = sl->cut;
            dw[base + RB_WR_F_BADPTR] = sl->badptr;
            dw[base + RB_WR_F_OUTHI] = sl->outhi;
            dw[base + RB_WR_F_API] = sl->api;
        }
        {
            /* Payloads as bytes, little-endian within each dword, real bytes only. */
            uint8_t *pa = (uint8_t *)(dw + RB_WR_PAY_A);
            uint8_t *pb = (uint8_t *)(dw + RB_WR_PAY_B);
            uint32_t na = st->s[0].copied, nb = st->s[1].copied;
            if (na > RB_WR_A_MAX) na = RB_WR_A_MAX;
            if (nb > RB_WR_REPLY_MAX) nb = RB_WR_REPLY_MAX;
            for (i = 0u; i < na; i++) pa[i] = st->bytes[0][i];
            for (i = 0u; i < nb; i++) pb[i] = st->bytes[1][i];
        }
        __sync_synchronize();
        s2 = st->seq;
        if (s1 == s2)
            return RB_WR_BLOB_DW;
    }
    return 0u;
}

#endif /* RB_WRANGLER_H */
