/* SPDX-License-Identifier: MIT */
/* rb_aux2rec.h - 3bnd-t: the AUX2 conversation, recorded (recording only).
 *
 * Pure logic, shared by the plugin and hosttest (tools/hosttest/aux2rec_test.c).
 * Decoded on the host by tools/re/aux_decode.py.
 *
 * Every AUX2 register access the DAL makes with the DAL path armed is offered
 * here: a write (through the write hooks) or a read (through the hooked read
 * routes), with the register dword and the value. Two bounded logs:
 *   first - the first RB_AUX2_FIRST_CAP runs, in order.
 *   last  - the most recent RB_AUX2_LAST_CAP runs, in order (a ring).
 * A RUN is a maximal sequence of identical consecutive accesses (same op,
 * dword, value). A run is stored once with a repeat count, so the DAL's status
 * polling (the same SW_STATUS read again and again) costs one entry.
 *
 * Nothing here decides anything. A return value says only whether the caller
 * should publish; the caller never reads back a decision from this file.
 */
#ifndef RB_AUX2REC_H
#define RB_AUX2REC_H

#include <stdint.h>

#define RB_AUX2_FIRST_CAP   1024u
#define RB_AUX2_LAST_CAP    4096u
#define RB_AUX2_OP_READ     1u
#define RB_AUX2_OP_WRITE    2u
/* Publish cadence, in ACCESSES offered (runs and repeats alike): the first, and
 * every 128th. A repeat still counts, so a long poll keeps the blob moving. */
#define RB_AUX2_PUB_EVERY   128u

/* Blob layout, in dwords: a 4-dword header, then 4 dwords per run
 * (op, dword, value, repeat). */
#define RB_AUX2_HDR_DW      4u
#define RB_AUX2_REC_DW      4u
#define RB_AUX2_FIRST_DW    (RB_AUX2_HDR_DW + RB_AUX2_FIRST_CAP * RB_AUX2_REC_DW)
#define RB_AUX2_LAST_DW     (RB_AUX2_HDR_DW + RB_AUX2_LAST_CAP * RB_AUX2_REC_DW)

typedef struct {
    uint32_t op;     /* RB_AUX2_OP_READ / RB_AUX2_OP_WRITE */
    uint32_t dw;     /* absolute BAR5 dword of the AUX2 register */
    uint32_t val;    /* value written, or value the read returned */
    uint32_t rep;    /* consecutive accesses this run stands for, saturating */
} rb_aux2_rec_t;

typedef struct {
    uint32_t events;                       /* accesses offered, saturating */
    uint32_t runs;                         /* runs created, monotonic, saturating */
    uint32_t first_n;                      /* runs held in `first`, <= FIRST_CAP */
    uint32_t first_over;                   /* runs that did not fit in `first` */
    uint32_t last_head;                    /* next slot in `last` */
    uint32_t last_held;                    /* runs held in `last`, <= LAST_CAP */
    uint32_t cur_valid;                    /* 1 once a run exists */
    int32_t  cur_first;                    /* index in `first` of the current run, or -1 */
    rb_aux2_rec_t cur;                     /* the current (newest) run */
    rb_aux2_rec_t first[RB_AUX2_FIRST_CAP];
    rb_aux2_rec_t last[RB_AUX2_LAST_CAP];
} rb_aux2_t;

/* Saturating add of one. */
static inline uint32_t rb_aux2_sat_inc(uint32_t x)
{
    return (x == 0xffffffffu) ? x : x + 1u;
}

/* The publish cadence: the first access, then every RB_AUX2_PUB_EVERY. */
static inline int rb_aux2_pub_due(uint32_t events)
{
    return (events == 1u || (events % RB_AUX2_PUB_EVERY) == 0u) ? 1 : 0;
}

static inline int rb_aux2_same_run(const rb_aux2_rec_t *r, uint32_t op,
                                   uint32_t dw, uint32_t val)
{
    return (r->op == op && r->dw == dw && r->val == val) ? 1 : 0;
}

