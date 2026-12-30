/* SPDX-License-Identifier: MIT */
/* rb_vcn_stat.h - vcn-p1d: read-only VCN 3.1 status register constants and
 * decoding.
 *
 * Everything here is a pure freestanding decode/offset helper shared by the
 * plugin and hosttest.  No hardware access, no writes.
 *
 * Register offsets are Linux vcn_3_0_0_offset.h dword offsets (BASE_IDX 1),
 * as listed in docs/local/vcn-p0-hardware-report.md section 6.3:
 *   mmUVD_POWER_STATUS     0x0004  offset:667  BASE_IDX 1 (668)
 *   mmUVD_GFX10_ADDR_CONFIG 0x004a offset:759  BASE_IDX 1 (760)
 *   mmUVD_STATUS           0x0080  offset:797  BASE_IDX 1 (798)
 *   mmUVD_SOFT_RESET       0x0084  offset:805  BASE_IDX 1 (806)
 *   mmUVD_MASTINT_EN       0x00a1  offset:863  BASE_IDX 1 (864)
 *   mmUVD_VCPU_CNTL        0x0156  offset:1105 BASE_IDX 1 (1106)
 *
 * Bit masks are Linux vcn_3_0_0_sh_mask.h / amdgpu_vcn.h:
 *   UVD_STATUS__RBC_BUSY_MASK                0x00000001
 *   UVD_STATUS__VCPU_REPORT__SHIFT           0x1  (mask 0x000000FE)
 *   UVD_STATUS__RBC_ACCESS_GPCOM_MASK        0x00010000
 *   UVD_STATUS__SYS_GPCOM_REQ_MASK           0x80000000
 *   enum engine_status_constants: UVD_STATUS__IDLE = 0x2,
 *                                 UVD_STATUS__UVD_BUSY = 0x4
 *   UVD_POWER_STATUS__UVD_POWER_STATUS_MASK  0x00000003
 *   UVD_POWER_STATUS__UVD_PG_MODE_MASK       0x00000004
 *   UVD_POWER_STATUS__UVD_CG_MODE_MASK       0x00000030
 *   UVD_POWER_STATUS__UVD_PG_EN_MASK         0x00000100
 *   UVD_POWER_STATUS__STALL_DPG_POWER_UP_MASK 0x80000000
 *   UVD_VCPU_CNTL__CLK_EN_MASK               0x00000200
 *   UVD_VCPU_CNTL__BLK_RST_MASK              0x10000000
 *   UVD_VCPU_CNTL__RUNSTALL_MASK             0x20000000
 *   UVD_MASTINT_EN__VCPU_EN_MASK             0x00000002
 *   UVD_SOFT_RESET__RBC/LBSI/LMI/VCPU/UDEC/CXW masks 0x1/0x2/0x4/0x8/0x10/0x40
 *
 * VCN instance base: this machine's discovery table
 * (tests/data/rembrandt-680m-tufa15.bin, rbdump) lists
 *   UVD/VCN id 12 inst 0  version 3.1.1.0  bases 0x7800 0x7e00 0x2403000
 * (dword).  Linux SOC15_REG_OFFSET(VCN, 0, reg) selects BASE_IDX by the
 * register and adds adev->reg_offset[VCN_HWIP][0][base_idx] =
 * ip->base[base_idx]; byte offset in BAR5 is (base + reg) * 4.  The status
 * registers above all use BASE_IDX 1 -> 0x7e00.
 */
#ifndef RB_VCN_STAT_H
#define RB_VCN_STAT_H

#include <stdint.h>

#define RB_VCN_STAT_HWID        12u
#define RB_VCN_STAT_INST        0u
#define RB_VCN_STAT_BASE_IDX    1u
#define RB_VCN_STAT_BASE0_DW    0x7800u   /* discovery base[0], base[1] comparison */
#define RB_VCN_STAT_BASE1_DW    0x7e00u   /* discovery base[1] */

