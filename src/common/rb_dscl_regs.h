/* SPDX-License-Identifier: MIT */
/* B3: DPP0/HUBP0 register map and pure encoders for the scaled tier.
 *
 * Offsets are from third_party/linux-ref/dcn_3_1_2_offset.h (Linux v6.6),
 * masks/shifts from dcn_3_1_2_sh_mask.h (same tag). Every B3 register is
 * BASE_IDX 2. tools/hosttest/b3_test.c _Static_asserts each value against
 * those headers. This header contains no write to hardware; the snapshot
 * reader only reads the caller's existing BAR5 mapping.
 *
 * Deliberately NOT written by B3: DSCL_UPDATE (v6.6 never touches it;
 * semantics unknown), OTG clocks/raster, PHY, DP link, backlight, voltage.
 */
#ifndef RB_DSCL_REGS_H
#define RB_DSCL_REGS_H

#include <stdint.h>

#include "rb_dscl.h"

#define RB_DSCL_REG_SEG 2u

/* HUBP0 (BASE_IDX 2). */
#define RB_DSCL_REG_HUBP_SURFACE_CONFIG_OFF   0x05e5u
#define RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF      0x05e6u
#define RB_DSCL_REG_HUBP_TILING_CONFIG_OFF    0x05e7u
#define RB_DSCL_REG_HUBP_PITCH_OFF            0x0607u
#define RB_DSCL_REG_HUBP_VP_START_OFF         0x05e9u
#define RB_DSCL_REG_HUBP_VP_DIM_OFF           0x05eau
#define RB_DSCL_REG_HUBP_VP_START_C_OFF       0x05ebu
#define RB_DSCL_REG_HUBP_VP_DIM_C_OFF         0x05ecu

/* DPP0 / DSCL0 (BASE_IDX 2). */
#define RB_DSCL_REG_DPP_MPC_SIZE_OFF          0x0d13u
#define RB_DSCL_REG_DSCL_SCL_MODE_OFF         0x0cfbu
#define RB_DSCL_REG_DSCL_TAP_CONTROL_OFF      0x0cfcu
#define RB_DSCL_REG_DSCL_CONTROL_OFF          0x0cfdu
#define RB_DSCL_REG_DSCL_H_RATIO_OFF          0x0d00u
#define RB_DSCL_REG_DSCL_H_INIT_OFF           0x0d01u
#define RB_DSCL_REG_DSCL_H_RATIO_C_OFF        0x0d02u
#define RB_DSCL_REG_DSCL_H_INIT_C_OFF         0x0d03u
#define RB_DSCL_REG_DSCL_V_RATIO_OFF          0x0d04u
#define RB_DSCL_REG_DSCL_V_INIT_OFF           0x0d05u
#define RB_DSCL_REG_DSCL_V_INIT_BOT_OFF       0x0d06u
#define RB_DSCL_REG_DSCL_V_RATIO_C_OFF        0x0d07u
#define RB_DSCL_REG_DSCL_V_INIT_C_OFF         0x0d08u
#define RB_DSCL_REG_DSCL_V_INIT_BOT_C_OFF     0x0d09u
#define RB_DSCL_REG_DSCL_COEF_SELECT_OFF      0x0cf9u
#define RB_DSCL_REG_DSCL_COEF_DATA_OFF        0x0cfau
#define RB_DSCL_REG_DSCL_RECOUT_START_OFF     0x0d11u
#define RB_DSCL_REG_DSCL_RECOUT_SIZE_OFF      0x0d12u
#define RB_DSCL_REG_DSCL_LB_MEMORY_CTRL_OFF   0x0d15u

#define RB_DSCL_HUBP_PITCH__PITCH_MASK        0x00003fffu
#define RB_DSCL_HUBP_VP__X_SHIFT              0u
#define RB_DSCL_HUBP_VP__X_MASK               0x00003fffu
#define RB_DSCL_HUBP_VP__Y_SHIFT              16u
#define RB_DSCL_HUBP_VP__Y_MASK               0x3fff0000u
#define RB_DSCL_HUBP_VP__W_SHIFT              0u
#define RB_DSCL_HUBP_VP__W_MASK               0x00003fffu
#define RB_DSCL_HUBP_VP__H_SHIFT              16u
#define RB_DSCL_HUBP_VP__H_MASK               0x3fff0000u

#define RB_DSCL_MPC_SIZE__W_SHIFT             0u
#define RB_DSCL_MPC_SIZE__W_MASK              0x00003fffu
#define RB_DSCL_MPC_SIZE__H_SHIFT             16u
#define RB_DSCL_MPC_SIZE__H_MASK              0x3fff0000u

