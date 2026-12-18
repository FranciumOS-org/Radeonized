/* rb_tps3.h - 3bnd-aa: -rbgpudaltps3. Pure logic, shared by the plugin and
 * hosttest (tools/hosttest/tps3_test.c).
 *
 * Boot 689 (3bnd-z): channel EQ with TPS4 fails in all 20 attempts. The sink
 * (0x002 = 0xc2, 0x003 = 0x81, journal 3bnd-v) supports TPS3 and TPS4, and the
 * DAL picks TPS4. This hides TPS4 from the DAL: in a native DPCD READ reply that
 * covers DP_MAX_DOWNSPREAD, bit 7 of that byte is cleared before the DAL sees it.
 *
 *   DP_MAX_DOWNSPREAD 0x00003, bit 7 = DP_TPS4_SUPPORTED   (drm_dp.h, vendored
 *   at docs/linux-ref/drm_dp.h in commit f98c612; DP_TPS3_SUPPORTED is 0x002 bit 6)
 *   extended copy 0x02203 (DP_DP13_DPCD_REV 0x2200 + 3), same bit.
 *   LTTPR: no TPS4 bit is defined for the repeaters in the vendored header, so none
 *   is touched.
 *
 * What it does, and only this:
 *   the reply bytes of a native read (action 0x9, a 4-byte header, ACK reply)
 *   whose byte for address 0x00003 or 0x02203 is returned with bit 7 cleared.
 * What it never does: write a register (the state machine only reads what the
 * DAL already sends), touch any other address, any other bit, a write, an I2C
 * transaction, a NACK or DEFER reply, a read before reply setup, or the extra
 * byte the DAL reads after a complete reply.
 *
 * The model is the one rb_trainlog.h verified on the wire (3bnd-w): request bytes
 * are SW_DATA writes (bit 31 = index, byte in bits 8..15), GO is SW_CONTROL bit 0
 * with the byte count in bits 16..20, reply setup is an SW_DATA write with bit 0,
 * and reply bytes are SW_DATA reads with the byte in bits 8..15, the code first.
 */
#ifndef RB_TPS3_H
#define RB_TPS3_H

#include <stdint.h>

#include "rb_aux2rec.h"   /* RB_AUX2_OP_READ / RB_AUX2_OP_WRITE */

#define RB_TPS3_SW_CONTROL  0x5449u   /* AUX_SW_CONTROL, DP_AUX2 BASE_IDX 2 */
#define RB_TPS3_SW_DATA     0x544eu   /* AUX_SW_DATA */
#define RB_TPS3_ADDR_BASE   0x00003u  /* DP_MAX_DOWNSPREAD */
#define RB_TPS3_ADDR_EXT    0x02203u  /* the same byte in the extended block */
#define RB_TPS3_REQ_BYTES   4u        /* a native read request is its 4-byte header */
#define RB_TPS3_ACTION_NREAD 0x90u    /* byte 0 high nibble: native read */
#define RB_TPS3_WIRE_BIT    0x8000u   /* bit 7 of the reply byte at bits 8..15 */
#define RB_TPS3_PERIOD      256u      /* publish every this many native reads */

typedef struct {
    uint8_t  req[32];
    uint32_t req_set;      /* bit i: request index i written since the last GO */
    uint32_t req_idx;      /* next index for an unindexed request write */
    uint32_t txn;          /* 1 while a valid native read waits for its reply */
    uint32_t setup;        /* 1 once the reply setup write has been seen */
    uint32_t pos;          /* 0: the code byte is next; k+1: data byte k is next */
    uint32_t rcode;        /* the reply code byte (ACK 0x0, NACK 0x1, DEFER 0x2 in the high nibble) */
    uint32_t addr;         /* request address */
    uint32_t len;          /* request length (1..16) */
    uint32_t reads;        /* valid native read requests seen */
    uint32_t done_n;       /* native reads whose reply completed (ACK, NACK or DEFER) */
    uint32_t applied;      /* target bytes returned with bit 7 cleared */
    uint32_t changed;      /* of those, the wire byte had bit 7 set */
    uint32_t last_addr;    /* address of the last applied byte */
    uint32_t before;       /* wire byte of the last applied byte */
    uint32_t after;        /* byte returned for the last applied byte */
} rb_tps3_t;