/* Same-sample positive control: GC seg0 (proven four ways, 2dl; GC reads in
 * kern_start.cpp are (0x1260 + off) * 4) plus GB_ADDR_CONFIG dword 0x13de,
 * BASE_IDX 0 (gc_10_3_0_offset.h; 2ky read 0x242 here). */
#define RB_VCN_STAT_CTL_GC_SEG0_DW      0x1260u
#define RB_VCN_STAT_CTL_GB_ADDR_CONFIG  0x13deu
#define RB_VCN_STAT_CTL_GBADDR_DW       (RB_VCN_STAT_CTL_GC_SEG0_DW + RB_VCN_STAT_CTL_GB_ADDR_CONFIG)
#define RB_VCN_STAT_CTL_GBADDR_EXPECTED 0x242u

#define RB_VCN_STAT_REG_POWER       0x0004u
#define RB_VCN_STAT_REG_GFX10_CFG   0x004au
#define RB_VCN_STAT_REG_STATUS      0x0080u
#define RB_VCN_STAT_REG_SOFT_RESET  0x0084u
#define RB_VCN_STAT_REG_MASTINT_EN  0x00a1u
#define RB_VCN_STAT_REG_VCPU_CNTL   0x0156u
#define RB_VCN_STAT_REG_MAX         RB_VCN_STAT_REG_VCPU_CNTL

/* UVD_STATUS (mmUVD_STATUS) */
#define RB_VCN_STATUS_RBC_BUSY_MASK         0x00000001u
#define RB_VCN_STATUS_VCPU_REPORT_SHIFT     1u
#define RB_VCN_STATUS_VCPU_REPORT_MASK      0x000000feu
#define RB_VCN_STATUS_RBC_ACCESS_GPCOM_MASK 0x00010000u
#define RB_VCN_STATUS_SYS_GPCOM_REQ_MASK    0x80000000u
#define RB_VCN_STATUS_IDLE                  0x00000002u  /* enum: Linux start check */
#define RB_VCN_STATUS_UVD_BUSY              0x00000004u  /* enum */
#define RB_VCN_STATUS_WAIT_MASK             0x00000007u

/* UVD_POWER_STATUS (mmUVD_POWER_STATUS) */
#define RB_VCN_POWER_STATUS_MASK       0x00000003u
#define RB_VCN_POWER_PG_MODE_MASK      0x00000004u
#define RB_VCN_POWER_CG_MODE_MASK      0x00000030u
#define RB_VCN_POWER_PG_EN_MASK        0x00000100u
#define RB_VCN_POWER_STALL_DPG_MASK    0x80000000u
#define RB_VCN_POWER_TILES_OFF         0x00000001u  /* enum default for powered */

/* UVD_VCPU_CNTL (mmUVD_VCPU_CNTL) */
#define RB_VCN_VCPU_CLK_EN_MASK        0x00000200u
#define RB_VCN_VCPU_BLK_RST_MASK       0x10000000u
#define RB_VCN_VCPU_RUNSTALL_MASK      0x20000000u

/* UVD_MASTINT_EN (mmUVD_MASTINT_EN) */
#define RB_VCN_MASTINT_VCPU_EN_MASK    0x00000002u

/* UVD_SOFT_RESET (mmUVD_SOFT_RESET) */
#define RB_VCN_SOFT_RESET_RBC_MASK     0x00000001u
#define RB_VCN_SOFT_RESET_LBSI_MASK    0x00000002u
#define RB_VCN_SOFT_RESET_LMI_MASK     0x00000004u
#define RB_VCN_SOFT_RESET_VCPU_MASK    0x00000008u
#define RB_VCN_SOFT_RESET_UDEC_MASK    0x00000010u
#define RB_VCN_SOFT_RESET_CXW_MASK     0x00000040u

/* Refusal codes. Never 0, distinct per reason. */
#define RB_VCN_STAT_OK          0
#define RB_VCN_STAT_E_NO_HW     1   /* no register read channel */
#define RB_VCN_STAT_E_WINDOW    2   /* target byte offset past the MMIO window */
#define RB_VCN_STAT_E_TIMER     3   /* thread_call_allocate failed */