#define RB_DSCL_SCL_MODE__DSCL_MODE_SHIFT      0u
#define RB_DSCL_SCL_MODE__DSCL_MODE_MASK       0x00000007u
#define RB_DSCL_SCL_MODE__COEF_SELECT_SHIFT    8u
#define RB_DSCL_SCL_MODE__COEF_SELECT_MASK     0x00000100u
#define RB_DSCL_SCL_MODE__COEF_CURRENT_SHIFT   12u
#define RB_DSCL_SCL_MODE__COEF_CURRENT_MASK    0x00001000u
#define RB_DSCL_SCL_MODE__CHROMA_COEF_SHIFT    16u
#define RB_DSCL_SCL_MODE__CHROMA_COEF_MASK     0x00010000u
#define RB_DSCL_SCL_MODE__ALPHA_COEF_SHIFT     20u
#define RB_DSCL_SCL_MODE__ALPHA_COEF_MASK      0x00100000u
#define RB_DSCL_SCL_MODE__COEF_RD_SHIFT        24u
#define RB_DSCL_SCL_MODE__COEF_RD_MASK         0x01000000u
#define RB_DSCL_B3_SCL_MODE_444_RGB            1u

#define RB_DSCL_TAP__V_SHIFT                   0u
#define RB_DSCL_TAP__V_MASK                    0x00000007u
#define RB_DSCL_TAP__H_SHIFT                   4u
#define RB_DSCL_TAP__H_MASK                    0x00000070u
#define RB_DSCL_TAP__V_C_SHIFT                 8u
#define RB_DSCL_TAP__V_C_MASK                  0x00000700u
#define RB_DSCL_TAP__H_C_SHIFT                 12u
#define RB_DSCL_TAP__H_C_MASK                  0x00007000u

#define RB_DSCL_CONTROL__BOUNDARY_SHIFT        0u
#define RB_DSCL_CONTROL__BOUNDARY_MASK         0x00000001u

#define RB_DSCL_RATIO__RATIO_MASK              0x07ffffffu
#define RB_DSCL_RATIO_ENCODE_SHIFT             5u
#define RB_DSCL_INIT__FRAC_MASK                0x00ffffffu
#define RB_DSCL_INIT__INT_SHIFT                24u
#define RB_DSCL_INIT__INT_MASK                 0x0f000000u
#define RB_DSCL_INIT_FRAC_ENCODE_SHIFT         5u

#define RB_DSCL_COEF_SEL__PAIR_SHIFT           0u
#define RB_DSCL_COEF_SEL__PAIR_MASK            0x00000003u
#define RB_DSCL_COEF_SEL__PHASE_SHIFT          8u
#define RB_DSCL_COEF_SEL__PHASE_MASK           0x00003f00u
#define RB_DSCL_COEF_SEL__TYPE_SHIFT           16u
#define RB_DSCL_COEF_SEL__TYPE_MASK            0x00070000u

#define RB_DSCL_COEF_DATA__EVEN_SHIFT          0u
#define RB_DSCL_COEF_DATA__EVEN_MASK           0x00003fffu
#define RB_DSCL_COEF_DATA__EVEN_EN_SHIFT       15u
#define RB_DSCL_COEF_DATA__EVEN_EN_MASK        0x00008000u
#define RB_DSCL_COEF_DATA__ODD_SHIFT           16u
#define RB_DSCL_COEF_DATA__ODD_MASK            0x3fff0000u
#define RB_DSCL_COEF_DATA__ODD_EN_SHIFT        31u
#define RB_DSCL_COEF_DATA__ODD_EN_MASK         0x80000000u

#define RB_DSCL_RECOUT_START__X_SHIFT          0u
#define RB_DSCL_RECOUT_START__X_MASK           0x00001fffu
#define RB_DSCL_RECOUT_START__Y_SHIFT          16u
#define RB_DSCL_RECOUT_START__Y_MASK           0x1fff0000u
#define RB_DSCL_RECOUT_SIZE__W_SHIFT           0u
#define RB_DSCL_RECOUT_SIZE__W_MASK            0x00003fffu
#define RB_DSCL_RECOUT_SIZE__H_SHIFT           16u
#define RB_DSCL_RECOUT_SIZE__H_MASK            0x3fff0000u

