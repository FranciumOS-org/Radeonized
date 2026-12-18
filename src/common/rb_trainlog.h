/* SPDX-License-Identifier: MIT */
/* rb_trainlog.h - 3bnd-w: the DisplayPort training log (recording only).
 *
 * Pure logic, shared by the plugin and hosttest (tools/hosttest/trainlog_test.c).
 * Decoded on the host by tools/re/train_decode.py.
 *
 * What it does. The DAL's AUX2 conversation (rb_aux2rec.h) is reassembled into
 * transactions: the request bytes (SW_DATA writes, indexed by bit31 / bits
 * 16..20, data in bits 8..15), the GO (SW_CONTROL bit0, length bits 16..20),
 * the reply setup (SW_DATA write bit0), and the reply bytes (SW_DATA reads,
 * data in bits 8..15, first byte = reply code). A completed native DPCD
 * transaction that is in the log filter becomes one entry.
 *
 * DEDUPE IS AT THE SOURCE, NOT IN HERE. The DAL reaches each raw register
 * access through wrappers: dalAtomWriteRegister32 and AmdBiosParserHelper::
 * writeReg32 tail-call writeReg32 (2-arg) through vtable +0x138, and
 * dalAtomReadRegister32 tail-calls hwReadReg32 through vtable +0x148. The
 * recorder of 3bnd-t hooks both, so every access appears twice in a row
 * (RBAux2First: W x2, R x2). The plugin feeds this file only from the raw
 * accessors (hwReadReg32, readValidateReg32, writeReg32 2-arg). The 4-arg
 * writeReg32 is a read-modify-write (hwReadReg32, then writeReg32 2-arg), so it
 * is not fed either. Value-based dedupe is NOT used: a DPCD reply of 00 00 00 is
 * three real reads. `nested` is therefore not a parameter here.
 *
 * Entries. A log entry is one completed transaction: seq, DPCD address, rw,
 * length, uptime ms at completion, reply code (reply[0] >> 4: 0 ACK, 1 NACK,
 * 2 DEFER, the reference convention of tools/re/aux_decode.py), up to 16 data
 * bytes (write payload, or read reply after the code), and, for training
 * registers, a snapshot of DCN 3.1.2 registers read back through the DAL's
 * original raw read.
 *
 * Two bounded logs: `first` (the first RB_TRAIN_FIRST_CAP entries) and `last`
 * (the newest RB_TRAIN_LAST_CAP entries, a ring). `total` counts every entry.
 *
 * Nothing here decides anything. The return value of rb_train_offer says only
 * whether the caller should publish; the DAL never reads a result from here.
 */
#ifndef RB_TRAINLOG_H
#define RB_TRAINLOG_H

#include <stdint.h>
#include "rb_aux2rec.h"   /* RB_AUX2_OP_READ / RB_AUX2_OP_WRITE, rb_aux2_sat_inc */

#define RB_TRAIN_FIRST_CAP   128u
#define RB_TRAIN_LAST_CAP    768u
#define RB_TRAIN_DATA_MAX    16u
#define RB_TRAIN_REPLY_MAX   17u       /* reply code + 16 data bytes */
#define RB_TRAIN_REQ_MAX     32u       /* a request is at most 31 bytes (5-bit count) */
#define RB_TRAIN_SNAP_N      18u     /* 3bnd-y: 13 -> 18 */
#define RB_TRAIN_HDR_DW      9u
#define RB_TRAIN_ENT_DW      (9u + RB_TRAIN_SNAP_N)   /* 27 dwords per entry (v3) */
#define RB_TRAIN_FIRST_DW    (RB_TRAIN_HDR_DW + RB_TRAIN_FIRST_CAP * RB_TRAIN_ENT_DW)
#define RB_TRAIN_LAST_DW     (RB_TRAIN_HDR_DW + RB_TRAIN_LAST_CAP * RB_TRAIN_ENT_DW)
#define RB_TRAIN_PUB_EVERY   8u        /* publish every 8th entry, and the first */
#define RB_TRAIN_VER         3u     /* v2: 13 snapshot dwords, 22 per entry */

/* DP_AUX2 dwords (BASE_IDX 2, 0x34c0 + offset; dcn_3_1_2_offset.h). */
#define RB_TRAIN_AUX_LO      0x5448u
#define RB_TRAIN_AUX_HI      0x545fu
#define RB_TRAIN_SW_CONTROL  0x5449u
#define RB_TRAIN_SW_STATUS   0x544cu
#define RB_TRAIN_SW_DATA     0x544eu

