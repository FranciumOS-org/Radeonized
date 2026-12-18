/* rb_digen.h - 3bnd-y: -rbgpudaldig2 DIG2 enable. Pure logic, shared by the
 * plugin and hosttest (tools/hosttest/digen_test.c).
 *
 * Boot 688 (journal 3bnd-x): DIG2_DIG_BE_EN_CNTL (0x5771) reads 0x100 in all 390
 * snapshots through training. DIG_ENABLE (bit 0) never sets, although the DAL's
 * DMCUB transmitter ENABLE is passed. Linux only READS this register
 * (dcn10_is_dig_enabled, rb_digbe.h): the firmware's transmitter command sets it.
 * So this is an experiment, not a copy of the driver.
 *
 * What it does, and only this:
 *   at a DAL write of DP2_DP_DPHY_TRAINING_PATTERN_SEL (0x57d8) or
 *   DP2_DP_VID_STREAM_CNTL (0x57cc) that the allowlist passes, read DIG2_DIG_BE_EN_CNTL
 *   with the DAL's original read; if bit 0 is clear and the read is not all-ones,
 *   write (value | 1) with the original write and read back.
 *
 * What it never does: clear a bit; write any other instance (only 0x5771, DIG2);
 * act when disarmed (-rbgpunodigen, or -rbgpudaldig2 not in force) or when the
 * DAL self pointer is not a kalloc address.
 */
#ifndef RB_DIGEN_H
#define RB_DIGEN_H

#include <stdint.h>

#include "rb_dcn_addr.h"

/* Absolute dwords (BASE_IDX 2 base 0x34c0 + the offset in dcn_3_1_2_offset.h). */
#define RB_DIGEN_BASE         0x34c0u
#define RB_DIGEN_TPS_DW      0x57d8u   /* DP2_DP_DPHY_TRAINING_PATTERN_SEL, 0x2318 */
#define RB_DIGEN_VID_DW      0x57ccu   /* DP2_DP_VID_STREAM_CNTL,           0x230c */
#define RB_DIGEN_BE_EN_DW    0x5771u   /* DIG2_DIG_BE_EN_CNTL,              0x22b1 */

#define RB_DIGEN_ENABLE_BIT  0x1u      /* DIG_ENABLE, bit 0 */
#define RB_DIGEN_NO_READ     0xffffffffu

/* rb_digen_gate verdicts. */
#define RB_DIGEN_GATE_NO      0u   /* not armed, not DIG2, or not a trigger */
#define RB_DIGEN_GATE_READ    1u   /* a trigger we act on: read BE_EN first */
#define RB_DIGEN_GATE_NOSELF  2u   /* a trigger, but no usable DAL self pointer */

/* The dword a write reaches, from the units of the register argument. A
 * misaligned byte address is RB_DIGEN_NO_READ, which is never a trigger. */
static inline uint32_t rb_digen_dw(uint32_t arg, uint32_t enc)
{
    if (enc == RB_DCN_ENC_DWORD)
        return arg;
    if (enc == RB_DCN_ENC_BYTE)
        return (arg & 3u) ? RB_DIGEN_NO_READ : (arg >> 2);
    return RB_DIGEN_NO_READ;
}

static inline int rb_digen_is_trigger(uint32_t dw)
{
    return dw == RB_DIGEN_TPS_DW || dw == RB_DIGEN_VID_DW;
}

/* Only DIG2's BE_EN_CNTL is ever written. DIG0 (0x5571) and DIG1 (0x5671) are
 * refused here by name, and hosttest pins it (rule 48). */
static inline int rb_digen_target_ok(uint32_t dw)
{
    return dw == RB_DIGEN_BE_EN_DW;
}

/* The gate, before any read. `armed` is -rbgpudaldig2 in force and not
 * -rbgpunodigen. `self_ok` is rb_vhs_self_ok() of the DAL self pointer. */
static inline uint32_t rb_digen_gate(uint32_t dw, uint32_t armed, uint32_t enc,
                                     uint32_t self_ok)
{
    if (armed == 0u || enc == RB_DCN_ENC_NONE || !rb_digen_is_trigger(dw))
        return RB_DIGEN_GATE_NO;
    if (self_ok == 0u)
        return RB_DIGEN_GATE_NOSELF;
    return RB_DIGEN_GATE_READ;
}

/* The only value ever written: the read with bit 0 set. Every other bit is
 * kept, so a write can never clear anything. */
static inline uint32_t rb_digen_value(uint32_t cur)
{
    return cur | RB_DIGEN_ENABLE_BIT;
}

typedef struct {
    uint32_t checks;        /* triggers that passed the gate (read taken)       */
    uint32_t already;       /* checks that found bit 0 set: no write            */
    uint32_t reads_bad;     /* checks that read all-ones: no write              */
    uint32_t noself;        /* triggers with no usable self pointer             */
    uint32_t sets;          /* writes made (value | 1)                          */
    uint32_t set_fail;      /* read-back after a set still shows bit 0 clear    */
    uint32_t cleared_again; /* a later check found bit 0 clear after a set      */
    uint32_t was_set;       /* 1 once a set has read back set this boot         */
    uint32_t before;        /* last value read at a check                       */
    uint32_t after;         /* last read-back after a set                       */
    uint32_t last_trig;     /* last trigger dword                               */
    uint32_t last_ms;       /* uptime ms of the last trigger (rbgpu_uptime_ms32) */
} rb_digen_t;

/* Called with the read taken at a gated trigger. Returns 1 when the caller must
 * write rb_digen_value(cur) with the original write and then read back. */
static inline uint32_t rb_digen_plan(rb_digen_t *st, uint32_t trig, uint32_t cur,
                                     uint32_t ms)
{
    st->checks++;
    st->before = cur;
    st->last_trig = trig;
    st->last_ms = ms;
    if (cur == RB_DIGEN_NO_READ) {
        st->reads_bad++;
        return 0u;
    }
    if (st->was_set != 0u && (cur & RB_DIGEN_ENABLE_BIT) == 0u)
        st->cleared_again++;
    if ((cur & RB_DIGEN_ENABLE_BIT) != 0u) {
        st->already++;
        return 0u;
    }
    return 1u;
}

/* Called after the write and its read-back. */
static inline void rb_digen_note_set(rb_digen_t *st, uint32_t back)
{
    st->sets++;
    st->after = back;
    if (back == RB_DIGEN_NO_READ || (back & RB_DIGEN_ENABLE_BIT) == 0u) {
        st->set_fail++;
    } else {
        st->was_set = 1u;
    }
}

static inline void rb_digen_note_noself(rb_digen_t *st)
{
    st->noself++;
}

#endif /* RB_DIGEN_H */