#define RB_DSCL_LB__MEMORY_CONFIG_SHIFT        0u
#define RB_DSCL_LB__MEMORY_CONFIG_MASK         0x00000003u
#define RB_DSCL_LB__MAX_PARTITIONS_SHIFT       8u
#define RB_DSCL_LB__MAX_PARTITIONS_MASK        0x00003f00u
#define RB_DSCL_LB__NUM_PARTITIONS_SHIFT       16u
#define RB_DSCL_LB__NUM_PARTITIONS_MASK        0x007f0000u
#define RB_DSCL_LB__NUM_PARTITIONS_C_SHIFT     24u
#define RB_DSCL_LB__NUM_PARTITIONS_C_MASK      0x7f000000u
#define RB_DSCL_LB_MAX_PARTITIONS              63u

static inline uint32_t rb_dscl_field_put(uint32_t word, uint32_t mask,
                                         unsigned shift, uint32_t value)
{
    return (word & ~mask) | ((value << shift) & mask);
}

static inline uint32_t rb_dscl_ratio_field(uint32_t ratio_q19)
{
    return (ratio_q19 << RB_DSCL_RATIO_ENCODE_SHIFT) &
           RB_DSCL_RATIO__RATIO_MASK;
}

static inline uint32_t rb_dscl_init_field(uint32_t init_q19)
{
    const uint32_t integer = (init_q19 >> 19) & 0xfu;
    const uint32_t fraction =
        (init_q19 & 0x7ffffu) << RB_DSCL_INIT_FRAC_ENCODE_SHIFT;

    return (integer << RB_DSCL_INIT__INT_SHIFT) |
           (fraction & RB_DSCL_INIT__FRAC_MASK);
}

static inline uint32_t rb_dscl_tap_control_field(uint32_t h_taps,
                                                 uint32_t v_taps)
{
    return (((h_taps - 1u) & 0x7u) << RB_DSCL_TAP__H_SHIFT) |
           ((v_taps - 1u) & 0x7u) |
           (((h_taps - 1u) & 0x7u) << RB_DSCL_TAP__H_C_SHIFT) |
           (((v_taps - 1u) & 0x7u) << RB_DSCL_TAP__V_C_SHIFT);
}

static inline uint32_t rb_dscl_coef_select_field(uint32_t pair,
                                                 uint32_t phase,
                                                 uint32_t filter_type)
{
    return ((pair << RB_DSCL_COEF_SEL__PAIR_SHIFT) &
            RB_DSCL_COEF_SEL__PAIR_MASK) |
           ((phase << RB_DSCL_COEF_SEL__PHASE_SHIFT) &
            RB_DSCL_COEF_SEL__PHASE_MASK) |
           ((filter_type << RB_DSCL_COEF_SEL__TYPE_SHIFT) &
            RB_DSCL_COEF_SEL__TYPE_MASK);
}

static inline uint32_t rb_dscl_coef_data_field(uint16_t even, int even_en,
                                               uint16_t odd, int odd_en)
{
    uint32_t w = 0;

    if (even_en) {
        w |= RB_DSCL_COEF_DATA__EVEN_EN_MASK;
    }
    if (odd_en) {
        w |= RB_DSCL_COEF_DATA__ODD_EN_MASK;
    }
    w |= ((uint32_t)(even & 0x3fffu) << RB_DSCL_COEF_DATA__EVEN_SHIFT) &
         RB_DSCL_COEF_DATA__EVEN_MASK;
    w |= ((uint32_t)(odd & 0x3fffu) << RB_DSCL_COEF_DATA__ODD_SHIFT) &
         RB_DSCL_COEF_DATA__ODD_MASK;
    return w;
}

static inline uint32_t rb_dscl_lb_memory_ctrl_field(uint32_t lb_config)
{
    return ((lb_config << RB_DSCL_LB__MEMORY_CONFIG_SHIFT) &
            RB_DSCL_LB__MEMORY_CONFIG_MASK) |
           ((RB_DSCL_LB_MAX_PARTITIONS << RB_DSCL_LB__MAX_PARTITIONS_SHIFT) &
            RB_DSCL_LB__MAX_PARTITIONS_MASK);
}

struct rb_dscl_snapshot {
    uint32_t hubp_surface_config;
    uint32_t hubp_addr_config;
    uint32_t hubp_tiling_config;
    uint32_t hubp_pitch;
    uint32_t hubp_vp_start;
    uint32_t hubp_vp_dim;
    uint32_t hubp_vp_start_c;
    uint32_t hubp_vp_dim_c;
    uint32_t dscl_coef_select;
    uint32_t dscl_coef_data;
    uint32_t dscl_scl_mode;
    uint32_t dscl_tap_control;
    uint32_t dscl_control;
    uint32_t dscl_h_ratio;
    uint32_t dscl_h_init;
    uint32_t dscl_v_ratio;
    uint32_t dscl_v_init;
    uint32_t dscl_v_init_bot;
    uint32_t dscl_h_ratio_c;
    uint32_t dscl_h_init_c;
    uint32_t dscl_v_ratio_c;
    uint32_t dscl_v_init_c;
    uint32_t dscl_v_init_bot_c;
    uint32_t dscl_recout_start;
    uint32_t dscl_recout_size;
    uint32_t dpp_mpc_size;
    uint32_t dscl_lb_memory_ctrl;
};

