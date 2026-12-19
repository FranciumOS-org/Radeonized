/* rb_novsc.h - 3bnd-bs: -rbgpudalnovsc. Pure logic, shared by the plugin and
 * hosttest (tools/hosttest/novsc_test.c).
 *
 * FIRST LIGHT (boot 714): Apple's DAL sets DP2_DP_MSA_MISC (0x57ce) to 0x40, which
 * is MSA_MISC1 bit 6 "colorimetry comes from the VSC SDP". The VSC SDP packet
 * writes (VPG2) are dropped on this chip, so the sink never syncs (DPCD 0x205 =
 * 00). Clearing that bit and restarting the stream gave DPCD 0x204 = 81 and
 * 0x205 = 01, and a picture.
 *
 * This clears bit 0x40, and only that bit, in a value the DAL writes to a DP1..3
 * MSA_MISC dword:
 *   DP1_DP_MSA_MISC  dword 0x56ce  (0x220e + 0x34c0, seg 2, BASE_IDX 2)
 *   DP2_DP_MSA_MISC  dword 0x57ce  (0x230e + 0x34c0)
 *   DP3_DP_MSA_MISC  dword 0x58ce  (0x240e + 0x34c0)
 * (offsets from third_party/linux-ref/dcn_3_1_2_offset.h). DP0 (0x55ce, the panel)
 * is never touched. Only 0x57ce is in the DIG2 allow list (rb_dig2_allow.h); 0x56ce
 * and 0x58ce are in neither allow list, so the hook never sees them. They are
 * matched anyway so the guard does not depend on that.
 *
 * The write hook is reached only after rbgpu_dal_allow passed the write, so the
 * DIG2/pipe allow lists decide which instances are covered.
 *
 * The hook never blocks. It only changes the value the DAL hands to the original
 * writer. Counters are plain integers; the plugin stages them for the diag (rule:
 * hooks only stage).
 */
#ifndef RB_NOVSC_H
#define RB_NOVSC_H

#include <stdint.h>

#define RB_NOVSC_DP1_MSA_MISC  0x56ceu   /* DP1_DP_MSA_MISC */
#define RB_NOVSC_DP2_MSA_MISC  0x57ceu   /* DP2_DP_MSA_MISC */
#define RB_NOVSC_DP3_MSA_MISC  0x58ceu   /* DP3_DP_MSA_MISC */
#define RB_NOVSC_BIT           0x40u     /* MSA_MISC1 bit 6: colorimetry from VSC SDP */

typedef struct {
    uint32_t armed;      /* 1 when -rbgpudalnovsc is in effect */
    uint32_t seen;       /* writes to a DP1..3 MSA_MISC dword while armed */
    uint32_t hits;       /* writes whose bit 0x40 was cleared */
    uint32_t last_reg;   /* dword of the last DP1..3 MSA_MISC write seen while armed */
    uint32_t last_in;    /* value the DAL wrote to last_reg */
    uint32_t last_out;   /* value handed to the original writer */
} rb_novsc_t;

/* The dword a DAL write goes to. byte_enc is 1 for byte-addressed writes, where
 * the address is a byte offset and must be dword aligned. Returns 0xffffffff for
 * a misaligned byte address, which never matches a target. */
static inline uint32_t rb_novsc_dword(uint32_t reg, int byte_enc)
{
    if (!byte_enc)
        return reg;
    if ((reg & 3u) != 0u)
        return 0xffffffffu;
    return reg >> 2;
}

static inline int rb_novsc_is_target(uint32_t dw)
{
    return dw == RB_NOVSC_DP1_MSA_MISC || dw == RB_NOVSC_DP2_MSA_MISC ||
           dw == RB_NOVSC_DP3_MSA_MISC;
}

/* The value to hand the original writer. `dw` is the destination dword. Only bit
 * 0x40 of a DP1..3 MSA_MISC write is cleared; every other bit passes through. */
static inline uint32_t rb_novsc_write(rb_novsc_t *st, uint32_t dw, uint32_t val)
{
    uint32_t out;

    if (!st || st->armed == 0u)
        return val;
    if (!rb_novsc_is_target(dw))
        return val;
    out = val & ~RB_NOVSC_BIT;
    st->seen++;
    st->last_reg = dw;
    st->last_in = val;
    st->last_out = out;
    if (out != val)
        st->hits++;
    return out;
}

#endif /* RB_NOVSC_H */