/* Offer one access. Returns 1 when the caller should publish. Never fails and
 * never changes anything the DAL sees. */
static inline int rb_aux2_note(rb_aux2_t *st, uint32_t op, uint32_t dw,
                               uint32_t val)
{
    rb_aux2_rec_t r;
    uint32_t slot;

    if (!st)
        return 0;
    st->events = rb_aux2_sat_inc(st->events);

    if (st->cur_valid && rb_aux2_same_run(&st->cur, op, dw, val)) {
        /* Identical to the newest run: count it there, in the ring, and in
         * `first` when that run is held there. */
        st->cur.rep = rb_aux2_sat_inc(st->cur.rep);
        slot = (st->last_head + RB_AUX2_LAST_CAP - 1u) % RB_AUX2_LAST_CAP;
        st->last[slot].rep = st->cur.rep;
        if (st->cur_first >= 0)
            st->first[st->cur_first].rep = st->cur.rep;
        return rb_aux2_pub_due(st->events);
    }

    r.op = op;
    r.dw = dw;
    r.val = val;
    r.rep = 1u;
    st->cur = r;
    st->cur_valid = 1u;
    st->runs = rb_aux2_sat_inc(st->runs);

    st->last[st->last_head] = r;
    st->last_head = (st->last_head + 1u) % RB_AUX2_LAST_CAP;
    if (st->last_held < RB_AUX2_LAST_CAP)
        st->last_held++;

    if (st->first_n < RB_AUX2_FIRST_CAP) {
        st->cur_first = (int32_t)st->first_n;
        st->first[st->first_n++] = r;
    } else {
        st->cur_first = -1;
        st->first_over++;
    }
    return rb_aux2_pub_due(st->events);
}

/* Pack the first-run log: [0] events, [1] runs held, [2] runs not held, [3]
 * runs created. Then (op, dw, val, rep) per run, in order. */
static inline void rb_aux2_pack_first(const rb_aux2_t *st, uint32_t *w)
{
    uint32_t i;
    for (i = 0u; i < RB_AUX2_FIRST_DW; i++)
        w[i] = 0u;
    w[0] = st->events;
    w[1] = st->first_n;
    w[2] = st->first_over;
    w[3] = st->runs;
    for (i = 0u; i < st->first_n; i++) {
        const uint32_t b = RB_AUX2_HDR_DW + RB_AUX2_REC_DW * i;
        w[b + 0u] = st->first[i].op;
        w[b + 1u] = st->first[i].dw;
        w[b + 2u] = st->first[i].val;
        w[b + 3u] = st->first[i].rep;
    }
}

/* Pack the ring: [0] events, [1] runs held, [2] next slot, [3] runs created.
 * The entries are stored in slot order, NOT chronological order: a reader takes
 * the oldest run first, which is slot 0 while the ring is not full and slot
 * `next slot` once it is (rb_aux2_ring_start). */
static inline void rb_aux2_pack_last(const rb_aux2_t *st, uint32_t *w)
{
    uint32_t i;
    for (i = 0u; i < RB_AUX2_LAST_DW; i++)
        w[i] = 0u;
    w[0] = st->events;
    w[1] = st->last_held;
    w[2] = st->last_head;
    w[3] = st->runs;
    for (i = 0u; i < st->last_held; i++) {
        const uint32_t b = RB_AUX2_HDR_DW + RB_AUX2_REC_DW * i;
        w[b + 0u] = st->last[i].op;
        w[b + 1u] = st->last[i].dw;
        w[b + 2u] = st->last[i].val;
        w[b + 3u] = st->last[i].rep;
    }
}

/* The slot holding the OLDEST run in a ring of `held` runs with the next free
 * slot at `head`. Chronological order is then (start + k) % LAST_CAP for
 * k in [0, held). */
static inline uint32_t rb_aux2_ring_start(uint32_t held, uint32_t head)
{
    return (held == RB_AUX2_LAST_CAP) ? (head % RB_AUX2_LAST_CAP) : 0u;
}

#endif /* RB_AUX2REC_H */