/* Raw reads only; writes *out on success. Returns 0 success, 1 refusal. */
static inline int rb_dscl_snapshot_read(const volatile uint32_t *regs,
                                        uint32_t seg,
                                        struct rb_dscl_snapshot *out)
{
    struct rb_dscl_snapshot s;

    if (!regs || !out) {
        return 1;
    }
    s.hubp_surface_config = regs[seg + RB_DSCL_REG_HUBP_SURFACE_CONFIG_OFF];
    s.hubp_addr_config = regs[seg + RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF];
    s.hubp_tiling_config = regs[seg + RB_DSCL_REG_HUBP_TILING_CONFIG_OFF];
    s.hubp_pitch = regs[seg + RB_DSCL_REG_HUBP_PITCH_OFF];
    s.hubp_vp_start = regs[seg + RB_DSCL_REG_HUBP_VP_START_OFF];
    s.hubp_vp_dim = regs[seg + RB_DSCL_REG_HUBP_VP_DIM_OFF];
    s.hubp_vp_start_c = regs[seg + RB_DSCL_REG_HUBP_VP_START_C_OFF];
    s.hubp_vp_dim_c = regs[seg + RB_DSCL_REG_HUBP_VP_DIM_C_OFF];
    s.dscl_coef_select = regs[seg + RB_DSCL_REG_DSCL_COEF_SELECT_OFF];
    s.dscl_coef_data = regs[seg + RB_DSCL_REG_DSCL_COEF_DATA_OFF];
    s.dscl_scl_mode = regs[seg + RB_DSCL_REG_DSCL_SCL_MODE_OFF];
    s.dscl_tap_control = regs[seg + RB_DSCL_REG_DSCL_TAP_CONTROL_OFF];
    s.dscl_control = regs[seg + RB_DSCL_REG_DSCL_CONTROL_OFF];
    s.dscl_h_ratio = regs[seg + RB_DSCL_REG_DSCL_H_RATIO_OFF];
    s.dscl_h_init = regs[seg + RB_DSCL_REG_DSCL_H_INIT_OFF];
    s.dscl_v_ratio = regs[seg + RB_DSCL_REG_DSCL_V_RATIO_OFF];
    s.dscl_v_init = regs[seg + RB_DSCL_REG_DSCL_V_INIT_OFF];
    s.dscl_v_init_bot = regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_OFF];
    s.dscl_h_ratio_c = regs[seg + RB_DSCL_REG_DSCL_H_RATIO_C_OFF];
    s.dscl_h_init_c = regs[seg + RB_DSCL_REG_DSCL_H_INIT_C_OFF];
    s.dscl_v_ratio_c = regs[seg + RB_DSCL_REG_DSCL_V_RATIO_C_OFF];
    s.dscl_v_init_c = regs[seg + RB_DSCL_REG_DSCL_V_INIT_C_OFF];
    s.dscl_v_init_bot_c = regs[seg + RB_DSCL_REG_DSCL_V_INIT_BOT_C_OFF];
    s.dscl_recout_start = regs[seg + RB_DSCL_REG_DSCL_RECOUT_START_OFF];
    s.dscl_recout_size = regs[seg + RB_DSCL_REG_DSCL_RECOUT_SIZE_OFF];
    s.dpp_mpc_size = regs[seg + RB_DSCL_REG_DPP_MPC_SIZE_OFF];
    s.dscl_lb_memory_ctrl = regs[seg + RB_DSCL_REG_DSCL_LB_MEMORY_CTRL_OFF];
    *out = s;
    return 0;
}

struct rb_dscl_words {
    uint32_t hubp_pitch;
    uint32_t hubp_vp_start;
    uint32_t hubp_vp_dim;
    uint32_t hubp_vp_start_c;
    uint32_t hubp_vp_dim_c;
    uint32_t dpp_mpc_size;
    uint32_t dscl_scl_mode;
    uint32_t dscl_tap_control;
    uint32_t dscl_control;
    uint32_t dscl_h_ratio;
    uint32_t dscl_h_init;
    uint32_t dscl_v_ratio;
    uint32_t dscl_v_init;
    uint32_t dscl_v_init_bot;
    uint32_t dscl_h_ratio_c;
    uint32_t dscl_h_init_c;
    uint32_t dscl_v_ratio_c;
    uint32_t dscl_v_init_c;
    uint32_t dscl_v_init_bot_c;
    uint32_t dscl_recout_start;
    uint32_t dscl_recout_size;
    uint32_t dscl_lb_memory_ctrl;
};