static inline int rb_tps3_is_target(uint32_t a)
{
    return a == RB_TPS3_ADDR_BASE || a == RB_TPS3_ADDR_EXT;
}

/* A write the DAL makes to AUX2. Only the request and the reply setup are read
 * from it; the value is never changed. `dw` is the destination dword. */
static inline void rb_tps3_write(rb_tps3_t *st, uint32_t dw, uint32_t op, uint32_t val)
{
    uint32_t n, full, idx;

    if (!st || op != RB_AUX2_OP_WRITE)
        return;
    if (dw == RB_TPS3_SW_DATA) {
        if ((val & 1u) != 0u) {                    /* reply setup */
            if (st->txn)
                st->setup = 1u;
            return;
        }
        if ((val & 0x80000000u) != 0u)             /* AUTOINCREMENT_DISABLE: index */
            st->req_idx = (val >> 16) & 31u;
        idx = st->req_idx;
        st->req[idx] = (uint8_t)((val >> 8) & 0xffu);
        st->req_set |= 1u << idx;
        st->req_idx = (idx + 1u) & 31u;
        return;
    }
    if (dw == RB_TPS3_SW_CONTROL && (val & 1u) != 0u) {   /* GO */
        n = (val >> 16) & 31u;
        full = (n >= 32u) ? 0xffffffffu : ((1u << n) - 1u);
        st->txn = 0u;
        st->setup = 0u;
        st->pos = 0u;
        if (n == RB_TPS3_REQ_BYTES && (st->req_set & full) == full &&
            (st->req[0] & 0xf0u) == RB_TPS3_ACTION_NREAD) {
            st->txn = 1u;
            st->addr = ((uint32_t)(st->req[0] & 0x0fu) << 16) |
                       ((uint32_t)st->req[1] << 8) | (uint32_t)st->req[2];
            st->len = (uint32_t)st->req[3] + 1u;
            st->reads++;
        }
        st->req_set = 0u;
        st->req_idx = 0u;
    }
}

/* A read the DAL makes of AUX2 SW_DATA. `val` is the wire value; the return is
 * what the DAL receives. Only a target byte of an ACK reply to a valid native
 * read, after reply setup and inside the request length, is changed. */
static inline uint32_t rb_tps3_read(rb_tps3_t *st, uint32_t dw, uint32_t op, uint32_t val)
{
    uint32_t k, a, wire, out;

    if (!st || op != RB_AUX2_OP_READ || dw != RB_TPS3_SW_DATA)
        return val;
    if (st->txn == 0u || st->setup == 0u)          /* stray read, or no reply pending */
        return val;
    if (st->pos == 0u) {                           /* the reply code byte */
        st->rcode = (val >> 8) & 0xffu;
        st->pos = 1u;
        if ((st->rcode >> 4) != 0u) {              /* NACK or DEFER: no data follows */
            st->txn = 0u;
            st->done_n++;
        }
        return val;
    }
    k = st->pos - 1u;
    if (k >= st->len) {                            /* the extra byte after the reply */
        st->txn = 0u;
        st->done_n++;
        return val;
    }
    st->pos++;
    if (k == st->len - 1u) {                       /* last data byte: the extra is next */
        st->txn = 0u;
        st->done_n++;
    }
    a = st->addr + k;
    if (!rb_tps3_is_target(a))
        return val;
    wire = (val >> 8) & 0xffu;
    out = val & ~RB_TPS3_WIRE_BIT;
    st->applied++;
    if ((val & RB_TPS3_WIRE_BIT) != 0u)
        st->changed++;
    st->last_addr = a;
    st->before = wire;
    st->after = (out >> 8) & 0xffu;
    return out;
}

#endif /* RB_TPS3_H */