#define RB_TRAIN_ACT_DPCD_WR 0x80u
#define RB_TRAIN_ACT_DPCD_RD 0x90u

/* Entry flags. */
#define RB_TRAIN_F_SNAP      (1u << 0)  /* snapshot taken */
#define RB_TRAIN_F_INCOMPLETE (1u << 1) /* closed before the reply was complete */
#define RB_TRAIN_F_LENMIS    (1u << 2)  /* write payload bytes != header length */
#define RB_TRAIN_F_TRUNC     (1u << 3)  /* more than 16 data bytes; first 16 kept */
#define RB_TRAIN_F_NOSNAP    (1u << 4)  /* snapshot wanted, not taken */
#define RB_TRAIN_F_EXTRA     (1u << 5)  /* the DAL read one reply byte past the reply: `extra` */

#define RB_TRAIN_CODE_NONE   0xffu

/* The register snapshot, in entry order. Absolute BAR5 dwords, DCN 3.1.2.
 * Every one is named in dcn_3_1_2_offset.h; none is an undefined offset (the
 * 0x5dee wedge of boot 155820 was one). The decoder carries the same names. */
static inline uint32_t rb_train_snap_dw(uint32_t i)
{
    static const uint32_t tbl[RB_TRAIN_SNAP_N] = {
        0x57d8u,  /* 0 DP2_DP_DPHY_TRAINING_PATTERN_SEL  0x2318 */
        0x57d7u,  /* 1 DP2_DP_DPHY_CNTL                  0x2317 */
        0x57deu,  /* 2 DP2_DP_DPHY_SCRAM_CNTL            0x231e */
        0x57c8u,  /* 3 DP2_DP_LINK_CNTL                  0x2308 */
        0x57ddu,  /* 4 DP2_DP_DPHY_PRBS_CNTL             0x231d */
        0x57cfu,  /* 5 DP2_DP_DPHY_INTERNAL_CTRL         0x230f */
        0x57d3u,  /* 6 DP2_DP_LINK_FRAMING_CNTL          0x2313 */
        0x57ccu,  /* 7 DP2_DP_VID_STREAM_CNTL            0x230c */
        0x574bu,  /* 8 DIG2_DIG_FE_CNTL                  0x228b */
        0x5770u,  /* 9 DIG2_DIG_BE_CNTL                  0x22b0 */
        0x5771u,  /* 10 DIG2_DIG_BE_EN_CNTL              0x22b1 */
        0x57d9u,  /* 11 DP2_DP_DPHY_SYM0                 0x2319 */
        0x57cbu,  /* 12 DP2_DP_CONFIG                    0x230b */
        0x5751u,  /* 13 DIG2_DIG_FIFO_STATUS             0x2291 (3bnd-y) */
        0x574eu,  /* 14 DIG2_DIG_CLOCK_PATTERN           0x228e (3bnd-y) */
        0x574fu,  /* 15 DIG2_DIG_TEST_PATTERN            0x228f (3bnd-y) */
        0x5fb6u,  /* 16 RDPCSTX2_RDPCSTX_PHY_CNTL6       0x2af6 (3bnd-y, rb_dpalt_dw(2)) */
        0x5571u,  /* 17 DIG0_DIG_BE_EN_CNTL              0x20b1 (3bnd-y, read only: the panel) */
    };
    return (i < RB_TRAIN_SNAP_N) ? tbl[i] : 0u;
}

/* Action byte -> rw. 0 for anything that is not a native DPCD request (I2C-over-
 * AUX and the rest are not logged). */
static inline uint32_t rb_train_rw_of(uint32_t action)
{
    if (action == RB_TRAIN_ACT_DPCD_WR)
        return RB_AUX2_OP_WRITE;
    if (action == RB_TRAIN_ACT_DPCD_RD)
        return RB_AUX2_OP_READ;
    return 0u;
}

/* The log filter. Writes: 0x100..0x111, 0x600, 0xF0000..0xF00FF. Reads:
 * 0x200..0x207, 0x2201, 0x200C..0x200E. The address is the request's start. */
