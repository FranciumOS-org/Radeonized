/* rb_h1addr.h - 3bnd-es: counters and last values for DAL register writes that touch the
 * HUBP1 surface address block. Pure logic, shared by the plugin (kern_start.cpp, the
 * writeReg32 / atom write hooks) and hosttest (tools/hosttest/h1addr_test.c).
 *
 * The block is dwords 0x3ba6..0x3bb5 (BASE_IDX 2, absolute BAR5 dword addresses):
 *   0x3ba6/0x3ba7  HUBPREQ1_DCSURF_PRIMARY_SURFACE_ADDRESS (lo / hi)
 *   0x3ba8/0x3ba9  PRIMARY_SURFACE_ADDRESS_C (lo / hi)
 *   0x3baa/0x3bab  SECONDARY_SURFACE_ADDRESS (lo / hi)
 *   0x3bac/0x3bad  SECONDARY_SURFACE_ADDRESS_C (lo / hi)
 *   0x3bae/0x3baf  PRIMARY_META_SURFACE_ADDRESS (lo / hi)
 *   0x3bb0/0x3bb1  PRIMARY_META_SURFACE_ADDRESS_C (lo / hi)
 *   0x3bb2/0x3bb3  SECONDARY_META_SURFACE_ADDRESS (lo / hi)
 *   0x3bb4/0x3bb5  SECONDARY_META_SURFACE_ADDRESS_C (lo / hi)
 * (names from third_party/linux-ref/dcn_3_1_2_offset.h and src/common/rb_pipe_allow.h).
 *
 * Two events per write, both recorded:
 *   req  - the dword the DAL asked for (before the remap), when it is in the block.
 *   dest - the dword that reached (or would have reached) the chip, after the remap, when it
 *          is in the block. A write with passed = 0 never reaches the chip.
 * A write whose requested dword is in the block but that the policy refused is a `deny`.
 * A write that the policy passed with a destination in the block is a `pass` (it landed).
 *
 * Nothing here allocates, locks, or logs. The hook calls rb_h1addr_note(); a publish is
 * requested when it returns nonzero, and the refresh thread writes the dal_h1addr_* numbers.
 */
#ifndef RB_H1ADDR_H
#define RB_H1ADDR_H

#include <stdint.h>
#include <string.h>

#define RB_H1_BASE       0x3ba6u
#define RB_H1_N          16u              /* 0x3ba6..0x3bb5 */
#define RB_H1_RING       4u               /* last 4 distinct (dword, value, passed) */
#define RB_H1_EVERY      256u             /* publish request period (events) */

/* Encodings, the same numbers as rb_dcn_addr.h (RB_DCN_ENC_*). Kept local so this header
 * stands alone; hosttest checks they agree. */
#define RB_H1_ENC_DWORD  1u
#define RB_H1_ENC_BYTE   2u

/* rb_h1addr_note() return bits. */
#define RB_H1_WANT_FIRST 0x1u
#define RB_H1_WANT_RING  0x2u
#define RB_H1_WANT_EVERY 0x4u

typedef struct {
    uint32_t req[2];                      /* events whose requested dword is in the block */
    uint32_t pass[2];                     /* writes that landed on a dword in the block */
    uint32_t deny[2];                     /* requested in the block and refused */
    uint32_t moved[2];                    /* requested in the block, passed, landed outside it */
    uint32_t events[2];                   /* every event noted (both kinds) */
    uint32_t dw_pass[RB_H1_N][2];         /* landed writes per dword (by destination) */
    uint32_t dw_deny[RB_H1_N][2];         /* refused writes per dword (by request) */
    uint32_t dw_last[RB_H1_N];            /* last value noted for that dword */
    uint32_t dw_last_pass[RB_H1_N];       /* 1 when that last value landed, 0 when refused */
    uint32_t ring_n;
    uint32_t ring_dw[RB_H1_RING];
    uint32_t ring_val[RB_H1_RING];
    uint32_t ring_pass[RB_H1_RING];
} rb_h1addr_state_t;

static inline int rb_h1_in(uint32_t dw) {
    return (dw >= RB_H1_BASE && dw < RB_H1_BASE + RB_H1_N) ? 1 : 0;
}

