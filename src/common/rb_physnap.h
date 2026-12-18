/* rb_physnap.h - 3bnd-ac: PHY snapshots around the DMCUB transmitter commands.
 * Pure logic, shared by the plugin and hosttest (tools/hosttest/physnap_test.c).
 *
 * Question: does a DMCUB DIG1 transmitter command (phyid 2: ENABLE, SETUP_VSEMPH,
 * ...) change anything in the PHY? Read-only: no register is written here.
 *
 * When: at each INBOX1 WPTR the filter passes (rb_dmubfilter.h, walk under the
 * MM lock) that carries at least one passed phyid-2 transmitter command. The count
 * is the walk's `passed[RB_DMUBF_C_XMIT]` delta. The walk runs only with
 * -rbgpudmubwin, so without it no record is ever made (walks stays 0).
 *   A  taken before the DAL's WPTR write reaches the hardware.
 *   B  taken at the next AUX2 DPCD 0x202 read that completes (firmware has
 *      consumed the command by then).
 * Only the registers in rb_physnap_tbl are read, and each one must pass the DPCS
 * band guard (rb_dalphy.h). A register whose read is refused or not taken is
 * recorded as not read in the mask, never as a value (rule 14).
 *
 * NOT READ, and why (the DPCS band 0x5de8..0x624e is the wedge band, rb_dalphy.h):
 *   DPCSTX2_DPCSTX_TX_CNTL: not defined in dpcs_4_2_0_offset.h at all. Reading an
 *     undefined offset in the band wedges the display block, so it is never read.
 *   RDPCSTX2_RDPCSTX_CNTL, _CLOCK_CNTL, _PHY_CNTL0..14, _PHY_FUSE0..3 (0x5fa0..0x5fc2):
 *     defined, but in the band and not on the verified DP-alt whitelist. The guard
 *     blocks these reads for the DAL, so they are not read here either. Adding them
 *     is the user's decision: it needs the power-down question answered first.
 */
#ifndef RB_PHYSNAP_H
#define RB_PHYSNAP_H

#include <stdint.h>

#include "rb_dalphy.h"   /* rb_dpg_in_wedge, rb_dpg_is_safe_phy_read */

#define RB_PHYSNAP_N        9u
#define RB_PHYSNAP_CAP      32u                       /* first and last, each */
#define RB_PHYSNAP_UNREAD   0xffffffffu              /* never a value: see the masks */

/* Record: [0] seq, [1] passed phyid-2 transmitter commands in that walk,
 * [2] ms of A, [3] ms of B, [4] flags (bit 0 A, bit 1 B), [5] read masks
 * (bits 0..8 A, bits 16..24 B), [6..6+N) A values, [6+N..6+2N) B values. */
#define RB_PHYSNAP_REC_DW   (6u + 2u * RB_PHYSNAP_N)
/* Header: [0] walks with a passed transmitter, [1] A taken, [2] B taken,
 * [3] B without a pending A, [4] A closed unanswered (superseded), [5] first held,
 * [6] last held, [7] last next slot, [8] version, [9] N, [10] cap, [11] rec dw. */
#define RB_PHYSNAP_HDR_DW   12u
#define RB_PHYSNAP_VER      1u
#define RB_PHYSNAP_DW       (RB_PHYSNAP_HDR_DW + 2u * RB_PHYSNAP_CAP * RB_PHYSNAP_REC_DW)

typedef struct {
    uint32_t dw;      /* absolute BAR5 dword */
    const char *name; /* for the decoder and the log */
} rb_physnap_reg_t;

/* The nine registers read. The addresses are 0x34c0 + the BASE_IDX 2 offset in
 * dpcs_4_2_0_offset.h / dcn_3_1_2_offset.h, except SYMCLKC_CLOCK_ENABLE, which is
 * BASE_IDX 1 (0xc0 + 0xa2 = 0x162, as in rb_pipe_allow.h). */
static const rb_physnap_reg_t rb_physnap_tbl[RB_PHYSNAP_N] = {
    { 0x5fb6u, "RDPCSTX2_RDPCSTX_PHY_CNTL6" },     /* 0x34c0 + 0x2af6, whitelisted */
    { 0x6233u, "RDPCSPIPE0_RDPCSPIPE_PHY_CNTL6" }, /* 0x34c0 + 0x2d73, whitelisted */
    { 0x630bu, "RDPCSPIPE1_RDPCSPIPE_PHY_CNTL6" }, /* 0x34c0 + 0x2e4b, outside band */
    { 0x5d32u, "UNIPHYC_CHANNEL_XBAR_CNTL" },      /* 0x34c0 + 0x2872 */
    { 0x3514u, "PHYCSYMCLK_CLOCK_CNTL" },          /* 0x34c0 + 0x0054 */
    { 0x0162u, "SYMCLKC_CLOCK_ENABLE" },           /* 0x00c0 + 0x00a2 (BASE_IDX 1) */
    { 0x53c6u, "DIO_LINKC_CNTL" },                 /* 0x34c0 + 0x1f06 */
    { 0x5770u, "DIG2_DIG_BE_CNTL" },               /* 0x34c0 + 0x22b0 */
    { 0x5771u, "DIG2_DIG_BE_EN_CNTL" },            /* 0x34c0 + 0x22b1 */
};

static inline uint32_t rb_physnap_dw(uint32_t i)
{
    return (i < RB_PHYSNAP_N) ? rb_physnap_tbl[i].dw : 0u;
}

/* The band guard alone: outside the DPCS wedge band, or on the verified whitelist. */
static inline int rb_physnap_band_ok(uint32_t dw)
{
    if (!rb_dpg_in_wedge(dw))
        return 1;
    return rb_dpg_is_safe_phy_read(dw) ? 1 : 0;
}