static inline int rb_train_logged(uint32_t rw, uint32_t addr)
{
    if (rw == RB_AUX2_OP_WRITE)
        return ((addr >= 0x100u && addr <= 0x111u) || addr == 0x600u ||
                (addr >= 0xF0000u && addr <= 0xF00FFu)) ? 1 : 0;
    if (rw == RB_AUX2_OP_READ)
        return ((addr >= 0x200u && addr <= 0x207u) || addr == 0x2201u ||
                (addr >= 0x200Cu && addr <= 0x200Eu)) ? 1 : 0;
    return 0;
}

/* Which logged transactions carry the register snapshot. */
static inline int rb_train_snapped(uint32_t rw, uint32_t addr)
{
    if (rw == RB_AUX2_OP_WRITE)
        return (addr == 0x102u || addr == 0x103u) ? 1 : 0;
    if (rw == RB_AUX2_OP_READ)
        return (addr == 0x200u || addr == 0x202u) ? 1 : 0;
    return 0;
}

/* Publish cadence, in ENTRIES: the first, every RB_TRAIN_PUB_EVERY-th, and any
 * write to a training pattern register (0x102 or 0x103). */
static inline int rb_train_pub_due(uint32_t total, uint32_t rw, uint32_t addr)
{
    if (total == 1u || (total % RB_TRAIN_PUB_EVERY) == 0u)
        return 1;
    return (rw == RB_AUX2_OP_WRITE && (addr == 0x102u || addr == 0x103u)) ? 1 : 0;
}

typedef struct {
    uint32_t seq;                          /* 1-based, saturating */
    uint32_t addr;                         /* DPCD address */
    uint32_t rw;                           /* RB_AUX2_OP_READ / WRITE */
    uint32_t len;                          /* header length, saturating at 255 */
    uint32_t flags;                        /* RB_TRAIN_F_* */
    uint32_t ms;                           /* uptime ms at completion */
    uint32_t code;                         /* reply[0] >> 4, or RB_TRAIN_CODE_NONE */
    uint32_t raw0;                         /* reply[0] as read */
    uint32_t nreply;                       /* reply bytes seen, saturating at 255 */
    uint32_t ndata;                        /* data bytes kept, <= 16 */
    uint32_t extra;                        /* the byte read past the reply, valid with F_EXTRA */
    uint8_t  data[RB_TRAIN_DATA_MAX];      /* write payload, or read data after the code */
    uint32_t snap[RB_TRAIN_SNAP_N];        /* valid when RB_TRAIN_F_SNAP */
} rb_train_ent_t;

/* One transaction between its GO and its reply. */
typedef struct {
    uint32_t valid;                        /* a logged transaction is open */
    uint32_t rw;
    uint32_t addr;
    uint32_t len;                          /* header length */
    uint32_t expected;                     /* reply bytes that complete it */
    uint32_t nreply;                       /* reply bytes seen */
    uint32_t nreq;                         /* request bytes at GO */
    uint32_t flags;
    uint8_t  req[RB_TRAIN_REQ_MAX];        /* the request, as sent */
    uint8_t  reply[RB_TRAIN_REPLY_MAX];
} rb_train_pend_t;

typedef struct {
    uint32_t events;                       /* accesses offered, saturating */
    uint32_t total;                        /* entries made, saturating */
    uint32_t first_n;                      /* entries held in `first` */
    uint32_t first_over;                   /* entries not held in `first` */
    uint32_t last_head;                    /* next slot in `last` */
    uint32_t last_held;                    /* entries held in `last` */
    uint32_t stray;                        /* reply reads with no reply setup */
    uint32_t badreq;                       /* GO with a short or incomplete request */
    uint32_t req_idx;                      /* next SW_DATA index */
    uint32_t req_set;                      /* bit i: request byte i has been written */
    uint32_t reply_mode;                   /* reply setup seen for the open transaction */
    uint32_t extra_n;                      /* reply reads past a completed reply */
    uint32_t done_ok;                      /* the last finished entry is still addressable */
    uint32_t done_slot;                    /* its slot in `last` */
    uint32_t done_in_first;                /* 1 when it is also held in `first` */
    uint32_t done_first;                   /* its index in `first` */
    uint8_t  req[RB_TRAIN_REQ_MAX];
    rb_train_pend_t pend;
    rb_train_ent_t first[RB_TRAIN_FIRST_CAP];
    rb_train_ent_t last[RB_TRAIN_LAST_CAP];
} rb_train_t;

