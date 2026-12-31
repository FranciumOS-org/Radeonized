/*
 * rb_mmhub.h - move Apple's MMHUB register table from the 2.0 layout to this
 * chip's (3bnd-ic). Pure: the plugin hook and hosttest share it.
 *
 * AMDRadeonX6000_AMDMMHub_2_1_0::fillVMRegisters writes 214 dword addresses
 * into AMD_GFX10_VM_REGS_PER_HUB: segment base + mmhub_2_0_0 offset. This chip
 * is MMHUB 2.4.0 (Linux: mmhub_v2_3, mmhub_2_3_0 offsets, segment 0x1a000), so
 * a video client's page tables and TLB flushes go where nothing answers.
 *
 * The table is rewritten only when all 214 entries are one base plus the 2.0
 * offset expected at that index. Anything else: nothing is written.
 * hosttest checks every offset pair by register name against Linux's headers.
 */
#ifndef RB_MMHUB_H
#define RB_MMHUB_H

#include <stdint.h>

#define RB_MMHUB_CTX      16u
#define RB_MMHUB_ENG      18u
#define RB_MMHUB_HEAD     12u
#define RB_MMHUB_CTX_REGS 7u
#define RB_MMHUB_ENG_REGS 5u
#define RB_MMHUB_REGS     (RB_MMHUB_HEAD + RB_MMHUB_CTX * RB_MMHUB_CTX_REGS + \
                           RB_MMHUB_ENG * RB_MMHUB_ENG_REGS)
#define RB_MMHUB_YC_BASE  0x1a000u      /* discovery: MMHUB segment 1 */

/* Offset of table entry i: yc == 0 Apple's 2.0 layout, else this chip's. */
static inline uint32_t rb_mmhub_off(unsigned i, int yc)
{
    static const uint16_t head[RB_MMHUB_HEAD][2] = {
        { 0x873, 0x8f3 },                               /* MX_L1_TLB_CNTL */
        { 0x680, 0x700 }, { 0x681, 0x701 }, { 0x682, 0x702 }, /* L2_CNTL1-3 */
        { 0x698, 0x718 },                               /* L2_CNTL4 */
        { 0x688, 0x708 }, { 0x689, 0x709 },             /* FAULT_CNTL, 2 */
        { 0x68a, 0x70a }, { 0x68b, 0x70b },             /* MM_CNTL3, 4 */
        { 0x68c, 0x70c },                               /* FAULT_STATUS */
        { 0x68d, 0x70d }, { 0x68e, 0x70e },             /* FAULT_ADDR lo, hi */
    };
    /* PT base lo/hi, start lo/hi, end lo/hi, context cntl */
    static const uint16_t ctx[RB_MMHUB_CTX_REGS][4] = {
        /* 2.0, stride, 2.3, stride */
        { 0x72b, 2, 0x940, 8 }, { 0x72c, 2, 0x941, 8 },
        { 0x74b, 2, 0x942, 8 }, { 0x74c, 2, 0x943, 8 },
        { 0x76b, 2, 0x944, 8 }, { 0x76c, 2, 0x945, 8 },
        { 0x6c0, 1, 0x740, 1 },
    };
    /* range lo, range hi, request, ack, semaphore */
    static const uint16_t eng[RB_MMHUB_ENG_REGS][4] = {
        { 0x707, 2, 0xa03, 8 }, { 0x708, 2, 0xa04, 8 },
        { 0x6e3, 1, 0xa01, 8 }, { 0x6f5, 1, 0xa02, 8 },
        { 0x6d1, 1, 0xa00, 8 },
    };
    if (i < RB_MMHUB_HEAD)
        return head[i][yc ? 1 : 0];
    i -= RB_MMHUB_HEAD;
    if (i < RB_MMHUB_CTX * RB_MMHUB_CTX_REGS) {
        const uint16_t *r = ctx[i % RB_MMHUB_CTX_REGS];
        const uint32_t n = i / RB_MMHUB_CTX_REGS;
        return yc ? r[2] + n * r[3] : r[0] + n * r[1];
    }
    i -= RB_MMHUB_CTX * RB_MMHUB_CTX_REGS;
    {
        const uint16_t *r = eng[i % RB_MMHUB_ENG_REGS];
        const uint32_t n = i / RB_MMHUB_ENG_REGS;
        return yc ? r[2] + n * r[3] : r[0] + n * r[1];
    }
}