/* 1 if register `dw` may be read: in the table AND past the band guard. */
static inline int rb_physnap_allowed(uint32_t dw)
{
    uint32_t i;
    for (i = 0u; i < RB_PHYSNAP_N; i++) {
        if (rb_physnap_tbl[i].dw == dw)
            return rb_physnap_band_ok(dw);
    }
    return 0;
}

typedef struct {
    uint32_t walks;        /* walks that passed a phyid-2 transmitter command */
    uint32_t snaps_a;      /* A taken */
    uint32_t snaps_b;     /* B taken (closed a pending A) */
    uint32_t orphan_b;     /* B asked for with no pending A */
    uint32_t dup;          /* A superseded before its B */
    uint32_t pending;      /* 1 while a record waits for its B */
    uint32_t seq;          /* records created */
    uint32_t pend_first;   /* index in first[], or RB_PHYSNAP_CAP when not there */
    uint32_t pend_last;    /* slot in last[] of the pending record */
    uint32_t first_n;      /* records held in first[] */
    uint32_t last_held;    /* records held in last[] */
    uint32_t last_head;    /* next slot in last[] */
    uint32_t first[RB_PHYSNAP_CAP][RB_PHYSNAP_REC_DW];
    uint32_t last[RB_PHYSNAP_CAP][RB_PHYSNAP_REC_DW];
} rb_physnap_t;

/* Take A: the walk passed `passed` (> 0) phyid-2 transmitter commands. The caller
 * reads the nine registers before the WPTR write and passes them in. amask says
 * which were read. */
static inline void rb_physnap_note_a(rb_physnap_t *st, uint32_t passed, uint32_t ms,
                                     const uint32_t *a, uint32_t amask)
{
    uint32_t *r;
    uint32_t i;
    uint32_t slot;

    if (!st || passed == 0u)
        return;
    if (st->pending) {                       /* the last A never got its B */
        st->dup++;
        st->pending = 0u;
    }
    st->walks++;
    st->snaps_a++;
    st->seq++;
    slot = st->last_head;
    r = st->last[slot];
    for (i = 0u; i < RB_PHYSNAP_REC_DW; i++)
        r[i] = 0u;
    r[0] = st->seq;
    r[1] = passed;
    r[2] = ms;
    r[4] = 1u;                               /* A */
    r[5] = amask & 0x1ffu;
    for (i = 0u; i < RB_PHYSNAP_N; i++)
        r[6u + i] = (amask & (1u << i)) ? a[i] : RB_PHYSNAP_UNREAD;
    st->pend_last = slot;
    st->last_head = (slot + 1u) % RB_PHYSNAP_CAP;
    if (st->last_held < RB_PHYSNAP_CAP)
        st->last_held++;
    st->pend_first = RB_PHYSNAP_CAP;
    if (st->first_n < RB_PHYSNAP_CAP) {
        for (i = 0u; i < RB_PHYSNAP_REC_DW; i++)
            st->first[st->first_n][i] = r[i];
        st->pend_first = st->first_n;
        st->first_n++;
    }
    st->pending = 1u;
}

/* 1 when a B should be taken now (a record waits). */
static inline int rb_physnap_wants_b(const rb_physnap_t *st)
{
    return (st && st->pending) ? 1 : 0;
}

/* Take B: the next completed AUX2 DPCD 0x202 read. Closes the pending A. */
static inline void rb_physnap_note_b(rb_physnap_t *st, uint32_t ms, const uint32_t *b,
                                     uint32_t bmask)
{
    uint32_t i;
    uint32_t *r;

    if (!st)
        return;
    if (!st->pending) {
        st->orphan_b++;
        return;
    }
    r = st->last[st->pend_last];
    for (i = 0u; i < RB_PHYSNAP_N; i++)
        r[6u + RB_PHYSNAP_N + i] = (bmask & (1u << i)) ? b[i] : RB_PHYSNAP_UNREAD;
    r[3] = ms;
    r[4] |= 2u;
    r[5] |= (bmask & 0x1ffu) << 16;
    if (st->pend_first < RB_PHYSNAP_CAP) {
        for (i = 0u; i < RB_PHYSNAP_REC_DW; i++)
            st->first[st->pend_first][i] = r[i];
    }
    st->snaps_b++;
    st->pending = 0u;
}

/* The blob: header, then the first records, then the last ones in slot order. */
static inline void rb_physnap_pack(const rb_physnap_t *st, uint32_t *w)
{
    uint32_t i, j;
    for (i = 0u; i < RB_PHYSNAP_DW; i++)
        w[i] = 0u;
    w[0] = st->walks;
    w[1] = st->snaps_a;
    w[2] = st->snaps_b;
    w[3] = st->orphan_b;
    w[4] = st->dup;
    w[5] = st->first_n;
    w[6] = st->last_held;
    w[7] = st->last_head;
    w[8] = RB_PHYSNAP_VER;
    w[9] = RB_PHYSNAP_N;
    w[10] = RB_PHYSNAP_CAP;
    w[11] = RB_PHYSNAP_REC_DW;
    for (i = 0u; i < st->first_n; i++)
        for (j = 0u; j < RB_PHYSNAP_REC_DW; j++)
            w[RB_PHYSNAP_HDR_DW + i * RB_PHYSNAP_REC_DW + j] = st->first[i][j];
    for (i = 0u; i < RB_PHYSNAP_CAP; i++)
        for (j = 0u; j < RB_PHYSNAP_REC_DW; j++)
            w[RB_PHYSNAP_HDR_DW + RB_PHYSNAP_CAP * RB_PHYSNAP_REC_DW +
              i * RB_PHYSNAP_REC_DW + j] = st->last[i][j];
}

#endif /* RB_PHYSNAP_H */