/* The snapshot reader. `out` gets RB_TRAIN_SNAP_N dwords. Returns 0 when read,
 * nonzero when the reader has no receiver (the entry then carries NOSNAP). */
typedef struct {
    void *ctx;
    int (*snap)(void *ctx, uint32_t *out);
} rb_train_io_t;

/* Store a finished entry. Returns the publish decision. */
static inline int rb_train_finish(rb_train_t *st, const rb_train_io_t *io,
                                  uint32_t complete, uint32_t ms)
{
    rb_train_ent_t e;
    uint32_t i, nd, flags;

    if (!st->pend.valid)
        return 0;
    for (i = 0u; i < RB_TRAIN_DATA_MAX; i++)
        e.data[i] = 0u;
    for (i = 0u; i < RB_TRAIN_SNAP_N; i++)
        e.snap[i] = 0u;

    e.seq = rb_aux2_sat_inc(st->total);
    e.addr = st->pend.addr;
    e.rw = st->pend.rw;
    e.len = st->pend.len > 255u ? 255u : st->pend.len;
    e.ms = ms;
    e.nreply = st->pend.nreply > 255u ? 255u : st->pend.nreply;
    flags = st->pend.flags;
    if (!complete)
        flags |= RB_TRAIN_F_INCOMPLETE;
    if (st->pend.nreply > 0u) {
        e.raw0 = st->pend.reply[0];
        e.code = e.raw0 >> 4;
    } else {
        e.raw0 = 0u;
        e.code = RB_TRAIN_CODE_NONE;
    }

    /* Data: a write keeps its payload (request bytes 4..), a read keeps the
     * reply after the code. Only bytes actually seen are kept. */
    nd = 0u;
    if (st->pend.rw == RB_AUX2_OP_WRITE) {
        if (st->pend.nreq > 4u)
            nd = st->pend.nreq - 4u;
        if (nd > RB_TRAIN_DATA_MAX)
            nd = RB_TRAIN_DATA_MAX;
        for (i = 0u; i < nd; i++)
            e.data[i] = st->pend.req[4u + i];
    } else {
        if (st->pend.nreply > 1u) {
            nd = st->pend.nreply - 1u;
            if (nd > st->pend.len)
                nd = st->pend.len;
        }
        if (nd > RB_TRAIN_DATA_MAX)
            nd = RB_TRAIN_DATA_MAX;
        if (nd > RB_TRAIN_REPLY_MAX - 1u)
            nd = RB_TRAIN_REPLY_MAX - 1u;
        for (i = 0u; i < nd; i++)
            e.data[i] = st->pend.reply[1u + i];
    }
    e.ndata = nd;
    if (st->pend.len > RB_TRAIN_DATA_MAX)
        flags |= RB_TRAIN_F_TRUNC;
    if (rb_train_snapped(e.rw, e.addr)) {
        if (io && io->snap && io->snap(io->ctx, e.snap) == 0)
            flags |= RB_TRAIN_F_SNAP;
        else
            flags |= RB_TRAIN_F_NOSNAP;
    }
    e.flags = flags;

    st->total = e.seq;
    st->last[st->last_head] = e;
    st->last_head = (st->last_head + 1u) % RB_TRAIN_LAST_CAP;
    if (st->last_held < RB_TRAIN_LAST_CAP)
        st->last_held++;
    if (st->first_n < RB_TRAIN_FIRST_CAP)
        st->first[st->first_n++] = e;
    else
        st->first_over = rb_aux2_sat_inc(st->first_over);

    st->done_ok = 1u;
    st->done_slot = (st->last_head + RB_TRAIN_LAST_CAP - 1u) % RB_TRAIN_LAST_CAP;
    st->done_in_first = (st->first_n > 0u && st->first[st->first_n - 1u].seq == e.seq) ? 1u : 0u;
    st->done_first = st->first_n - st->done_in_first;
    st->pend.valid = 0u;
    /* An abnormal entry (NACK, DEFER, or cut short) is published at once: the
     * entries around a failed phase are the ones the cadence would miss. */
    if ((e.flags & RB_TRAIN_F_INCOMPLETE) != 0u)
        return 1;
    if (e.code != RB_TRAIN_CODE_NONE && e.code != 0u)
        return 1;
    return rb_train_pub_due(st->total, e.rw, e.addr);
}

