/* SPDX-License-Identifier: MIT */
/* vcn-p1d: rb_vcn_stat.h against fixed Linux offsets/masks and verdicts. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "rb_vcn_stat.h"

int vcn_stat_tests(void);

static int fails;
#define CHECK(cond, msg) do { \
    if (cond) { printf("ok   vcn_stat: %s\n", (msg)); } \
    else { printf("FAIL vcn_stat: %s\n", (msg)); fails++; } \
} while (0)

int vcn_stat_tests(void)
{
    fails = 0;
    printf("\n-- vcn status registers (vcn-p1d) --\n");

    /* Linux vcn_3_0_0_offset.h dword offsets and BASE_IDX 1. */
    CHECK(RB_VCN_STAT_REG_POWER == 0x4 && RB_VCN_STAT_REG_GFX10_CFG == 0x4a &&
          RB_VCN_STAT_REG_STATUS == 0x80 && RB_VCN_STAT_REG_SOFT_RESET == 0x84 &&
          RB_VCN_STAT_REG_MASTINT_EN == 0xa1 && RB_VCN_STAT_REG_VCPU_CNTL == 0x156,
          "register offsets match vcn_3_0_0_offset.h");
    CHECK(RB_VCN_STAT_BASE_IDX == 1 && RB_VCN_STAT_BASE1_DW == 0x7e00,
          "VCN instance base[1] is 0x7e00");

    uint32_t dw = 0;
    CHECK(rb_vcn_stat_dw(RB_VCN_STAT_REG_STATUS, &dw) == 0 && dw == 0x7e80,
          "UVD_STATUS byte base resolves to dword 0x7e80");
    CHECK(rb_vcn_stat_dw(RB_VCN_STAT_REG_VCPU_CNTL, &dw) == 0 && dw == 0x7f56,
          "UVD_VCPU_CNTL resolves to dword 0x7f56");
    CHECK(rb_vcn_stat_dw(RB_VCN_STAT_REG_STATUS, NULL) == -1,
          "null output refused");

    struct rb_vcn_stat_raw raw;
    memset(&raw, 0, sizeof(raw));
    raw.status = RB_VCN_STATUS_IDLE;
    raw.power = RB_VCN_POWER_TILES_OFF;
    CHECK(rb_vcn_stat_verdict(&raw) == RB_VCN_STAT_V_VCPU_IDLE,
          "status bit1 clear of busy is VCPU_IDLE (Linux start check)");
    raw.status = RB_VCN_STATUS_UVD_BUSY;
    CHECK(rb_vcn_stat_verdict(&raw) == RB_VCN_STAT_V_BUSY,
          "status bit2 set is BUSY");
    raw.status = RB_VCN_STATUS_IDLE | RB_VCN_STATUS_UVD_BUSY;
    CHECK(rb_vcn_stat_verdict(&raw) == RB_VCN_STAT_V_BUSY,
          "busy bit wins over idle");
    raw.status = 0;
    raw.power = 0;
    CHECK(rb_vcn_stat_verdict(&raw) == RB_VCN_STAT_V_OFF,
          "status and power both zero is OFF");
    raw.status = 0xffffffffu;
    raw.power = 0x00000001u;
    CHECK(rb_vcn_stat_verdict(&raw) == RB_VCN_STAT_V_UNREADABLE,
          "all-ones status is UNREADABLE");
    raw.status = 0x8u;
    raw.power = 0x1u;
    CHECK(rb_vcn_stat_verdict(&raw) == RB_VCN_STAT_V_OTHER,
          "unrecognised non-zero status is OTHER");
    CHECK(rb_vcn_stat_verdict(NULL) == RB_VCN_STAT_V_NONE,
          "null raw is NONE");

    struct rb_vcn_stat_view v;
    memset(&raw, 0, sizeof(raw));
    raw.status = RB_VCN_STATUS_RBC_BUSY_MASK | RB_VCN_STATUS_VCPU_REPORT_MASK |
                 RB_VCN_STATUS_RBC_ACCESS_GPCOM_MASK | RB_VCN_STATUS_SYS_GPCOM_REQ_MASK;
    raw.power = 0x800001ffu;
    raw.vcpu_cntl = RB_VCN_VCPU_CLK_EN_MASK | RB_VCN_VCPU_BLK_RST_MASK |
                    RB_VCN_VCPU_RUNSTALL_MASK;
    raw.mastint_en = RB_VCN_MASTINT_VCPU_EN_MASK;
    raw.soft_reset = RB_VCN_SOFT_RESET_RBC_MASK | RB_VCN_SOFT_RESET_LBSI_MASK |
                     RB_VCN_SOFT_RESET_LMI_MASK | RB_VCN_SOFT_RESET_VCPU_MASK |
                     RB_VCN_SOFT_RESET_UDEC_MASK | RB_VCN_SOFT_RESET_CXW_MASK;
    rb_vcn_stat_decode(&raw, &v);
    CHECK(v.rbc_busy == 1 && v.vcpu_report == 0x7f && v.rbc_gpcom == 1 &&
          v.sys_gpcom_req == 1, "UVD_STATUS fields decoded");
    CHECK(v.pwr_status == 3 && v.pg_mode == 1 && v.cg_mode == 3 &&
          v.pg_en == 1 && v.stall_dpg == 1, "UVD_POWER_STATUS fields decoded");
    CHECK(v.vcpu_clk_en == 1 && v.vcpu_blk_rst == 1 && v.vcpu_runstall == 1,
          "UVD_VCPU_CNTL fields decoded");
    CHECK(v.mastint_vcpu_en == 1, "UVD_MASTINT_EN VCPU_EN decoded");
    CHECK(v.sr_rbc == 1 && v.sr_lbsi == 1 && v.sr_lmi == 1 && v.sr_vcpu == 1 &&
          v.sr_udec == 1 && v.sr_cxw == 1, "UVD_SOFT_RESET fields decoded");
    CHECK(v.uvd_busy == 1 && v.idle == 0, "status idle/busy flags decoded");

    memset(&raw, 0, sizeof(raw));
    raw.status = RB_VCN_STATUS_IDLE;
    rb_vcn_stat_decode(&raw, &v);
    CHECK(v.idle == 1 && v.uvd_busy == 0 && v.vcpu_report == 1,
          "UVD_STATUS idle has VCPU_REPORT 1 and UVD_BUSY 0");
    rb_vcn_stat_decode(NULL, &v);
    CHECK(v.idle == 0 && v.rbc_busy == 0, "null decode clears the view");

    return fails;
}
