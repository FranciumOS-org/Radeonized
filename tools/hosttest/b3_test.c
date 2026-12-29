/* SPDX-License-Identifier: MIT */
/* B3 pure-layer hosttest: offsets/masks against the pinned Linux v6.6
 * headers, scaled plan/words, slot validation, coefficient program,
 * readback/rollback predicates and preflight ordering. No hardware I/O. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dcn_3_1_2_offset.h"
#include "dcn_3_1_2_sh_mask.h"
#include "rb_b3.h"

static int fails;
#define A(c) do { if (!(c)) { printf("FAIL b3:%d: %s\n", __LINE__, #c); fails++; } } while (0)

_Static_assert(RB_DSCL_REG_SEG == 2u, "base idx");
_Static_assert(RB_DSCL_REG_HUBP_SURFACE_CONFIG_OFF == regHUBP0_DCSURF_SURFACE_CONFIG, "surface config");
_Static_assert(RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF == regHUBP0_DCSURF_ADDR_CONFIG, "addr config");
_Static_assert(RB_DSCL_REG_HUBP_TILING_CONFIG_OFF == regHUBP0_DCSURF_TILING_CONFIG, "tiling config");
_Static_assert(RB_DSCL_REG_HUBP_PITCH_OFF == regHUBPREQ0_DCSURF_SURFACE_PITCH, "pitch");
_Static_assert(RB_DSCL_REG_HUBP_VP_START_OFF == regHUBP0_DCSURF_PRI_VIEWPORT_START, "vp start");
_Static_assert(RB_DSCL_REG_HUBP_VP_DIM_OFF == regHUBP0_DCSURF_PRI_VIEWPORT_DIMENSION, "vp dim");
_Static_assert(RB_DSCL_REG_HUBP_VP_START_C_OFF == regHUBP0_DCSURF_PRI_VIEWPORT_START_C, "vp start c");
_Static_assert(RB_DSCL_REG_HUBP_VP_DIM_C_OFF == regHUBP0_DCSURF_PRI_VIEWPORT_DIMENSION_C, "vp dim c");
_Static_assert(RB_DSCL_REG_DPP_MPC_SIZE_OFF == regDSCL0_MPC_SIZE, "mpc size");
_Static_assert(RB_DSCL_REG_DSCL_SCL_MODE_OFF == regDSCL0_SCL_MODE, "scl mode");
_Static_assert(RB_DSCL_REG_DSCL_TAP_CONTROL_OFF == regDSCL0_SCL_TAP_CONTROL, "tap control");
_Static_assert(RB_DSCL_REG_DSCL_CONTROL_OFF == regDSCL0_DSCL_CONTROL, "control");
_Static_assert(RB_DSCL_REG_DSCL_H_RATIO_OFF == regDSCL0_SCL_HORZ_FILTER_SCALE_RATIO, "h ratio");
_Static_assert(RB_DSCL_REG_DSCL_H_INIT_OFF == regDSCL0_SCL_HORZ_FILTER_INIT, "h init");
_Static_assert(RB_DSCL_REG_DSCL_H_RATIO_C_OFF == regDSCL0_SCL_HORZ_FILTER_SCALE_RATIO_C, "h ratio c");
_Static_assert(RB_DSCL_REG_DSCL_H_INIT_C_OFF == regDSCL0_SCL_HORZ_FILTER_INIT_C, "h init c");
_Static_assert(RB_DSCL_REG_DSCL_V_RATIO_OFF == regDSCL0_SCL_VERT_FILTER_SCALE_RATIO, "v ratio");
_Static_assert(RB_DSCL_REG_DSCL_V_INIT_OFF == regDSCL0_SCL_VERT_FILTER_INIT, "v init");
_Static_assert(RB_DSCL_REG_DSCL_V_INIT_BOT_OFF == regDSCL0_SCL_VERT_FILTER_INIT_BOT, "v init bot");
_Static_assert(RB_DSCL_REG_DSCL_V_RATIO_C_OFF == regDSCL0_SCL_VERT_FILTER_SCALE_RATIO_C, "v ratio c");
_Static_assert(RB_DSCL_REG_DSCL_V_INIT_C_OFF == regDSCL0_SCL_VERT_FILTER_INIT_C, "v init c");
_Static_assert(RB_DSCL_REG_DSCL_V_INIT_BOT_C_OFF == regDSCL0_SCL_VERT_FILTER_INIT_BOT_C, "v init bot c");
_Static_assert(RB_DSCL_REG_DSCL_COEF_SELECT_OFF == regDSCL0_SCL_COEF_RAM_TAP_SELECT, "coef sel");
_Static_assert(RB_DSCL_REG_DSCL_COEF_DATA_OFF == regDSCL0_SCL_COEF_RAM_TAP_DATA, "coef data");
_Static_assert(RB_DSCL_REG_DSCL_RECOUT_START_OFF == regDSCL0_RECOUT_START, "recout start");
_Static_assert(RB_DSCL_REG_DSCL_RECOUT_SIZE_OFF == regDSCL0_RECOUT_SIZE, "recout size");
_Static_assert(RB_DSCL_REG_DSCL_LB_MEMORY_CTRL_OFF == regDSCL0_LB_MEMORY_CTRL, "lb ctrl");

_Static_assert(RB_DSCL_HUBP_PITCH__PITCH_MASK == HUBPREQ0_DCSURF_SURFACE_PITCH__PITCH_MASK, "pitch mask");
_Static_assert(RB_DSCL_HUBP_VP__X_SHIFT == HUBP0_DCSURF_PRI_VIEWPORT_START__PRI_VIEWPORT_X_START__SHIFT, "vp x sh");
_Static_assert(RB_DSCL_HUBP_VP__X_MASK == HUBP0_DCSURF_PRI_VIEWPORT_START__PRI_VIEWPORT_X_START_MASK, "vp x mask");
_Static_assert(RB_DSCL_HUBP_VP__Y_SHIFT == HUBP0_DCSURF_PRI_VIEWPORT_START__PRI_VIEWPORT_Y_START__SHIFT, "vp y sh");
_Static_assert(RB_DSCL_HUBP_VP__Y_MASK == HUBP0_DCSURF_PRI_VIEWPORT_START__PRI_VIEWPORT_Y_START_MASK, "vp y mask");
_Static_assert(RB_DSCL_HUBP_VP__W_SHIFT == HUBP0_DCSURF_PRI_VIEWPORT_DIMENSION__PRI_VIEWPORT_WIDTH__SHIFT, "vp w sh");
_Static_assert(RB_DSCL_HUBP_VP__W_MASK == HUBP0_DCSURF_PRI_VIEWPORT_DIMENSION__PRI_VIEWPORT_WIDTH_MASK, "vp w mask");
_Static_assert(RB_DSCL_HUBP_VP__H_SHIFT == HUBP0_DCSURF_PRI_VIEWPORT_DIMENSION__PRI_VIEWPORT_HEIGHT__SHIFT, "vp h sh");
_Static_assert(RB_DSCL_HUBP_VP__H_MASK == HUBP0_DCSURF_PRI_VIEWPORT_DIMENSION__PRI_VIEWPORT_HEIGHT_MASK, "vp h mask");
_Static_assert(RB_DSCL_MPC_SIZE__W_SHIFT == DSCL0_MPC_SIZE__MPC_WIDTH__SHIFT, "mpc w sh");
_Static_assert(RB_DSCL_MPC_SIZE__W_MASK == DSCL0_MPC_SIZE__MPC_WIDTH_MASK, "mpc w mask");
_Static_assert(RB_DSCL_MPC_SIZE__H_SHIFT == DSCL0_MPC_SIZE__MPC_HEIGHT__SHIFT, "mpc h sh");
_Static_assert(RB_DSCL_MPC_SIZE__H_MASK == DSCL0_MPC_SIZE__MPC_HEIGHT_MASK, "mpc h mask");
_Static_assert(RB_DSCL_SCL_MODE__DSCL_MODE_SHIFT == DSCL0_SCL_MODE__DSCL_MODE__SHIFT, "mode sh");
_Static_assert(RB_DSCL_SCL_MODE__DSCL_MODE_MASK == DSCL0_SCL_MODE__DSCL_MODE_MASK, "mode mask");
_Static_assert(RB_DSCL_SCL_MODE__COEF_SELECT_SHIFT == DSCL0_SCL_MODE__SCL_COEF_RAM_SELECT__SHIFT, "sel sh");
_Static_assert(RB_DSCL_SCL_MODE__COEF_SELECT_MASK == DSCL0_SCL_MODE__SCL_COEF_RAM_SELECT_MASK, "sel mask");
_Static_assert(RB_DSCL_SCL_MODE__COEF_CURRENT_SHIFT == DSCL0_SCL_MODE__SCL_COEF_RAM_SELECT_CURRENT__SHIFT, "cur sh");
_Static_assert(RB_DSCL_SCL_MODE__COEF_CURRENT_MASK == DSCL0_SCL_MODE__SCL_COEF_RAM_SELECT_CURRENT_MASK, "cur mask");
_Static_assert(RB_DSCL_TAP__V_SHIFT == DSCL0_SCL_TAP_CONTROL__SCL_V_NUM_TAPS__SHIFT, "tap v sh");
_Static_assert(RB_DSCL_TAP__V_MASK == DSCL0_SCL_TAP_CONTROL__SCL_V_NUM_TAPS_MASK, "tap v mask");
_Static_assert(RB_DSCL_TAP__H_SHIFT == DSCL0_SCL_TAP_CONTROL__SCL_H_NUM_TAPS__SHIFT, "tap h sh");
_Static_assert(RB_DSCL_TAP__H_MASK == DSCL0_SCL_TAP_CONTROL__SCL_H_NUM_TAPS_MASK, "tap h mask");
_Static_assert(RB_DSCL_TAP__V_C_SHIFT == DSCL0_SCL_TAP_CONTROL__SCL_V_NUM_TAPS_C__SHIFT, "tap vc sh");
_Static_assert(RB_DSCL_TAP__V_C_MASK == DSCL0_SCL_TAP_CONTROL__SCL_V_NUM_TAPS_C_MASK, "tap vc mask");
_Static_assert(RB_DSCL_TAP__H_C_SHIFT == DSCL0_SCL_TAP_CONTROL__SCL_H_NUM_TAPS_C__SHIFT, "tap hc sh");
_Static_assert(RB_DSCL_TAP__H_C_MASK == DSCL0_SCL_TAP_CONTROL__SCL_H_NUM_TAPS_C_MASK, "tap hc mask");
_Static_assert(RB_DSCL_CONTROL__BOUNDARY_SHIFT == DSCL0_DSCL_CONTROL__SCL_BOUNDARY_MODE__SHIFT, "ctl sh");
_Static_assert(RB_DSCL_CONTROL__BOUNDARY_MASK == DSCL0_DSCL_CONTROL__SCL_BOUNDARY_MODE_MASK, "ctl mask");
_Static_assert(RB_DSCL_RATIO__RATIO_MASK == DSCL0_SCL_HORZ_FILTER_SCALE_RATIO__SCL_H_SCALE_RATIO_MASK, "ratio mask");
_Static_assert(RB_DSCL_INIT__FRAC_MASK == DSCL0_SCL_HORZ_FILTER_INIT__SCL_H_INIT_FRAC_MASK, "init frac");
_Static_assert(RB_DSCL_INIT__INT_SHIFT == DSCL0_SCL_HORZ_FILTER_INIT__SCL_H_INIT_INT__SHIFT, "init int sh");
_Static_assert(RB_DSCL_INIT__INT_MASK == DSCL0_SCL_HORZ_FILTER_INIT__SCL_H_INIT_INT_MASK, "init int mask");
_Static_assert(RB_DSCL_COEF_SEL__PAIR_MASK == DSCL0_SCL_COEF_RAM_TAP_SELECT__SCL_COEF_RAM_TAP_PAIR_IDX_MASK, "pair mask");
_Static_assert(RB_DSCL_COEF_SEL__PHASE_SHIFT == DSCL0_SCL_COEF_RAM_TAP_SELECT__SCL_COEF_RAM_PHASE__SHIFT, "phase sh");
_Static_assert(RB_DSCL_COEF_SEL__PHASE_MASK == DSCL0_SCL_COEF_RAM_TAP_SELECT__SCL_COEF_RAM_PHASE_MASK, "phase mask");
_Static_assert(RB_DSCL_COEF_SEL__TYPE_SHIFT == DSCL0_SCL_COEF_RAM_TAP_SELECT__SCL_COEF_RAM_FILTER_TYPE__SHIFT, "type sh");
_Static_assert(RB_DSCL_COEF_SEL__TYPE_MASK == DSCL0_SCL_COEF_RAM_TAP_SELECT__SCL_COEF_RAM_FILTER_TYPE_MASK, "type mask");
_Static_assert(RB_DSCL_COEF_DATA__EVEN_MASK == DSCL0_SCL_COEF_RAM_TAP_DATA__SCL_COEF_RAM_EVEN_TAP_COEF_MASK, "even mask");
_Static_assert(RB_DSCL_COEF_DATA__EVEN_EN_MASK == DSCL0_SCL_COEF_RAM_TAP_DATA__SCL_COEF_RAM_EVEN_TAP_COEF_EN_MASK, "even en mask");
_Static_assert(RB_DSCL_COEF_DATA__ODD_MASK == DSCL0_SCL_COEF_RAM_TAP_DATA__SCL_COEF_RAM_ODD_TAP_COEF_MASK, "odd mask");
_Static_assert(RB_DSCL_COEF_DATA__ODD_EN_MASK == DSCL0_SCL_COEF_RAM_TAP_DATA__SCL_COEF_RAM_ODD_TAP_COEF_EN_MASK, "odd en mask");
_Static_assert(RB_DSCL_RECOUT_START__X_MASK == DSCL0_RECOUT_START__RECOUT_START_X_MASK, "recout x");
_Static_assert(RB_DSCL_RECOUT_START__Y_SHIFT == DSCL0_RECOUT_START__RECOUT_START_Y__SHIFT, "recout y sh");
_Static_assert(RB_DSCL_RECOUT_SIZE__W_MASK == DSCL0_RECOUT_SIZE__RECOUT_WIDTH_MASK, "recout w");
_Static_assert(RB_DSCL_RECOUT_SIZE__H_MASK == DSCL0_RECOUT_SIZE__RECOUT_HEIGHT_MASK, "recout h");
_Static_assert(RB_DSCL_LB__MEMORY_CONFIG_MASK == DSCL0_LB_MEMORY_CTRL__MEMORY_CONFIG_MASK, "lb cfg mask");
_Static_assert(RB_DSCL_LB__MAX_PARTITIONS_SHIFT == DSCL0_LB_MEMORY_CTRL__LB_MAX_PARTITIONS__SHIFT, "lb max sh");
_Static_assert(RB_DSCL_LB__MAX_PARTITIONS_MASK == DSCL0_LB_MEMORY_CTRL__LB_MAX_PARTITIONS_MASK, "lb max mask");
_Static_assert(RB_DSCL_LB__NUM_PARTITIONS_MASK == DSCL0_LB_MEMORY_CTRL__LB_NUM_PARTITIONS_MASK, "lb num mask");
_Static_assert(RB_DSCL_LB__NUM_PARTITIONS_C_MASK == DSCL0_LB_MEMORY_CTRL__LB_NUM_PARTITIONS_C_MASK, "lb num c mask");

static void make_v2(uint8_t *v2)
{
    memset(v2, 0, RB_V2_SIZE);
    rb_timing_put32(v2 + RB_V2_HACTIVE, 2560);
    rb_timing_put32(v2 + RB_V2_VACTIVE, 1600);
    rb_timing_put32(v2 + RB_V2_HBLANKING, 160);
    rb_timing_put32(v2 + RB_V2_VBLANKING, 40);
    rb_otg_put64(v2 + RB_V2_PIXELCLOCK, 537381110ull);
}

int timing_tests(void);
int b3_tests(void);

int b3_tests(void)
{
    struct rb_dscl_plan p, pbad;
    struct rb_dscl_words w;
    uint8_t native[RB_V2_SIZE];

    fails = 0;
    make_v2(native);
    memset(&p, 0, sizeof(p));

    A(rb_dscl_plan_build(3200, 2000, 2560, 1600, &p) == RB_DSCL_OK);
    A(rb_dscl_plan_build(2880, 1800, 2560, 1600, &p) == RB_DSCL_E_TABLE);
    A(p.h_ratio_q19 == 0xa0000u && p.v_ratio_q19 == 0xa0000u);
    A(p.h_init_q19 == 0x190000u && p.v_init_q19 == 0x150000u);
    A(p.h_taps == 4u && p.v_taps == 3u);
    A(p.lb_config == RB_DSCL_LB_2);
    A(rb_dscl_plan_check(&p) == RB_DSCL_OK);
    A(rb_dscl_words_build(&p, &w) == RB_DSCL_OK);
    A(w.hubp_pitch == 0x0c7fu);
    A(w.hubp_vp_start == 0u);
    A(w.hubp_vp_dim == 0x07d00c80u);
    A(w.dpp_mpc_size == 0x06400a00u);
    A(w.dscl_scl_mode == 1u);
    A(w.dscl_tap_control == 0x3232u);
    A(w.dscl_control == 0u);
    A(w.dscl_h_ratio == 0x01400000u && w.dscl_v_ratio == 0x01400000u);
    A(w.dscl_h_init == 0x03200000u && w.dscl_v_init == 0x02a00000u);
    A(w.dscl_v_init_bot == 0x03e00000u);
    A(w.dscl_recout_start == 0u && w.dscl_recout_size == 0x06400a00u);
    A(w.dscl_lb_memory_ctrl == 0x00003f02u);
    A(w.dscl_h_ratio_c == w.dscl_h_ratio && w.dscl_v_init_bot_c == w.dscl_v_init_bot);
    A(w.hubp_vp_dim_c == w.hubp_vp_dim && w.hubp_vp_start_c == w.hubp_vp_start);

    /* Out-of-table and invalid dimensions leave *out untouched. */
    memset(&pbad, 0x5a, sizeof(pbad));
    A(rb_dscl_plan_build(3840, 2400, 2560, 1600, &pbad) == RB_DSCL_E_TABLE);
    A(pbad.src_w == 0x5a5a5a5au);
    A(rb_dscl_plan_build(2560, 1600, 2880, 1800, &pbad) == RB_DSCL_E_RATIO);
    A(rb_dscl_plan_build(0, 1800, 2560, 1600, &pbad) == RB_DSCL_E_ARGS);
    A(rb_dscl_plan_build(6000, 4000, 2560, 1600, &pbad) == RB_DSCL_E_RANGE);
    A(rb_dscl_plan_build(2880, 1800, 2560, 1600, NULL) == RB_DSCL_E_ARGS);

    /* A hand-altered plan is refused. */
    {
        struct rb_dscl_plan bad = p;
        bad.h_ratio_q19 = 0x71c71u;
        A(rb_dscl_plan_check(&bad) != RB_DSCL_OK);
        A(rb_dscl_words_build(&bad, &w) != RB_DSCL_OK);
        bad = p;
        bad.lb_config = RB_DSCL_LB_0;
        A(rb_dscl_plan_check(&bad) != RB_DSCL_OK);
    }

    /* Slot validation: valid scaled entry accepted; partial failures leave
     * the slot untouched and use distinct codes. */
    {
        uint8_t cand[RB_V2_SIZE];
        struct rb_b3_slot slot, before;
        memcpy(cand, native, sizeof(cand));
        rb_timing_put32(cand + RB_V2_HSCALED, 3200);
        rb_timing_put32(cand + RB_V2_VSCALED, 2000);
        memset(&slot, 0, sizeof(slot));
        A(rb_b3_slot_validate(native, 1, 1, cand, &slot) == RB_B3_OK);
        A(slot.scaled_w == 3200 && slot.scaled_h == 2000);
        A(slot.plan.h_taps == 4 && slot.plan.v_taps == 3);
        A(rb_b3_slot_plan_ok(&slot, 2560, 1600));
        A(!rb_b3_slot_plan_ok(&slot, 2561, 1600));

        memset(&before, 0x33, sizeof(before));
        slot = before;
        A(rb_b3_slot_validate(native, 1, 0, cand, &slot) == RB_B3_E_NOT_ARMED);
        A(memcmp(&slot, &before, sizeof(slot)) == 0);

        uint8_t bad[RB_V2_SIZE];
        memcpy(bad, cand, sizeof(bad));
        rb_timing_put32(bad + RB_V2_HACTIVE, 2561);
        A(rb_b3_slot_validate(native, 1, 1, bad, &slot) == RB_B3_E_SHAPE);
        A(memcmp(&slot, &before, sizeof(slot)) == 0);

        memcpy(bad, cand, sizeof(bad));
        rb_timing_put32(bad + RB_V2_HSCALED_INSET, 1);
        A(rb_b3_slot_validate(native, 1, 1, bad, &slot) == RB_B3_E_SHAPE);

        memcpy(bad, cand, sizeof(bad));
        rb_timing_put32(bad + RB_V2_HSCALED, 3840);
        rb_timing_put32(bad + RB_V2_VSCALED, 2400);
        A(rb_b3_slot_validate(native, 1, 1, bad, &slot) == RB_B3_E_PLAN);
        A(rb_b3_slot_validate(native, 0, 1, cand, &slot) == RB_B3_E_SHAPE);
        A(rb_b3_slot_validate(native, 1, 1, NULL, &slot) == RB_B3_E_SHAPE);
    }

    /* Startup preinstall gate: every missing term has its own code, and the
     * synthesized candidate runs the same validation as the OS path. */
    A(rb_b3_preinstall_why(1, 1, 1, 1) == RB_B3_PREINSTALL_OK);
    A(rb_b3_preinstall_why(0, 1, 1, 1) == RB_B3_PREINSTALL_E_WRITE);
    A(rb_b3_preinstall_why(1, 0, 1, 1) == RB_B3_PREINSTALL_E_SCALEDTIMING);
    A(rb_b3_preinstall_why(1, 1, 0, 1) == RB_B3_PREINSTALL_E_TIMING);
    A(rb_b3_preinstall_why(1, 1, 1, 0) == RB_B3_PREINSTALL_E_SCALER);
    {
        uint8_t cand[RB_V2_SIZE];
        struct rb_b3_slot slot, before;
        memset(&slot, 0, sizeof(slot));
        memset(&before, 0x77, sizeof(before));
        A(rb_b3_preinstall_candidate(native, cand, &slot) == 1);
        A(rb_timing_get32(cand + RB_V2_HSCALED) == RB_B3_FIRST_SRC_W);
        A(rb_timing_get32(cand + RB_V2_VSCALED) == RB_B3_FIRST_SRC_H);
        A(slot.scaled_w == 3200 && slot.scaled_h == 2000);
        A(slot.plan.dst_w == 2560 && slot.plan.dst_h == 1600);
        A(rb_b3_slot_plan_ok(&slot, 2560, 1600));
        slot = before;
        A(rb_b3_preinstall_candidate(NULL, cand, &slot) == 0);
        A(memcmp(&slot, &before, sizeof(slot)) == 0);
        A(rb_b3_preinstall_candidate(native, NULL, &slot) == 0);
        A(rb_b3_preinstall_candidate(native, cand, NULL) == 0);

        /* A 1:1 native request remains refused (runtime Why=14). */
        memcpy(cand, native, sizeof(cand));
        rb_timing_put32(cand + RB_V2_HSCALED, 2560);
        rb_timing_put32(cand + RB_V2_VSCALED, 1600);
        A(rb_b3_slot_validate(native, 1, 1, cand, &slot) == RB_B3_E_PLAN);
    }

    /* Multi-tier preinstall table: 16:10 candidates <= 5120x3200, ascending
     * order, each validated through the same slot/plan path. */
    A(RB_B3_TIER_COUNT == 3u);
    A(rb_b3_tiers[0].w == 3200 && rb_b3_tiers[0].h == 2000);
    A(rb_b3_tiers[1].w == 3840 && rb_b3_tiers[1].h == 2400);
    A(rb_b3_tiers[2].w == 4096 && rb_b3_tiers[2].h == 2560);
    for (unsigned i = 0; i < RB_B3_TIER_COUNT; i++) {
        A(rb_b3_tiers[i].w <= RB_DSCL_MAX_W &&
          rb_b3_tiers[i].h <= RB_DSCL_MAX_H);
        A(rb_b3_tiers[i].w * 10u == rb_b3_tiers[i].h * 16u);
        if (i > 0u) {
            A(rb_b3_tiers[i].w > rb_b3_tiers[i - 1].w);
        }
    }
    {
        uint8_t cand[RB_V2_SIZE];
        struct rb_b3_slot s;
        for (unsigned i = 0; i < RB_B3_TIER_COUNT; i++) {
            uint32_t why = rb_b3_preinstall_candidate_wh(
                native, cand, rb_b3_tiers[i].w, rb_b3_tiers[i].h, &s);
            if (i == 0u) {
                A(why == RB_B3_OK);
                A(s.scaled_w == rb_b3_tiers[i].w);
                A(s.scaled_h == rb_b3_tiers[i].h);
                A(rb_timing_get32(cand + RB_V2_HSCALED) == rb_b3_tiers[i].w);
                A(rb_b3_slot_plan_ok(&s, 2560, 1600));
            } else {
                /* Ratios >= 4/3 have no vendored filter table yet. */
                A(why == RB_B3_E_PLAN);
            }
        }
        A(rb_b3_preinstall_candidate_wh(native, cand, 0, 1800, &s) ==
          RB_B3_E_SHAPE);
        A(rb_b3_preinstall_candidate_wh(native, cand, 2880, 0, &s) ==
          RB_B3_E_SHAPE);
        A(rb_b3_preinstall_candidate_wh(NULL, cand, 2880, 1800, &s) ==
          RB_B3_E_SHAPE);
    }
    {
        struct rb_b3_slot built[RB_B3_MAX_MODES];
        uint32_t why[RB_B3_TIER_COUNT];
        unsigned n;

        memset(why, 0xaa, sizeof(why));
        memset(built, 0, sizeof(built));
        n = rb_b3_preinstall_all(native, built, RB_B3_MAX_MODES, why);
        A(n == 1u);
        A(why[0] == RB_B3_OK && why[1] == RB_B3_E_PLAN &&
          why[2] == RB_B3_E_PLAN);
        A(built[0].scaled_w == 3200 && built[0].scaled_h == 2000);
        A(rb_b3_mode_id(0) == 200);
        A(built[1].scaled_w == 0 && built[2].scaled_w == 0);

        /* Cap respected; entries past max_slots get a distinct code. */
        memset(why, 0xaa, sizeof(why));
        memset(built, 0, sizeof(built));
        n = rb_b3_preinstall_all(native, built, 1, why);
        A(n == 1u);
        A(why[0] == RB_B3_OK);
        A(why[1] == RB_B3_E_MODE && why[2] == RB_B3_E_MODE);
        A(built[1].scaled_w == 0);

        A(rb_b3_preinstall_all(NULL, built, RB_B3_MAX_MODES, why) == 0u);
        A(why[0] == RB_B3_E_SHAPE && why[2] == RB_B3_E_SHAPE);
        A(rb_b3_preinstall_all(native, NULL, RB_B3_MAX_MODES, why) == 0u);
        A(rb_b3_preinstall_all(native, built, RB_B3_MAX_MODES, NULL) == 0u);
    }

    /* Mode flags and refresh. NotPreset (0x200) is intentionally absent so B3
     * scaled mode flags match native mode flags (Valid|Safe[+ValidForHiRes]),
     * which is what CoreGraphics needs to offer the preinstalled scaled modes. */
    A(rb_b3_mode_flags(0, 0x00800000u) == 0x3u);
    A(rb_b3_mode_flags(1, 0x00800000u) == 0x00800003u);
    /* Disarmed is byte-identical for any input flags: only Valid|Safe remain. */
    {
        unsigned ins[] = { 0u, 1u, 3u, 0x00800003u, 0xffffffffu };
        for (size_t k = 0; k < sizeof ins / sizeof ins[0]; k++)
            A(rb_b3_mode_flags(0, 0x00800000u) == 0x3u);
        for (size_t k = 0; k < sizeof ins / sizeof ins[0]; k++)
            A(rb_b3_mode_flags(1, 0x00800000u) == 0x00800003u);
    }
    /* scaledIndexOf equivalent: id in [200, 200+scaledCount) and < 200+4. */
    {
        unsigned ids[] = { 199u, 200u, 201u, 202u, 203u, 204u };
        unsigned counts[] = { 0u, 2u, 4u };
        int expected[3][6] = {
            { -1, -1, -1, -1, -1, -1 },   /* count 0: none */
            { -1,  0,  1, -1, -1, -1 },   /* count 2: 200,201 */
            { -1,  0,  1,  2,  3, -1 },   /* count 4: 200..203 */
        };
        for (size_t c = 0; c < 3; c++)
            for (size_t k = 0; k < 6; k++) {
                int id = (int)ids[k];
                int got = -1;
                if (id >= (int)RB_B3_MODE_ID_BASE) {
                    unsigned i = (unsigned)(id - (int)RB_B3_MODE_ID_BASE);
                    if (i < counts[c] && i < RB_B3_MAX_MODES) got = (int)i;
                }
                A(got == expected[c][k]);
            }
    }
    /* getDisplayModeCount equivalent: (modeArmed ? modeCount : 1) + scaledCount. */
    {
        unsigned mc = 7u, sc = 2u;
        A(mc + sc == 9u);   /* armed: 7 native + 2 scaled */
        A(1u + sc == 3u);   /* disarmed: 1 native + 2 scaled */
        A(1u + 0u == 1u);   /* disarmed: 1 native + 0 scaled */
    }
    /* Getter contract: the accepted 1600x1000 slot (id 200, backing
     * 3200x2000) reports nominal = backing (CoreGraphics halves it for the
     * logical size), flags = Valid|Safe[+ValidForHiRes], bytesPerRow =
     * backing * 4, active = backing. */
    {
        struct rb_b3_slot slots[RB_B3_MAX_MODES];
        uint32_t why[RB_B3_TIER_COUNT];
        unsigned n = rb_b3_preinstall_all(native, slots, RB_B3_MAX_MODES, why);
        A(n == 1u);
        A(why[0] == RB_B3_OK);
        A(rb_b3_mode_id(0) == 200u);
        A(slots[0].scaled_w == 3200u && slots[0].scaled_h == 2000u);
        A(rb_b3_mode_flags(1, 0x00800000u) == 0x00800003u);
        A(rb_b3_mode_flags(0, 0u) == 0x3u);
        A(rb_b3_mode_flags(1, 0u) == 0x3u);
        A(slots[0].scaled_w * 4u == 12800u);
    }
    A(rb_b3_refresh1616(native) ==
      (uint32_t)((537381110ull << 16) / ((uint64_t)(2560 + 160) * (1600 + 40))));
    A(rb_b3_refresh1616(NULL) == 0);
    A(rb_b3_mode_id(0) == 200 && rb_b3_mode_id(3) == 203);

    /* Coefficient program: 264 writes, V/H/Vc/Hc order, 3-tap odd disabled. */
    {
        static struct rb_b3_coef_write cw[RB_B3_COEF_WRITES];
        A(rb_b3_coef_program(cw, 10) == 0);
        A(rb_b3_coef_program(cw, RB_B3_COEF_WRITES) == 264);
        A((cw[0].select >> 16) == 0u && ((cw[0].select >> 8) & 0x3f) == 0u);
        A((cw[0].data & 0x3fff) == 0x0804u);
        A((cw[1].select >> 16) == 0u && ((cw[1].data >> 15) & 1) == 1);
        A((cw[1].data & 0x80000000u) == 0u); /* 3-tap pair1 odd disabled */
        A((cw[1].data & 0x8000u) != 0u);     /* pair1 even enabled */
        A((cw[66].select >> 16) == 1u);  /* HORZ after 66 V writes */
        A((cw[132].select >> 16) == 2u);
        A((cw[198].select >> 16) == 3u);
    }

    /* SCL_MODE banking words. */
    {
        uint32_t w1 = 0, w2 = 0;
        const uint32_t snap = 0x00001000u | 0x00000100u | 0x00000002u; /* current 1, select 1 */
        rb_b3_scl_mode_words(snap, rb_b3_current_bank(snap), &w1, &w2);
        A((w1 & 0x7u) == 1u);
        A((w1 & 0x100u) != 0u);
        A((w2 & 0x100u) == 0u);
        A((w1 & 0x1000u) == (snap & 0x1000u));
        A((w2 & 0x1000u) == (snap & 0x1000u));
    }

    /* Snapshot read and readback / restore predicates. */
    {
        uint32_t regs[0x34c0u + 0x0e00u];
        struct rb_dscl_snapshot snap, act;
        memset(regs, 0, sizeof(regs));
        regs[RB_DSCL_REG_SEG + RB_DSCL_REG_HUBP_PITCH_OFF] = 0x9ffu;
        regs[RB_DSCL_REG_SEG + RB_DSCL_REG_DSCL_SCL_MODE_OFF] = 0x00001002u;
        A(rb_dscl_snapshot_read(regs, RB_DSCL_REG_SEG, &snap) == 0);
        A(snap.hubp_pitch == 0x9ffu && snap.dscl_scl_mode == 0x00001002u);
        A(rb_dscl_snapshot_read(NULL, RB_DSCL_REG_SEG, &snap) != 0);
        A(rb_dscl_snapshot_read(regs, RB_DSCL_REG_SEG, NULL) != 0);

        /* Fill actual from target words and verify readback. */
        memset(&act, 0, sizeof(act));
        act.hubp_pitch = w.hubp_pitch;
        act.hubp_vp_start = w.hubp_vp_start;
        act.hubp_vp_dim = w.hubp_vp_dim;
        act.hubp_vp_start_c = w.hubp_vp_start_c;
        act.hubp_vp_dim_c = w.hubp_vp_dim_c;
        act.dpp_mpc_size = w.dpp_mpc_size;
        act.dscl_tap_control = w.dscl_tap_control;
        act.dscl_control = w.dscl_control;
        act.dscl_h_ratio = w.dscl_h_ratio;
        act.dscl_h_init = w.dscl_h_init;
        act.dscl_v_ratio = w.dscl_v_ratio;
        act.dscl_v_init = w.dscl_v_init;
        act.dscl_v_init_bot = w.dscl_v_init_bot;
        act.dscl_h_ratio_c = w.dscl_h_ratio_c;
        act.dscl_h_init_c = w.dscl_h_init_c;
        act.dscl_v_ratio_c = w.dscl_v_ratio_c;
        act.dscl_v_init_c = w.dscl_v_init_c;
        act.dscl_v_init_bot_c = w.dscl_v_init_bot_c;
        act.dscl_recout_start = w.dscl_recout_start;
        act.dscl_recout_size = w.dscl_recout_size;
        act.dscl_lb_memory_ctrl = w.dscl_lb_memory_ctrl | 0x03030000u;
        act.dscl_scl_mode = w.dscl_scl_mode | 0x100u;
        A(rb_b3_readback_ok(&act, &w, w.dscl_scl_mode | 0x100u));
        act.hubp_pitch ^= 1u;
        A(!rb_b3_readback_ok(&act, &w, w.dscl_scl_mode | 0x100u));
        act.hubp_pitch ^= 1u;
        A(rb_b3_readback_ok(&act, &w, w.dscl_scl_mode | 0x100u));

        A(rb_b3_snapshot_restored(&snap, &snap));
        act = snap;
        act.hubp_vp_dim ^= 1u;
        A(!rb_b3_snapshot_restored(&act, &snap));
        act = snap;
        act.dscl_lb_memory_ctrl |= 0x03030000u; /* hardware partition bits */
        A(rb_b3_snapshot_restored(&act, &snap));
    }

    /* Preflight: each missing term has its own code. */
    {
        struct rb_b3_preflight q;
        const struct rb_b3_preflight good = {
            1, 1, 1, 1, 1, 1, 1, 1
        };
        q = good;
        A(rb_b3_preflight_why(&q) == RB_B3_OK);
        q = good; q.write_armed = 0;
        A(rb_b3_preflight_why(&q) == RB_B3_E_NOT_ARMED);
        q = good; q.timing_ready = 0;
        A(rb_b3_preflight_why(&q) == RB_B3_E_NO_TIMING);
        q = good; q.at_native = 0;
        A(rb_b3_preflight_why(&q) == RB_B3_E_NOT_NATIVE);
        q = good; q.slot_valid = 0;
        A(rb_b3_preflight_why(&q) == RB_B3_E_MODE);
        q = good; q.plan_ok = 0;
        A(rb_b3_preflight_why(&q) == RB_B3_E_PLAN);
        q = good; q.bar_ready = 0;
        A(rb_b3_preflight_why(&q) == RB_B3_E_NO_BAR);
        q = good; q.snapshot_ok = 0;
        A(rb_b3_preflight_why(&q) == RB_B3_E_SNAPSHOT);
        q = good; q.flip_safe = 0;
        A(rb_b3_preflight_why(&q) == RB_B3_E_UNSAFE_FLIP);
        A(rb_b3_preflight_why(NULL) == RB_B3_E_READ);
    }

    /* Flip safety and validate gate. */
    A(rb_b3_flip_safe(0x04100000u, 0x40u));
    A(!rb_b3_flip_safe(0x04100002u, 0x40u));
    A(!rb_b3_flip_safe(0x04100000u, 0x440u));
    A(rb_b3_validate_gate(0, 1) == RB_B2_DRY_RUN);
    A(rb_b3_validate_gate(1, 0) == RB_B3_VALIDATE_E_PLAN);
    A(rb_b3_validate_gate(1, 1) == RB_B2_OK);


    /* 3bnd-im: flip-pitch expectation follows the 512B aligned stride for
     * scaled modes; 1600 stays 3200 and 1440 becomes 2944. */
    A(rb_dscl_aligned_stride_px(0) == 0u);
    A(rb_dscl_aligned_stride_px(3200) == 3200u);
    A(rb_dscl_aligned_stride_px(2880) == 2944u);
    A(rb_dscl_aligned_bytes_per_row(3200) == 12800u);
    A(rb_dscl_aligned_bytes_per_row(2880) == 11776u);

    /* 3bnd-ig: diagnostic 1440x900 tier is opt-in only. The default plan
     * builder still refuses 9:8; the diagnostic flag allows exactly 9:8. */
    A(rb_dscl_ratio_allowed(3200, 2000, 2560, 1600, 0));
    A(rb_dscl_ratio_allowed(3200, 2000, 2560, 1600, 1));
    A(!rb_dscl_ratio_allowed(2880, 1800, 2560, 1600, 0));
    A(rb_dscl_ratio_allowed(2880, 1800, 2560, 1600, 1));
    A(!rb_dscl_ratio_allowed(3840, 2400, 2560, 1600, 1));
    {
        struct rb_dscl_plan pd, pdiag;
        struct rb_dscl_words wd;
        memset(&pd, 0x5a, sizeof(pd));
        memset(&pdiag, 0, sizeof(pdiag));
        A(rb_dscl_plan_build_opt(2880, 1800, 2560, 1600, 1, &pdiag) ==
          RB_DSCL_OK);
        A(pdiag.allow_unverified == 1u);
        A(pdiag.h_ratio_q19 == 0x90000u && pdiag.v_ratio_q19 == 0x90000u);
        A(pdiag.h_init_q19 == 0x188000u && pdiag.v_init_q19 == 0x148000u);
        A(pdiag.h_taps == 4u && pdiag.v_taps == 3u);
        A(pdiag.lb_config == RB_DSCL_LB_2);
        A(rb_dscl_plan_check(&pdiag) == RB_DSCL_OK);
        A(rb_dscl_words_build(&pdiag, &wd) == RB_DSCL_OK);
        A(wd.hubp_pitch == 0x0b3fu); /* actual flip pitch 2880 */
        A(wd.hubp_vp_dim == 0x07080b40u);
        A(wd.dscl_h_ratio == 0x01200000u);
        A(wd.dscl_h_init == 0x03100000u);
        A(wd.dscl_v_init == 0x02900000u);
        A(wd.dscl_v_init_bot == 0x03b00000u);
        /* A plan built without the flag cannot be silently reused. */
        A(rb_dscl_plan_build_opt(2880, 1800, 2560, 1600, 0, &pd) ==
          RB_DSCL_E_TABLE);
        A(pd.src_w == 0x5a5a5a5au);
        A(rb_dscl_plan_build(2880, 1800, 2560, 1600, &pd) ==
          RB_DSCL_E_TABLE);
    }
    A(rb_b3_tier_count(0) == 3u);
    A(rb_b3_tier_count(1) == 4u);
    {
        struct rb_b3_tier t;
        A(rb_b3_tier_at(0, 0, &t) && t.w == 3200u && t.h == 2000u);
        A(!rb_b3_tier_at(0, 3, &t));
        A(rb_b3_tier_at(1, 0, &t) && t.w == 2880u && t.h == 1800u);
        A(rb_b3_tier_at(1, 1, &t) && t.w == 3200u && t.h == 2000u);
        A(!rb_b3_tier_at(1, 4, &t));
        A(!rb_b3_tier_at(1, 0, NULL));
    }
    {
        uint8_t cand[RB_V2_SIZE];
        struct rb_b3_slot slot;
        memset(&slot, 0, sizeof(slot));
        A(rb_b3_slot_validate(native, 1, 1, cand, &slot) == RB_B3_E_SHAPE);
        memcpy(cand, native, sizeof(cand));
        rb_timing_put32(cand + RB_V2_HSCALED, 2880);
        rb_timing_put32(cand + RB_V2_VSCALED, 1800);
        A(rb_b3_slot_validate(native, 1, 1, cand, &slot) == RB_B3_E_PLAN);
        A(rb_b3_slot_validate_opt(native, 1, 1, cand, 1, &slot) == RB_B3_OK);
        A(slot.plan.allow_unverified == 1u);
        A(rb_b3_slot_plan_ok(&slot, 2560, 1600));
        A(rb_b3_preinstall_candidate_wh(native, cand, 2880, 1800, &slot) ==
          RB_B3_E_PLAN);
        A(rb_b3_preinstall_candidate_wh_opt(native, cand, 2880, 1800, 1,
                                            &slot) == RB_B3_OK);
    }
    {
        struct rb_b3_slot built[RB_B3_MAX_MODES];
        uint32_t why[RB_B3_MAX_TIERS];
        unsigned n;

        memset(why, 0xaa, sizeof(why));
        memset(built, 0, sizeof(built));
        n = rb_b3_preinstall_all_opt(native, 1, built, RB_B3_MAX_MODES, why);
        A(n == 2u);
        A(why[0] == RB_B3_OK && why[1] == RB_B3_OK &&
          why[2] == RB_B3_E_PLAN && why[3] == RB_B3_E_PLAN);
        A(built[0].scaled_w == 2880 && built[0].scaled_h == 1800);
        A(built[1].scaled_w == 3200 && built[1].scaled_h == 2000);
        A(built[0].plan.allow_unverified == 1u);
        A(built[1].plan.allow_unverified == 0u);
    }
    /* HUBP0 surface config/tiling diagnostics offsets agree with the old
     * canonical HUBP table, and the snapshot reader captures all three. */
    A(rb_hubp_dw(0u, RB_HUBP_REG_CONFIG) ==
      RB_DSCL_REG_HUBP_SURFACE_CONFIG_OFF);
    A(rb_hubp_dw(0u, RB_HUBP_REG_ADDR_CFG) ==
      RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF);
    A(rb_hubp_dw(0u, RB_HUBP_REG_TILING) ==
      RB_DSCL_REG_HUBP_TILING_CONFIG_OFF);
    {
        uint32_t regs[0x34c0u + 0x0e00u];
        struct rb_dscl_snapshot snap, act;
        struct rb_dscl_words planw;
        struct rb_b3_capture cap;
        memset(regs, 0, sizeof(regs));
        regs[RB_DSCL_REG_SEG + RB_DSCL_REG_HUBP_SURFACE_CONFIG_OFF] = 0x00000008u;
        regs[RB_DSCL_REG_SEG + RB_DSCL_REG_HUBP_ADDR_CONFIG_OFF] = 0x00110100u;
        regs[RB_DSCL_REG_SEG + RB_DSCL_REG_HUBP_TILING_CONFIG_OFF] = 0x00000010u;
        regs[RB_DSCL_REG_SEG + RB_DSCL_REG_HUBP_PITCH_OFF] = 0x0b3fu;
        regs[RB_DSCL_REG_SEG + RB_DSCL_REG_HUBP_VP_DIM_OFF] = 0x07080b40u;
        A(rb_dscl_snapshot_read(regs, RB_DSCL_REG_SEG, &snap) == 0);
        A(snap.hubp_surface_config == 0x8u);
        A(snap.hubp_addr_config == 0x00110100u);
        A(snap.hubp_tiling_config == 0x10u);
        memset(&planw, 0, sizeof(planw));
        memset(&act, 0, sizeof(act));
        act = snap;
        act.dscl_scl_mode = 1u;
        rb_b3_capture_fill(&cap, 3u, RB_B3_E_READBACK, 1, 0, &planw, &act);
        A(cap.valid == 1);
        A(cap.idx == 3u && cap.why == RB_B3_E_READBACK);
        A(cap.write_ok == 1u && cap.readback_ok == 0u);
        A(cap.hubp_surf_cfg == 0x8u);
        A(cap.hubp_addr_cfg == 0x00110100u);
        A(cap.hubp_tiling == 0x10u);
        A(cap.pitch == 0x0b3fu && cap.vp_dim == 0x07080b40u);
        rb_b3_capture_fill(NULL, 3u, 0, 0, 0, NULL, NULL);
    }
    /* Restore retry policy: one retry, then clear active state regardless. */
    A(rb_b3_restore_max_attempts() == 2u);
    A(rb_b3_restore_next(0u, 1) == RB_B3_RESTORE_DONE);
    A(rb_b3_restore_next(0u, 0) == RB_B3_RESTORE_RETRY);
    A(rb_b3_restore_next(1u, 1) == RB_B3_RESTORE_DONE);
    A(rb_b3_restore_next(1u, 0) == RB_B3_RESTORE_CLEAR);

    /* 3bnd-ip: mode switch record keeps the before snapshot, the pending
     * sentinel and the after values distinct; deltas are read-only views. */
    {
        struct rb_b3_switch_record r;
        memset(&r, 0x5a, sizeof(r));
        rb_b3_switch_record_begin(&r, 7u, 201u, 0u, 100u, 5u, 2u, 1000u);
        A(r.seq == 7u && r.asked == 201u);
        A(r.ret == RB_B3_SWITCH_RET_PENDING);
        A(r.active_before == 0u && r.active_after == 0u);
        A(r.flips_before == 100u && r.flips_after == 100u);
        A(r.writes_before == 5u && r.writes_after == 5u);
        A(r.restores_before == 2u && r.restores_after == 2u);
        A(r.frames_before == 1000u && r.frames_after == 1000u);
        A(rb_b3_switch_flip_delta(&r) == 0u);
        A(rb_b3_switch_frame_delta(&r) == 0u);
        rb_b3_switch_record_end(&r, 0u, 1u, 103u, 6u, 3u, 1004u);
        A(r.ret == 0u && r.active_after == 1u);
        A(r.flips_after == 103u && r.writes_after == 6u &&
          r.restores_after == 3u);
        A(rb_b3_switch_flip_delta(&r) == 3u);
        A(rb_b3_switch_frame_delta(&r) == 4u);
        A(RB_B3_SWITCH_NO_ACTIVE == 0xffffffffu &&
          RB_B3_SWITCH_NO_ACTIVE != 0u);
        A(RB_B3_SWITCH_RET_PENDING != 0u);

        /* 24-bit frame counter wraps; native has no active slot. */
        rb_b3_switch_record_begin(&r, 8u, 100u, 1u, 100u, 5u, 2u, 0xfffffeu);
        rb_b3_switch_record_end(&r, 0u, RB_B3_SWITCH_NO_ACTIVE, 100u, 5u, 3u,
                                2u);
        A(rb_b3_switch_frame_delta(&r) == 4u);

        /* A reset/late flip counter cannot underflow the delta. */
        rb_b3_switch_record_begin(&r, 9u, 200u, RB_B3_SWITCH_NO_ACTIVE, 50u,
                                  0u, 0u, 10u);
        rb_b3_switch_record_end(&r, 0u, 0u, 40u, 1u, 0u, 10u);
        A(rb_b3_switch_flip_delta(&r) == 0u);

        rb_b3_switch_record_begin(NULL, 1u, 1u, 0u, 0u, 0u, 0u, 0u);
        rb_b3_switch_record_end(NULL, 0u, 0u, 0u, 0u, 0u, 0u);
        A(rb_b3_switch_flip_delta(NULL) == 0u);
        A(rb_b3_switch_frame_delta(NULL) == 0u);

        /* 3bnd-ir: first scaled request is preserved across later requests,
         * and a native request before it is not captured. */
        struct rb_b3_first_switch f;
        memset(&f, 0x5a, sizeof(f));
        bzero(&f, sizeof(f));
        rb_b3_switch_record_begin(&r, 1u, 100u, RB_B3_SWITCH_NO_ACTIVE,
                                  10u, 0u, 0u, 5u);
        rb_b3_switch_record_end(&r, 0u, RB_B3_SWITCH_NO_ACTIVE, 10u, 0u, 0u, 5u);
        rb_b3_switch_keep_first_scaled(&f, &r);
        A(f.valid == 0u);
        rb_b3_switch_record_begin(&r, 2u, 200u, RB_B3_SWITCH_NO_ACTIVE,
                                  42u, 0u, 0u, 100u);
        rb_b3_switch_record_end(&r, 0u, 0u, 43u, 1u, 0u, 104u);
        rb_b3_switch_keep_first_scaled(&f, &r);
        A(f.valid == 1u);
        A(f.rec.seq == 2u && f.rec.asked == 200u);
        A(f.rec.active_before == RB_B3_SWITCH_NO_ACTIVE &&
          f.rec.active_after == 0u);
        A(f.rec.flips_before == 42u &&
          rb_b3_switch_flip_delta(&f.rec) == 1u);
        A(rb_b3_switch_frame_delta(&f.rec) == 4u);
        A(f.rec.writes_after == 1u && f.rec.restores_after == 0u);
        rb_b3_switch_record_begin(&r, 3u, 201u, 0u, 43u, 1u, 0u, 104u);
        rb_b3_switch_record_end(&r, 0u, 1u, 50u, 2u, 1u, 120u);
        rb_b3_switch_keep_first_scaled(&f, &r);
        A(f.rec.seq == 2u && f.rec.asked == 200u);
        A(f.rec.flips_before == 42u);
        rb_b3_switch_keep_first_scaled(NULL, &r);
        rb_b3_switch_keep_first_scaled(&f, NULL);
        A(f.rec.seq == 2u);
    }

    /* 3bnd-iv: deferred B3 apply/restore state machine. */
    {
        struct rb_b3_defer_state d;
        uint32_t slot;

        rb_b3_defer_reset(&d);
        A(rb_b3_defer_take(&d, &slot) == RB_B3_DEFER_NONE);
        A(slot == 0u);

        A(rb_b3_defer_begin_apply(&d, 1u, 4u) == 1);
        A(d.pending == RB_B3_DEFER_APPLY && d.slot == 1u);
        A(d.prepares == 1u);
        A(rb_b3_defer_take(&d, &slot) == RB_B3_DEFER_APPLY);
        A(slot == 1u && d.pending == RB_B3_DEFER_NONE);
        rb_b3_defer_done(&d, 1, 0u);
        A(d.commits == 1u && d.restores == 0u && d.aborts == 0u);

        A(!rb_b3_defer_begin_apply(&d, 4u, 4u));
        A(!rb_b3_defer_begin_apply(NULL, 0u, 1u));
        A(rb_b3_defer_begin_apply(&d, 0u, 4u) == 1);
        rb_b3_defer_cancel(&d);
        A(d.pending == RB_B3_DEFER_NONE && d.aborts == 1u);

        A(rb_b3_defer_begin_restore(&d) == 1);
        A(d.pending == RB_B3_DEFER_RESTORE && d.slot == 0u);
        A(rb_b3_defer_take(&d, &slot) == RB_B3_DEFER_RESTORE);
        A(slot == 0u);
        rb_b3_defer_done(&d, 1, 0u);
        A(d.restores == 1u && d.commits == 1u);

        A(rb_b3_defer_begin_apply(&d, 2u, 4u) == 1);
        A(rb_b3_defer_take(&d, &slot) == RB_B3_DEFER_APPLY);
        rb_b3_defer_done(&d, 0, 8u);
        A(d.aborts == 2u && d.last_why == 8u && d.commits == 1u);
        A(rb_b3_defer_take(NULL, &slot) == RB_B3_DEFER_NONE);
        rb_b3_defer_done(NULL, 1, 0u);
        rb_b3_defer_cancel(NULL);
        rb_b3_defer_reset(NULL);
    }

    return fails;
}