/* A GO: close any open transaction (incomplete), then open this one if it is
 * in the log. The request bytes are consumed here. */
static inline int rb_train_go(rb_train_t *st, const rb_train_io_t *io,
                              uint32_t n, uint32_t ms)
{
    uint32_t i, rw, addr, len, missing, pub = 0u;
    const uint8_t *r = st->req;

    if (st->pend.valid)
        pub = (uint32_t)rb_train_finish(st, io, 0u, ms);
    st->reply_mode = 0u;
    st->pend.valid = 0u;
    st->done_ok = 0u;

    st->pend.nreq = n;
    for (i = 0u; i < n && i < RB_TRAIN_REQ_MAX; i++)
        st->pend.req[i] = r[i];
    missing = (~st->req_set) & ((1u << n) - 1u);
    st->req_idx = 0u;
    st->req_set = 0u;

    if (n < 4u || missing != 0u) {
        st->badreq = rb_aux2_sat_inc(st->badreq);
        return (int)pub;
    }
    rw = rb_train_rw_of(r[0] & 0xF0u);
    addr = ((uint32_t)(r[0] & 0x0Fu) << 16) | ((uint32_t)r[1] << 8) | (uint32_t)r[2];
    len = (uint32_t)r[3] + 1u;
    if (rw == 0u || !rb_train_logged(rw, addr))
        return (int)pub;

    st->pend.valid = 1u;
    st->pend.rw = rw;
    st->pend.addr = addr;
    st->pend.len = len;
    st->pend.expected = (rw == RB_AUX2_OP_READ) ? 1u + len : 1u;
    st->pend.nreply = 0u;
    st->pend.flags = 0u;
    if (rw == RB_AUX2_OP_WRITE && (n - 4u) != len)
        st->pend.flags |= RB_TRAIN_F_LENMIS;
    return (int)pub;
}

/* Offer one raw AUX2 access. `op` is RB_AUX2_OP_READ or _WRITE, `dw` the
 * absolute dword, `val` the value written or read. Returns 1 when the caller
 * should publish. Never changes what the DAL sees; the only outside call is the
 * snapshot reader, which the caller supplies and which reads. */
static inline int rb_train_offer(rb_train_t *st, const rb_train_io_t *io,
                                 uint32_t op, uint32_t dw, uint32_t val,
                                 uint32_t ms)
{
    uint32_t idx;

    if (!st)
        return 0;
    st->events = rb_aux2_sat_inc(st->events);

    if (dw == RB_TRAIN_SW_DATA) {
        if (op == RB_AUX2_OP_WRITE) {
            if ((val & 1u) != 0u) {                 /* reply setup */
                if (st->pend.valid)
                    st->reply_mode = 1u;
                return 0;
            }
            /* A request byte starts the next transaction: the reply burst of the
             * last one is over, so a read after this is no extra of its. */
            st->done_ok = 0u;
            if ((val & 0x80000000u) != 0u)          /* AUTOINCREMENT_DISABLE: set index */
                st->req_idx = (val >> 16) & 31u;
            idx = st->req_idx;
            st->req[idx] = (uint8_t)((val >> 8) & 0xffu);
            st->req_set |= 1u << idx;
            st->req_idx = (idx + 1u) & 31u;
            return 0;
        }
        if (op == RB_AUX2_OP_READ) {
            if (!st->pend.valid) {
                /* A byte past a completed reply: the DAL reads one more than the
                 * reply length (every DPCD read in boot-pipe-peer.txt). Recorded
                 * on the entry it follows, never dropped. */
                if (st->reply_mode && st->done_ok) {
                    uint32_t b = (val >> 8) & 0xffu;
                    st->extra_n = rb_aux2_sat_inc(st->extra_n);
                    if (!(st->last[st->done_slot].flags & RB_TRAIN_F_EXTRA)) {
                        st->last[st->done_slot].flags |= RB_TRAIN_F_EXTRA;
                        st->last[st->done_slot].extra = b;
                        if (st->done_in_first) {
                            st->first[st->done_first].flags |= RB_TRAIN_F_EXTRA;
                            st->first[st->done_first].extra = b;
                        }
                    }
                }
                return 0;
            }
            if (!st->reply_mode) {
                st->stray = rb_aux2_sat_inc(st->stray);
                return 0;
            }
            if (st->pend.nreply < RB_TRAIN_REPLY_MAX)
                st->pend.reply[st->pend.nreply] = (uint8_t)((val >> 8) & 0xffu);
            st->pend.nreply = rb_aux2_sat_inc(st->pend.nreply);
            /* A NACK or DEFER reply is the code alone: no data follows, so the
             * transaction is complete on its first byte. */
            if (st->pend.nreply >= st->pend.expected ||
                (st->pend.nreply == 1u && (((val >> 8) & 0xffu) >> 4) != 0u))
                return rb_train_finish(st, io, 1u, ms);
            return 0;
        }
        return 0;
    }
    if (dw == RB_TRAIN_SW_CONTROL && op == RB_AUX2_OP_WRITE && (val & 1u) != 0u)
        return rb_train_go(st, io, (val >> 16) & 31u, ms);
    return 0;
}

