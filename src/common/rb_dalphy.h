/* rb_dalphy.h - 3dpg: RDPCS/DPCS wedge-band read guard for Apple's DAL.
 *
 * On Rembrandt (DCN 3.1.2), reading an undefined register offset in the
 * DPCS/RDPCS PHY band (BASE_IDX 2 relative 0x2928..0x2d8e, absolute BAR5 dword
 * 0x5de8..0x624e when SEG2 = 0x34c0) wedges the DCN register fabric and makes
 * the entire display block read 0xFFFFFFFF. Apple's Navi21 DAL probes Navi21
 * offsets in that band (e.g. DPCSTX_DEBUG_CONFIG at 0x5dee = 0x34c0 + 0x292e)
 * via AmdRegisterAccess::hwReadReg32 / readValidateReg32.
 *
 * Pure freestanding C shared between the plugin and hosttest so every boundary
 * and saturation guard is host-tested.
 */
#ifndef RB_DALPHY_H
#define RB_DALPHY_H

#include <stdint.h>

#define RB_DPG_SEG2   0x34c0u
#define RB_DPG_REL_LO 0x2928u
#define RB_DPG_REL_HI 0x2d8eu
#define RB_DPG_ABS_LO (RB_DPG_SEG2 + RB_DPG_REL_LO)   /* 0x5de8u */
#define RB_DPG_ABS_HI (RB_DPG_SEG2 + RB_DPG_REL_HI)   /* 0x624eu */
#define RB_DPG_SUBST  0x00000000u
#define RB_DPG_REC_N  16u

/* 3dpg-c: Navi21 (DCN 3.0.2) -> Rembrandt (DCN 3.1.2 / dpcs_4_2_0) DP-alt
 * status read redirects. On Rembrandt, RDPCSTX2_PHY_CNTL6 (0x5fb6) always reads
 * 0x00063333 (DPALT_DISABLE=1+ACK), while RDPCSPIPE0_PHY_CNTL6 (0x6233) carries
 * UNIPHY_C's live DP-alt status and RDPCSPIPE1_PHY_CNTL6 (0x630b) carries
 * UNIPHY_D's. Bit positions DPALT_DP4 (bit 16) and DPALT_DISABLE (bit 17) are
 * identical in both register layouts. */
#define RB_DPG_RDPCSTX2_CNTL6   0x5fb6u
#define RB_DPG_RDPCSTX3_CNTL6   0x608eu
#define RB_DPG_RDPCSPIPE0_CNTL6 0x6233u /* 0x34c0 + 0x2d73 */
#define RB_DPG_RDPCSPIPE1_CNTL6 0x630bu /* 0x34c0 + 0x2e4b */

typedef struct {
    uint64_t hits;
    uint32_t first_reg;
    uint32_t distinct;
    uint32_t regs[RB_DPG_REC_N];
    uint64_t phy_pass;
    uint64_t phy_remap;
} rb_dpg_state_t;

static inline int rb_dpg_in_wedge(uint32_t reg_dw) {
    return (reg_dw >= RB_DPG_ABS_LO && reg_dw <= RB_DPG_ABS_HI) ? 1 : 0;
}

/* 3dpg-b: verified DCN 3.1.2 DP-alt status registers inside [0x5de8..0x624e]
 * safe for Apple DAL read pass-through: RDPCSTX0..4_RDPCSTX_PHY_CNTL6 and
 * RDPCSPIPE0_PHY_CNTL6. All other offsets (e.g. DPCSTX*_DEBUG_CONFIG,
 * RDPCSTX*_CNTL, unmapped holes) remain blocked on read. */
static inline int rb_dpg_is_safe_phy_read(uint32_t reg_dw) {
    switch (reg_dw) {
    case 0x5e06u: /* RDPCSTX0_RDPCSTX_PHY_CNTL6 (0x34c0 + 0x2946) */
    case 0x5edeu: /* RDPCSTX1_RDPCSTX_PHY_CNTL6 (0x34c0 + 0x2a1e) */
    case 0x5fb6u: /* RDPCSTX2_RDPCSTX_PHY_CNTL6 (0x34c0 + 0x2af6) */
    case 0x608eu: /* RDPCSTX3_RDPCSTX_PHY_CNTL6 (0x34c0 + 0x2bce) */
    case 0x6166u: /* RDPCSTX4_RDPCSTX_PHY_CNTL6 (0x34c0 + 0x2ca6) */
    case 0x6233u: /* RDPCSPIPE0_PHY_CNTL6       (0x34c0 + 0x2d73) */
        return 1;
    default:
        return 0;
    }
}

static inline int rb_dpg_should_block(uint32_t armed, uint32_t reg_dw) {
    if (armed == 0u || !rb_dpg_in_wedge(reg_dw))
        return 0;
    return rb_dpg_is_safe_phy_read(reg_dw) ? 0 : 1;
}

/* 3dpg-c: remap Navi21 RDPCSTX2/3_PHY_CNTL6 DP-alt status reads to the live
 * DCN 3.1.2 RDPCSPIPE0/1_PHY_CNTL6 registers when armed. Idempotent on target
 * registers; leaves PHY0/1/4 and all other registers untouched. */
static inline uint32_t rb_dpg_remap_phy_read(uint32_t armed, uint32_t reg_dw) {
    if (armed == 0u)
        return reg_dw;
    if (reg_dw == RB_DPG_RDPCSTX2_CNTL6)
        return RB_DPG_RDPCSPIPE0_CNTL6;
    if (reg_dw == RB_DPG_RDPCSTX3_CNTL6)
        return RB_DPG_RDPCSPIPE1_CNTL6;
    return reg_dw;
}

static inline int rb_dpg_note_remap(rb_dpg_state_t *st) {
    if (!st)
        return 0;
    st->phy_remap++;
    return (st->phy_remap == 1u || (st->phy_remap & 0xffu) == 0u) ? 1 : 0;
}

static inline int rb_dpg_note_pass(rb_dpg_state_t *st) {
    if (!st)
        return 0;
    st->phy_pass++;
    return (st->phy_pass == 1u || (st->phy_pass & 0xffu) == 0u) ? 1 : 0;
}

static inline int rb_dpg_note(rb_dpg_state_t *st, uint32_t reg_dw) {
    if (!st)
        return 0;
    st->hits++;
    if (st->hits == 1u)
        st->first_reg = reg_dw;
    const uint32_t n = (st->distinct < RB_DPG_REC_N) ? st->distinct : RB_DPG_REC_N;
    for (uint32_t i = 0; i < n; i++) {
        if (st->regs[i] == reg_dw)
            return 0;
    }
    if (st->distinct < RB_DPG_REC_N) {
        st->regs[st->distinct++] = reg_dw;
        return 1;
    }
    return 0;
}

static inline int rb_dpg_publish_due(uint64_t hits, int is_new) {
    return (is_new != 0 || hits == 1u || (hits & 0xffu) == 0u) ? 1 : 0;
}

#endif /* RB_DALPHY_H */