/* Dword for an argument in its encoding; -1 when the argument is not a dword address. */
static inline int64_t rb_h1_dw(uint32_t arg, uint32_t enc) {
    if (enc == RB_H1_ENC_DWORD) return (int64_t)arg;
    if (enc == RB_H1_ENC_BYTE && (arg & 3u) == 0u) return (int64_t)(arg >> 2);
    return -1;
}

static inline void rb_h1_inc(uint32_t *lohi) {
    uint64_t v = ((uint64_t)lohi[1] << 32) | lohi[0];
    v++;
    lohi[0] = (uint32_t)v;
    lohi[1] = (uint32_t)(v >> 32);
}

static inline uint64_t rb_h1_get(const uint32_t *lohi) {
    return ((uint64_t)lohi[1] << 32) | lohi[0];
}

static inline int rb_h1_ring_push(rb_h1addr_state_t *st, uint32_t dw, uint32_t val,
                                  uint32_t passed) {
    uint32_t i, n = st->ring_n;
    if (n > RB_H1_RING) n = RB_H1_RING;
    for (i = 0u; i < n; i++)
        if (st->ring_dw[i] == dw && st->ring_val[i] == val && st->ring_pass[i] == passed)
            return 0;
    for (i = RB_H1_RING - 1u; i > 0u; i--) {
        st->ring_dw[i] = st->ring_dw[i - 1u];
        st->ring_val[i] = st->ring_val[i - 1u];
        st->ring_pass[i] = st->ring_pass[i - 1u];
    }
    st->ring_dw[0] = dw;
    st->ring_val[0] = val;
    st->ring_pass[0] = passed;
    if (n < RB_H1_RING) n++;
    st->ring_n = n;
    return 1;
}

/* One DAL write. `req_arg` in `enc` is what the DAL passed; `dest_arg` in the same `enc` is
 * what the policy would send (equal to req_arg when refused); `passed` is the policy's answer.
 * Returns RB_H1_WANT_* bits (0 = nothing to publish). A write touching neither dword is free:
 * it returns 0 without counting. */
static inline uint32_t rb_h1addr_note(rb_h1addr_state_t *st, uint32_t req_arg, uint32_t enc,
                                      uint32_t dest_arg, uint32_t val, uint32_t passed) {
    const int64_t rq = rb_h1_dw(req_arg, enc);
    const int64_t ds = rb_h1_dw(dest_arg, enc);
    const int rq_in = (rq >= 0 && rb_h1_in((uint32_t)rq)) ? 1 : 0;
    const int ds_in = (ds >= 0 && rb_h1_in((uint32_t)ds)) ? 1 : 0;
    uint32_t want = 0u;
    int ring_new = 0;
    uint32_t idx, dw;

    if (!rq_in && !(passed && ds_in))
        return 0u;

    rb_h1_inc(st->events);
    if (rq_in)
        rb_h1_inc(st->req);
    if (passed && ds_in) {
        idx = (uint32_t)ds - RB_H1_BASE;
        dw = (uint32_t)ds;
        rb_h1_inc(st->pass);
        rb_h1_inc(st->dw_pass[idx]);
        st->dw_last[idx] = val;
        st->dw_last_pass[idx] = 1u;
        ring_new = rb_h1_ring_push(st, dw, val, 1u);
    } else if (!passed && rq_in) {
        idx = (uint32_t)rq - RB_H1_BASE;
        dw = (uint32_t)rq;
        rb_h1_inc(st->deny);
        rb_h1_inc(st->dw_deny[idx]);
        st->dw_last[idx] = val;
        st->dw_last_pass[idx] = 0u;
        ring_new = rb_h1_ring_push(st, dw, val, 0u);
    } else if (passed && rq_in) {
        rb_h1_inc(st->moved);                 /* the remap sent it out of the block */
    }

    if (rb_h1_get(st->events) == 1u)
        want |= RB_H1_WANT_FIRST;
    if (ring_new)
        want |= RB_H1_WANT_RING;
    if ((rb_h1_get(st->events) & (RB_H1_EVERY - 1u)) == 0u)
        want |= RB_H1_WANT_EVERY;
    return want;
}

static inline void rb_h1addr_init(rb_h1addr_state_t *st) {
    memset(st, 0, sizeof(*st));
}

#endif /* RB_H1ADDR_H */