/* Encode target words for a validated plan. Writes *out only on success. */
static inline int rb_dscl_words_build(const struct rb_dscl_plan *p,
                                      struct rb_dscl_words *out)
{
    struct rb_dscl_words w;
    uint32_t viewport_w;
    uint32_t viewport_h;
    uint32_t v_init_bot_q19;

    if (!p || !out) {
        return RB_DSCL_E_ARGS;
    }
    if (rb_dscl_plan_check(p) != RB_DSCL_OK) {
        return RB_DSCL_E_RATIO;
    }
    if (p->h_taps != 4u || p->v_taps != 3u ||
        p->lb_config != RB_DSCL_LB_2) {
        return RB_DSCL_E_RATIO;
    }
    if (!rb_dscl_linux_coef_4tap(p->h_ratio_q19) ||
        !rb_dscl_linux_coef_3tap(p->v_ratio_q19)) {
        return RB_DSCL_E_TABLE;
    }
    viewport_w = rb_dscl_linux_viewport_width(p->h_ratio_q19, p->dst_w);
    viewport_h = rb_dscl_linux_viewport_width(p->v_ratio_q19, p->dst_h);
    v_init_bot_q19 = p->v_init_q19 + p->v_ratio_q19;

    w.hubp_pitch = (rb_dscl_aligned_stride_px(p->src_w) - 1u) &
                   RB_DSCL_HUBP_PITCH__PITCH_MASK;
    w.hubp_vp_start = 0u;
    w.hubp_vp_dim =
        ((viewport_h << RB_DSCL_HUBP_VP__H_SHIFT) &
         RB_DSCL_HUBP_VP__H_MASK) |
        ((viewport_w << RB_DSCL_HUBP_VP__W_SHIFT) &
         RB_DSCL_HUBP_VP__W_MASK);
    w.hubp_vp_start_c = w.hubp_vp_start;
    w.hubp_vp_dim_c = w.hubp_vp_dim;
    w.dpp_mpc_size =
        ((p->dst_h << RB_DSCL_MPC_SIZE__H_SHIFT) &
         RB_DSCL_MPC_SIZE__H_MASK) |
        ((p->dst_w << RB_DSCL_MPC_SIZE__W_SHIFT) &
         RB_DSCL_MPC_SIZE__W_MASK);
    w.dscl_scl_mode =
        (RB_DSCL_B3_SCL_MODE_444_RGB << RB_DSCL_SCL_MODE__DSCL_MODE_SHIFT) &
        RB_DSCL_SCL_MODE__DSCL_MODE_MASK;
    w.dscl_tap_control = rb_dscl_tap_control_field(p->h_taps, p->v_taps);
    w.dscl_control = 0u;
    w.dscl_h_ratio = rb_dscl_ratio_field(p->h_ratio_q19);
    w.dscl_v_ratio = rb_dscl_ratio_field(p->v_ratio_q19);
    w.dscl_h_init = rb_dscl_init_field(p->h_init_q19);
    w.dscl_v_init = rb_dscl_init_field(p->v_init_q19);
    w.dscl_v_init_bot = rb_dscl_init_field(v_init_bot_q19);
    w.dscl_h_ratio_c = w.dscl_h_ratio;
    w.dscl_v_ratio_c = w.dscl_v_ratio;
    w.dscl_h_init_c = w.dscl_h_init;
    w.dscl_v_init_c = w.dscl_v_init;
    w.dscl_v_init_bot_c = w.dscl_v_init_bot;
    w.dscl_recout_start = 0u;
    w.dscl_recout_size =
        ((p->dst_h << RB_DSCL_RECOUT_SIZE__H_SHIFT) &
         RB_DSCL_RECOUT_SIZE__H_MASK) |
        ((p->dst_w << RB_DSCL_RECOUT_SIZE__W_SHIFT) &
         RB_DSCL_RECOUT_SIZE__W_MASK);
    w.dscl_lb_memory_ctrl =
        rb_dscl_lb_memory_ctrl_field(p->lb_config);
    *out = w;
    return RB_DSCL_OK;
}

#endif /* RB_DSCL_REGS_H */