/* Verdict.  Not a success claim: only describes what the status word says. */
#define RB_VCN_STAT_V_NONE       0u  /* no sample yet */
#define RB_VCN_STAT_V_UNREADABLE 1u  /* status or power reads all ones */
#define RB_VCN_STAT_V_OFF        2u  /* status == power == 0: gated / not started */
#define RB_VCN_STAT_V_BUSY       3u  /* UVD_STATUS__UVD_BUSY set */
#define RB_VCN_STAT_V_VCPU_IDLE  4u  /* (status & 7) == UVD_STATUS__IDLE */
#define RB_VCN_STAT_V_OTHER      5u  /* some other value */
#define RB_VCN_STAT_V_CTL_DEAD   6u  /* positive control all ones: VCN read meaningless */

struct rb_vcn_stat_raw {
    uint32_t status;
    uint32_t power;
    uint32_t vcpu_cntl;
    uint32_t mastint_en;
    uint32_t soft_reset;
    uint32_t addr_config;
};

struct rb_vcn_stat_view {
    uint8_t rbc_busy;
    uint8_t vcpu_report;
    uint8_t rbc_gpcom;
    uint8_t sys_gpcom_req;
    uint8_t pwr_status;
    uint8_t pg_mode;
    uint8_t cg_mode;
    uint8_t pg_en;
    uint8_t stall_dpg;
    uint8_t vcpu_clk_en;
    uint8_t vcpu_blk_rst;
    uint8_t vcpu_runstall;
    uint8_t mastint_vcpu_en;
    uint8_t sr_rbc;
    uint8_t sr_lbsi;
    uint8_t sr_lmi;
    uint8_t sr_vcpu;
    uint8_t sr_udec;
    uint8_t sr_cxw;
    uint8_t idle;
    uint8_t uvd_busy;
};

/* Absolute dword offset into BAR5 for register `reg`, using the machine's
 * VCN base[1].  Returns 0 on a 32-bit wrap (never with these constants). */
static inline int rb_vcn_stat_dw(uint32_t reg, uint32_t *out_dw)
{
    if (!out_dw)
        return -1;
    if (reg > 0xffffffffu - RB_VCN_STAT_BASE1_DW)
        return -1;
    *out_dw = RB_VCN_STAT_BASE1_DW + reg;
    return 0;
}

static inline int rb_vcn_stat_b0_dw(uint32_t reg, uint32_t *out_dw)
{
    if (!out_dw)
        return -1;
    if (reg > 0xffffffffu - RB_VCN_STAT_BASE0_DW)
        return -1;
    *out_dw = RB_VCN_STAT_BASE0_DW + reg;
    return 0;
}

static inline int rb_vcn_stat_ctl_gbaddr_dw(uint32_t *out_dw)
{
    if (!out_dw)
        return -1;
    *out_dw = RB_VCN_STAT_CTL_GBADDR_DW;
    return 0;
}

static inline uint32_t rb_vcn_stat_ctl_alive(uint32_t ctl_gbaddr)
{
    return ctl_gbaddr != 0xffffffffu;
}

static inline uint32_t rb_vcn_stat_verdict(const struct rb_vcn_stat_raw *raw)
{
    uint32_t s, p;
    if (!raw)
        return RB_VCN_STAT_V_NONE;
    s = raw->status;
    p = raw->power;
    if (s == 0xffffffffu || p == 0xffffffffu)
        return RB_VCN_STAT_V_UNREADABLE;
    if (s & RB_VCN_STATUS_UVD_BUSY)
        return RB_VCN_STAT_V_BUSY;
    if ((s & RB_VCN_STATUS_WAIT_MASK) == RB_VCN_STATUS_IDLE)
        return RB_VCN_STAT_V_VCPU_IDLE;
    if (s == 0u && p == 0u)
        return RB_VCN_STAT_V_OFF;
    return RB_VCN_STAT_V_OTHER;
}

static inline uint32_t rb_vcn_stat_verdict_ctl(const struct rb_vcn_stat_raw *raw,
                                               uint32_t ctl_gbaddr)
{
    if (!rb_vcn_stat_ctl_alive(ctl_gbaddr))
        return RB_VCN_STAT_V_CTL_DEAD;
    return rb_vcn_stat_verdict(raw);
}