static inline uint32_t rb_train_ring_start(uint32_t held, uint32_t head)
{
    return (held == RB_TRAIN_LAST_CAP) ? (head % RB_TRAIN_LAST_CAP) : 0u;
}

static inline void rb_train_pack_ent(const rb_train_ent_t *e, uint32_t *w)
{
    uint32_t i, k;
    w[0] = e->seq;
    w[1] = e->addr;
    w[2] = (e->rw & 0xffu) | ((e->len & 0xffu) << 8) | ((e->flags & 0xffu) << 16) |
           ((e->extra & 0xffu) << 24);
    w[3] = e->ms;
    w[4] = (e->code & 0xffu) | ((e->raw0 & 0xffu) << 8) |
           ((e->nreply & 0xffu) << 16) | ((e->ndata & 0xffu) << 24);
    for (k = 0u; k < RB_TRAIN_DATA_MAX / 4u; k++) {
        w[5u + k] = (uint32_t)e->data[4u * k] |
                    ((uint32_t)e->data[4u * k + 1u] << 8) |
                    ((uint32_t)e->data[4u * k + 2u] << 16) |
                    ((uint32_t)e->data[4u * k + 3u] << 24);
    }
    for (i = 0u; i < RB_TRAIN_SNAP_N; i++)
        w[9u + i] = e->snap[i];
}

/* first: [0] total, [1] held, [2] not held, [3] events, [4] stray, [5] badreq,
 * [6] cap, [7] version, [8] extra reply reads. Then ENT_DW dwords per entry, in arrival order. */
static inline void rb_train_pack_first(const rb_train_t *st, uint32_t *w)
{
    uint32_t i;
    for (i = 0u; i < RB_TRAIN_FIRST_DW; i++)
        w[i] = 0u;
    w[0] = st->total;
    w[1] = st->first_n;
    w[2] = st->first_over;
    w[3] = st->events;
    w[4] = st->stray;
    w[5] = st->badreq;
    w[6] = RB_TRAIN_FIRST_CAP;
    w[7] = RB_TRAIN_VER;
    w[8] = st->extra_n;
    for (i = 0u; i < st->first_n; i++)
        rb_train_pack_ent(&st->first[i], &w[RB_TRAIN_HDR_DW + RB_TRAIN_ENT_DW * i]);
}

/* last: [0] total, [1] held, [2] next slot, [3] events, [4] stray, [5] badreq,
 * [6] cap, [7] version, [8] extra reply reads. Entries are in SLOT order; a reader starts at
 * rb_train_ring_start(held, next slot). */
static inline void rb_train_pack_last(const rb_train_t *st, uint32_t *w)
{
    uint32_t i;
    for (i = 0u; i < RB_TRAIN_LAST_DW; i++)
        w[i] = 0u;
    w[0] = st->total;
    w[1] = st->last_held;
    w[2] = st->last_head;
    w[3] = st->events;
    w[4] = st->stray;
    w[5] = st->badreq;
    w[6] = RB_TRAIN_LAST_CAP;
    w[7] = RB_TRAIN_VER;
    w[8] = st->extra_n;
    for (i = 0u; i < st->last_held; i++)
        rb_train_pack_ent(&st->last[i], &w[RB_TRAIN_HDR_DW + RB_TRAIN_ENT_DW * i]);
}

#endif /* RB_TRAINLOG_H */
