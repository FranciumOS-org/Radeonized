/* rb_dig2.h - 3bnd-r: -rbgpudaldig2 readouts. Pure logic, shared by the plugin
 * and hosttest (tools/hosttest/dig2_test.c).
 *
 * Two bounded logs, both recording only. Nothing here decides anything, so a
 * change in these tables can never change a write:
 *   pass  - every DAL write whose FINAL destination is in the DIG2/DP2
 *           allowlist (or the 3bnd-t pipe allowlist) and that was passed: dword,
 *           value, original arg. RB_DIG2_CAP max.
 *   drop  - every DAL write that was DROPPED, keyed by its post-translation
 *           destination dword: distinct addresses, hit count, last value.
 *           RB_DIG2_CAP distinct max; drops of an address past that are counted in
 *           `drop_over`, never silently lost (rule 14).
 */
#ifndef RB_DIG2_H
#define RB_DIG2_H

#include <stdint.h>

#include "rb_dcn_addr.h"
#include "rb_dalwrite.h"

/* 3bnd-t: 1024, up from 256. The drop log must hold every DISTINCT
 * destination the DAL reaches in one boot without losing one (3bnd-s counted
 * 2176 drops past its 256 cap). A destination past 1024 is still counted in
 * drop_over, never silently dropped. */
#define RB_DIG2_CAP 1024u

/* Blob layouts, in dwords. */
#define RB_DIG2_PASS_HDR   3u
#define RB_DIG2_PASS_REC   3u   /* dest, value, original arg */
#define RB_DIG2_PASS_DW    (RB_DIG2_PASS_HDR + RB_DIG2_CAP * RB_DIG2_PASS_REC)
#define RB_DIG2_DROP_HDR   3u
#define RB_DIG2_DROP_REC   3u   /* dest, hits, last value */
#define RB_DIG2_DROP_DW    (RB_DIG2_DROP_HDR + RB_DIG2_CAP * RB_DIG2_DROP_REC)

/* A destination that does not exist for this write (a misaligned or undeclared
 * byte address). Never recorded. */
#define RB_DIG2_NODEST     0xffffffffu

typedef struct {
    uint32_t pass_n;                  /* DIG2/DP2 writes passed              */
    uint32_t pass_rec;                /* records held, <= RB_DIG2_CAP        */
    uint32_t pass_dest[RB_DIG2_CAP];
    uint32_t pass_val[RB_DIG2_CAP];
    uint32_t pass_arg[RB_DIG2_CAP];

    uint32_t drop_n;                  /* every DROP recorded                 */
    uint32_t drop_distinct;           /* distinct destinations, <= cap       */
    uint32_t drop_over;               /* drops of an unrecorded address      */
    uint32_t drop_dest[RB_DIG2_CAP];
    uint32_t drop_hits[RB_DIG2_CAP];
    uint32_t drop_last[RB_DIG2_CAP];
} rb_dig2_t;

/* The dword a write would reach, for the drop log: the remap target when the
 * table moves it, the source otherwise. RB_DIG2_NODEST for an encoding that is
 * not declared or a misaligned byte address. Never changes a decision. */
static inline uint32_t rb_dig2_dest_dw(uint32_t arg, uint32_t enc, uint32_t remap)
{
    uint32_t out = arg;
    uint32_t dw;

    if (enc == RB_DCN_ENC_DWORD) {
        dw = arg;
    } else if (enc == RB_DCN_ENC_BYTE) {
        if (arg & 3u)
            return RB_DIG2_NODEST;
        dw = arg >> 2;
    } else {
        return RB_DIG2_NODEST;
    }
    if (remap != 0u &&
        rb_dcn_dal_action_enc(arg, enc, &out) == RB_DCN_ACT_REDIRECT) {
        return (enc == RB_DCN_ENC_BYTE) ? (out >> 2) : out;
    }
    return dw;
}

/* Record one passed write. `dest` is the final dword. 1 when the caller should
 * publish: the first, and every 256th after it. */
static inline int rb_dig2_note_pass(rb_dig2_t *st, uint32_t dest, uint32_t val,
                                    uint32_t arg)
{
    uint32_t i;
    if (!st)
        return 0;
    st->pass_n++;
    if (st->pass_rec < RB_DIG2_CAP) {
        i = st->pass_rec++;
        st->pass_dest[i] = dest;
        st->pass_val[i]  = val;
        st->pass_arg[i]  = arg;
    }
    return rb_daw_publish_due(st->pass_n);
}

/* Record one dropped write under its destination. 1 when the caller should
 * publish: a new distinct address, or the 1st / every 256th drop. */
static inline int rb_dig2_note_drop(rb_dig2_t *st, uint32_t dest, uint32_t val)
{
    uint32_t i;
    int fresh = 0;
    if (!st || dest == RB_DIG2_NODEST)
        return 0;
    st->drop_n++;
    for (i = 0u; i < st->drop_distinct; i++) {
        if (st->drop_dest[i] == dest) {
            st->drop_hits[i]++;
            st->drop_last[i] = val;
            return rb_daw_publish_due(st->drop_n);
        }
    }
    if (st->drop_distinct < RB_DIG2_CAP) {
        i = st->drop_distinct++;
        st->drop_dest[i] = dest;
        st->drop_hits[i] = 1u;
        st->drop_last[i] = val;
        fresh = 1;
    } else {
        st->drop_over++;
    }
    return (fresh || rb_daw_publish_due(st->drop_n)) ? 1 : 0;
}

/* Pack the pass log: [0] count, [1] records held, [2] count past the cap, then
 * (dest, value, arg) per record. Unused records are zero. */
static inline void rb_dig2_pack_pass(const rb_dig2_t *st, uint32_t *w)
{
    uint32_t i;
    for (i = 0u; i < RB_DIG2_PASS_DW; i++)
        w[i] = 0u;
    w[0] = st->pass_n;
    w[1] = st->pass_rec;
    w[2] = st->pass_n > RB_DIG2_CAP ? st->pass_n - RB_DIG2_CAP : 0u;
    for (i = 0u; i < st->pass_rec; i++) {
        w[RB_DIG2_PASS_HDR + 3u * i + 0u] = st->pass_dest[i];
        w[RB_DIG2_PASS_HDR + 3u * i + 1u] = st->pass_val[i];
        w[RB_DIG2_PASS_HDR + 3u * i + 2u] = st->pass_arg[i];
    }
}

/* Pack the drop log: [0] drops, [1] distinct, [2] drops of unrecorded
 * addresses, then (dest, hits, last value) per distinct address. */
static inline void rb_dig2_pack_drop(const rb_dig2_t *st, uint32_t *w)
{
    uint32_t i;
    for (i = 0u; i < RB_DIG2_DROP_DW; i++)
        w[i] = 0u;
    w[0] = st->drop_n;
    w[1] = st->drop_distinct;
    w[2] = st->drop_over;
    for (i = 0u; i < st->drop_distinct; i++) {
        w[RB_DIG2_DROP_HDR + 3u * i + 0u] = st->drop_dest[i];
        w[RB_DIG2_DROP_HDR + 3u * i + 1u] = st->drop_hits[i];
        w[RB_DIG2_DROP_HDR + 3u * i + 2u] = st->drop_last[i];
    }
}

#endif /* RB_DIG2_H */
