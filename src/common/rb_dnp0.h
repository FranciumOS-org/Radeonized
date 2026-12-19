/* SPDX-License-Identifier: MIT */
/* rb_dnp0.h - 3bnd-bk: -rbgpudalnopipe0. Pure logic, shared by the plugin and
 * hosttest (tools/hosttest/dnp0_test.c).
 *
 * Apple's DAL reads CC_DC_PIPE_DIS in its DCN resource constructors. The
 * register is DCN seg 2 + 0xca: dword 0x358a in dcn_3_0_2 and in dcn_3_1_2
 * (third_party/linux-ref/dcn_3_0_2_offset.h, dcn_3_1_2_offset.h). Bit 0 set
 * means display pipe 0 is harvested.
 *
 * What it does, and only this: the value the DAL receives for dword 0x358a has
 * bit 0 ORed in. Every other dword passes unchanged, and the register is never
 * written. A disarmed state passes the value through and counts nothing.
 *
 * The hook only stages. It never allocates, logs or publishes.
 */
#ifndef RB_DNP0_H
#define RB_DNP0_H

#include <stdint.h>

#define RB_DNP0_DW    0x358au   /* CC_DC_PIPE_DIS, dword address (seg 2 base + 0xca) */
#define RB_DNP0_BIT   0x1u      /* pipe 0 */

typedef struct {
    uint32_t reads;       /* DAL reads of RB_DNP0_DW while armed, saturating */
    uint32_t changed;     /* of those, reads where bit 0 was clear and is now set */
    uint32_t last_orig;   /* value the DAL's read returned before the OR */
    uint32_t last_sent;   /* value handed back to the DAL */
} rb_dnp0_t;

static inline int rb_dnp0_is_target(uint32_t dw)
{
    return dw == RB_DNP0_DW;
}

/* The value the DAL receives. `dw` is the destination dword, `val` the value the
 * read returned. Disarmed, or any other dword: `val` unchanged, nothing counted. */
static inline uint32_t rb_dnp0_read(rb_dnp0_t *st, int armed, uint32_t dw, uint32_t val)
{
    uint32_t out;

    if (!st || !armed || !rb_dnp0_is_target(dw))
        return val;
    if (st->reads != 0xffffffffu)
        st->reads++;
    st->last_orig = val;
    out = val | RB_DNP0_BIT;
    st->last_sent = out;
    if (out != val && st->changed != 0xffffffffu)
        st->changed++;
    return out;
}

#endif /* RB_DNP0_H */