static inline void rb_vcn_stat_decode(const struct rb_vcn_stat_raw *raw,
                                      struct rb_vcn_stat_view *out)
{
    uint32_t s, p, v, m, r;
    if (!out)
        return;
    out->rbc_busy = 0; out->vcpu_report = 0; out->rbc_gpcom = 0; out->sys_gpcom_req = 0;
    out->pwr_status = 0; out->pg_mode = 0; out->cg_mode = 0; out->pg_en = 0; out->stall_dpg = 0;
    out->vcpu_clk_en = 0; out->vcpu_blk_rst = 0; out->vcpu_runstall = 0;
    out->mastint_vcpu_en = 0;
    out->sr_rbc = 0; out->sr_lbsi = 0; out->sr_lmi = 0; out->sr_vcpu = 0;
    out->sr_udec = 0; out->sr_cxw = 0;
    out->idle = 0; out->uvd_busy = 0;
    if (!raw)
        return;
    s = raw->status;
    p = raw->power;
    v = raw->vcpu_cntl;
    m = raw->mastint_en;
    r = raw->soft_reset;
    out->rbc_busy        = (uint8_t)((s & RB_VCN_STATUS_RBC_BUSY_MASK) != 0u);
    out->vcpu_report     = (uint8_t)((s & RB_VCN_STATUS_VCPU_REPORT_MASK) >> RB_VCN_STATUS_VCPU_REPORT_SHIFT);
    out->rbc_gpcom       = (uint8_t)((s & RB_VCN_STATUS_RBC_ACCESS_GPCOM_MASK) != 0u);
    out->sys_gpcom_req   = (uint8_t)((s & RB_VCN_STATUS_SYS_GPCOM_REQ_MASK) != 0u);
    out->pwr_status      = (uint8_t)(p & RB_VCN_POWER_STATUS_MASK);
    out->pg_mode         = (uint8_t)((p & RB_VCN_POWER_PG_MODE_MASK) != 0u);
    out->cg_mode         = (uint8_t)((p & RB_VCN_POWER_CG_MODE_MASK) >> 4);
    out->pg_en           = (uint8_t)((p & RB_VCN_POWER_PG_EN_MASK) != 0u);
    out->stall_dpg       = (uint8_t)((p & RB_VCN_POWER_STALL_DPG_MASK) != 0u);
    out->vcpu_clk_en     = (uint8_t)((v & RB_VCN_VCPU_CLK_EN_MASK) != 0u);
    out->vcpu_blk_rst    = (uint8_t)((v & RB_VCN_VCPU_BLK_RST_MASK) != 0u);
    out->vcpu_runstall   = (uint8_t)((v & RB_VCN_VCPU_RUNSTALL_MASK) != 0u);
    out->mastint_vcpu_en = (uint8_t)((m & RB_VCN_MASTINT_VCPU_EN_MASK) != 0u);
    out->sr_rbc  = (uint8_t)((r & RB_VCN_SOFT_RESET_RBC_MASK) != 0u);
    out->sr_lbsi = (uint8_t)((r & RB_VCN_SOFT_RESET_LBSI_MASK) != 0u);
    out->sr_lmi  = (uint8_t)((r & RB_VCN_SOFT_RESET_LMI_MASK) != 0u);
    out->sr_vcpu = (uint8_t)((r & RB_VCN_SOFT_RESET_VCPU_MASK) != 0u);
    out->sr_udec = (uint8_t)((r & RB_VCN_SOFT_RESET_UDEC_MASK) != 0u);
    out->sr_cxw  = (uint8_t)((r & RB_VCN_SOFT_RESET_CXW_MASK) != 0u);
    out->idle     = (uint8_t)((s & RB_VCN_STATUS_WAIT_MASK) == RB_VCN_STATUS_IDLE);
    out->uvd_busy = (uint8_t)((s & RB_VCN_STATUS_UVD_BUSY) != 0u);
}

#endif /* RB_VCN_STAT_H */
