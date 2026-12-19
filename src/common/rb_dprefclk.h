/* rb_dprefclk.h - 3bnd-bo: -rbgpudaldprefclk. Pure logic, shared by the plugin and
 * hosttest (tools/hosttest/dprefclk_test.c).
 *
 * 3bnd-bn booted (RBPipe1Snap): OTG1 advances at 49.2 Hz, which is 60 * 600/730.
 * Apple's DAL programs DP_DTO1_MODULO = 730000000, but this chip's DPREFCLK is
 * 600000000, so the DTO runs the pixel clock 730/600 too fast. DP_VID_M = 0x1cf0
 * agrees with the 49.2 Hz reading.
 *
 * This substitutes the DPREFCLK value for that one number, and only that:
 *   DP_DTO1_MODULO  dword 0x146 (0xc0 + 0x0086, segment 1 base 0xc0)
 *   DP_DTO2_MODULO  dword 0x14a (0xc0 + 0x008a)
 *   DP_DTO3_MODULO  dword 0x14e (0xc0 + 0x008e)
 *   (offsets from third_party/linux-ref/dcn_3_1_2_offset.h, BASE_IDX 1)
 * DP_DTO0_MODULO (dword 0x142) is the internal panel and is never touched.
 * A write of exactly 730000000 to one of the three becomes 600000000. Any other
 * value, any other dword, a misaligned byte address, and the disarmed state all
 * pass through unchanged.
 *
 * The hook never blocks. It only rewrites the value the DAL hands to the original
 * writer. Counters are plain integers; the plugin stages them for the diag (rule:
 * hooks only stage).
 */
#ifndef RB_DPREFCLK_H
#define RB_DPREFCLK_H

#include <stdint.h>

#define RB_DPREF_SEG1          0xc0u          /* segment 1 base for DCN 3.1.2 */
#define RB_DPREF_DTO1_MOD_OFF  0x0086u        /* DP_DTO1_MODULO, BASE_IDX 1 */
#define RB_DPREF_DTO2_MOD_OFF  0x008au        /* DP_DTO2_MODULO, BASE_IDX 1 */
#define RB_DPREF_DTO3_MOD_OFF  0x008eu        /* DP_DTO3_MODULO, BASE_IDX 1 */
#define RB_DPREF_DTO1_MOD      (RB_DPREF_SEG1 + RB_DPREF_DTO1_MOD_OFF)   /* 0x146 */
#define RB_DPREF_DTO2_MOD      (RB_DPREF_SEG1 + RB_DPREF_DTO2_MOD_OFF)   /* 0x14a */
#define RB_DPREF_DTO3_MOD      (RB_DPREF_SEG1 + RB_DPREF_DTO3_MOD_OFF)   /* 0x14e */
#define RB_DPREF_FROM          730000000u     /* what Apple's DAL programs */
#define RB_DPREF_TO            600000000u     /* this chip's DPREFCLK */

typedef struct {
    uint32_t armed;      /* 1 when -rbgpudaldprefclk is in effect */
    uint32_t hits;       /* writes substituted (730000000 -> 600000000) */
    uint32_t last_reg;   /* dword of the last DTO1..3 modulo write seen while armed */
} rb_dprefclk_t;

/* The dword a DAL write goes to. byte_enc is 1 for byte-addressed writes, where
 * the address is a byte offset and must be dword aligned. Returns 0xffffffff for
 * a misaligned byte address, which never matches a target. */
static inline uint32_t rb_dprefclk_dword(uint32_t reg, int byte_enc)
{
    if (!byte_enc)
        return reg;
    if ((reg & 3u) != 0u)
        return 0xffffffffu;
    return reg >> 2;
}

static inline int rb_dprefclk_is_target(uint32_t dw)
{
    return dw == RB_DPREF_DTO1_MOD || dw == RB_DPREF_DTO2_MOD || dw == RB_DPREF_DTO3_MOD;
}

/* The value to hand the original writer. `dw` is the destination dword. Only the
 * exact pair (DTO1..3 modulo, 730000000) is changed. */
static inline uint32_t rb_dprefclk_write(rb_dprefclk_t *st, uint32_t dw, uint32_t val)
{
    if (!st || st->armed == 0u)
        return val;
    if (!rb_dprefclk_is_target(dw))
        return val;
    st->last_reg = dw;
    if (val != RB_DPREF_FROM)
        return val;
    st->hits++;
    return RB_DPREF_TO;
}

#endif /* RB_DPREFCLK_H */