/* 0 and *old_base set on success; -1 and the table untouched otherwise. */
static inline int rb_mmhub_remap(uint32_t *t, uint32_t *old_base)
{
    uint32_t base;
    if (!t || t[0] < rb_mmhub_off(0, 0))
        return -1;
    base = t[0] - rb_mmhub_off(0, 0);
    for (unsigned i = 0; i < RB_MMHUB_REGS; i++)
        if (t[i] != base + rb_mmhub_off(i, 0))
            return -1;
    for (unsigned i = 0; i < RB_MMHUB_REGS; i++)
        t[i] = RB_MMHUB_YC_BASE + rb_mmhub_off(i, 1);
    if (old_base)
        *old_base = base;
    return 0;
}

/* 3bnd-im: MMHUB state rbpoke may READ (never write). No semaphore register
 * is here: reading one takes it. Offsets on segment 1, checked by name. */
static const struct { uint16_t off; const char *name; } rb_mmhub_rd[] = {
    { 0x8d7, "MMMC_VM_FB_OFFSET" },
    { 0x8d8, "MMMC_VM_SYSTEM_APERTURE_DEFAULT_ADDR_LSB" },
    { 0x8d9, "MMMC_VM_SYSTEM_APERTURE_DEFAULT_ADDR_MSB" },
    { 0x8ec, "MMMC_VM_FB_LOCATION_BASE" },
    { 0x8ed, "MMMC_VM_FB_LOCATION_TOP" },
    { 0x8ee, "MMMC_VM_AGP_TOP" },
    { 0x8ef, "MMMC_VM_AGP_BOT" },
    { 0x8f0, "MMMC_VM_AGP_BASE" },
    { 0x8f1, "MMMC_VM_SYSTEM_APERTURE_LOW_ADDR" },
    { 0x8f2, "MMMC_VM_SYSTEM_APERTURE_HIGH_ADDR" },
    { 0x8f3, "MMMC_VM_MX_L1_TLB_CNTL" },
    { 0x700, "MMVM_L2_CNTL" },
    { 0x701, "MMVM_L2_CNTL2" },
    { 0x708, "MMVM_L2_PROTECTION_FAULT_CNTL" },
    { 0x70c, "MMVM_L2_PROTECTION_FAULT_STATUS" },
    { 0x70d, "MMVM_L2_PROTECTION_FAULT_ADDR_LO32" },
    { 0x70e, "MMVM_L2_PROTECTION_FAULT_ADDR_HI32" },
    { 0x740, "MMVM_CONTEXT0_CNTL" },
    { 0x742, "MMVM_CONTEXT2_CNTL" },
    { 0x940, "MMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32" },
    { 0x941, "MMVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_HI32" },
    { 0x942, "MMVM_CONTEXT0_PAGE_TABLE_START_ADDR_LO32" },
    { 0x943, "MMVM_CONTEXT0_PAGE_TABLE_START_ADDR_HI32" },
    { 0x944, "MMVM_CONTEXT0_PAGE_TABLE_END_ADDR_LO32" },
    { 0x945, "MMVM_CONTEXT0_PAGE_TABLE_END_ADDR_HI32" },
    { 0x950, "MMVM_CONTEXT2_PAGE_TABLE_BASE_ADDR_LO32" },
    { 0x951, "MMVM_CONTEXT2_PAGE_TABLE_BASE_ADDR_HI32" },
    { 0x952, "MMVM_CONTEXT2_PAGE_TABLE_START_ADDR_LO32" },
    { 0x954, "MMVM_CONTEXT2_PAGE_TABLE_END_ADDR_LO32" },
    { 0xa02, "MMVM_INVALIDATE_ENG0_ACK" },
    { 0xa8a, "MMVM_INVALIDATE_ENG17_ACK" },
};
#define RB_MMHUB_RD_N (sizeof(rb_mmhub_rd) / sizeof(rb_mmhub_rd[0]))

static inline int rb_mmhub_rd_listed(uint32_t dw)
{
    for (unsigned i = 0; i < RB_MMHUB_RD_N; i++)
        if (dw == RB_MMHUB_YC_BASE + rb_mmhub_rd[i].off)
            return 1;
    return 0;
}

#endif /* RB_MMHUB_H */
