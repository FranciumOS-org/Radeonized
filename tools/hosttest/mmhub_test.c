/* mmhub_test.c - rb_mmhub.h: every offset pair against Linux's two headers by
 * register name, and the remap's refusals. Headers come from
 * tools/fetch_linux_ref.sh; without them the name check is skipped. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rb_mmhub.h"

static int fails;
static void ok(int cond, const char *what)
{
    if (cond) { printf("ok   %s\n", what); }
    else      { printf("FAIL %s\n", what); fails++; }
}

/* value of "#define mm<name> <n>", or -1 */
static long reg(const char *hdr, const char *name)
{
    char want[128], line[256];
    long v = -1;
    FILE *f = fopen(hdr, "r");
    if (!f) { return -1; }
    snprintf(want, sizeof(want), "#define mm%s ", name);
    while (v < 0 && fgets(line, sizeof(line), f))
        if (!strncmp(line, want, strlen(want)))
            v = strtol(line + strlen(want), NULL, 0);
    fclose(f);
    return v;
}

static void name_of(unsigned i, char *out, size_t n)
{
    static const char *head[RB_MMHUB_HEAD] = {
        "MMMC_VM_MX_L1_TLB_CNTL", "MMVM_L2_CNTL", "MMVM_L2_CNTL2",
        "MMVM_L2_CNTL3", "MMVM_L2_CNTL4", "MMVM_L2_PROTECTION_FAULT_CNTL",
        "MMVM_L2_PROTECTION_FAULT_CNTL2", "MMVM_L2_PROTECTION_FAULT_MM_CNTL3",
        "MMVM_L2_PROTECTION_FAULT_MM_CNTL4", "MMVM_L2_PROTECTION_FAULT_STATUS",
        "MMVM_L2_PROTECTION_FAULT_ADDR_LO32",
        "MMVM_L2_PROTECTION_FAULT_ADDR_HI32",
    };
    static const char *ctx[RB_MMHUB_CTX_REGS] = {
        "PAGE_TABLE_BASE_ADDR_LO32", "PAGE_TABLE_BASE_ADDR_HI32",
        "PAGE_TABLE_START_ADDR_LO32", "PAGE_TABLE_START_ADDR_HI32",
        "PAGE_TABLE_END_ADDR_LO32", "PAGE_TABLE_END_ADDR_HI32", "CNTL",
    };
    static const char *eng[RB_MMHUB_ENG_REGS] = {
        "ADDR_RANGE_LO32", "ADDR_RANGE_HI32", "REQ", "ACK", "SEM",
    };
    if (i < RB_MMHUB_HEAD) { snprintf(out, n, "%s", head[i]); return; }
    i -= RB_MMHUB_HEAD;
    if (i < RB_MMHUB_CTX * RB_MMHUB_CTX_REGS) {
        snprintf(out, n, "MMVM_CONTEXT%u_%s", i / RB_MMHUB_CTX_REGS,
                 ctx[i % RB_MMHUB_CTX_REGS]);
        return;
    }
    i -= RB_MMHUB_CTX * RB_MMHUB_CTX_REGS;
    snprintf(out, n, "MMVM_INVALIDATE_ENG%u_%s", i / RB_MMHUB_ENG_REGS,
             eng[i % RB_MMHUB_ENG_REGS]);
}

int mmhub_tests(void)
{
    static const char *h20 = "third_party/linux-ref/mmhub_2_0_0_offset.h";
    static const char *h23 = "third_party/linux-ref/mmhub_2_3_0_offset.h";
    static uint32_t t[RB_MMHUB_REGS + 1], keep[RB_MMHUB_REGS + 1];
    uint32_t base = 0;
    FILE *f;
    fails = 0;

    ok(RB_MMHUB_REGS * 4 == 0x358, "mmhub table is the 0x358 bytes Apple fills");

    f = fopen(h23, "r");
    if (!f) {
        printf("skip mmhub names: run tools/fetch_linux_ref.sh\n");
    } else {
        unsigned bad = 0;
        fclose(f);
        for (unsigned i = 0; i < RB_MMHUB_REGS; i++) {
            char nm[96], idx[112];
            name_of(i, nm, sizeof(nm));
            snprintf(idx, sizeof(idx), "%s_BASE_IDX", nm);
            if (reg(h20, nm) != (long)rb_mmhub_off(i, 0) ||
                reg(h23, nm) != (long)rb_mmhub_off(i, 1) || reg(h23, idx) != 1) {
                if (bad++ < 5)
                    printf("     mmhub entry %u %s: 2.0 %lx/%x 2.3 %lx/%x\n", i, nm,
                           reg(h20, nm), rb_mmhub_off(i, 0),
                           reg(h23, nm), rb_mmhub_off(i, 1));
            }
        }
        ok(bad == 0, "mmhub all 214 offsets match both headers by name");
        for (unsigned i = bad = 0; i < RB_MMHUB_RD_N; i++) {
            char idx[112];
            snprintf(idx, sizeof(idx), "%s_BASE_IDX", rb_mmhub_rd[i].name);
            bad += reg(h23, rb_mmhub_rd[i].name) != rb_mmhub_rd[i].off || reg(h23, idx) != 1;
        }
        ok(bad == 0, "mmhub read list matches the header by name");
    }

    for (unsigned i = 0; i < RB_MMHUB_REGS; i++) t[i] = 0x13200u + rb_mmhub_off(i, 0);
    t[RB_MMHUB_REGS] = 0x5a5a5a5au;
    ok(rb_mmhub_remap(t, &base) == 0 && base == 0x13200u, "mmhub remaps Apple's layout");
    {
        unsigned bad = 0;
        for (unsigned i = 0; i < RB_MMHUB_REGS; i++)
            bad += t[i] != 0x1a000u + rb_mmhub_off(i, 1);
        ok(bad == 0 && t[RB_MMHUB_REGS] == 0x5a5a5a5au, "mmhub writes 214 entries only");
    }
    memcpy(keep, t, sizeof(t));
    ok(rb_mmhub_remap(t, &base) == -1 && !memcmp(t, keep, sizeof(t)),
       "mmhub refuses an already remapped table");
    for (unsigned i = 0; i < RB_MMHUB_REGS; i++) t[i] = 0x1a000u + rb_mmhub_off(i, 0);
    t[RB_MMHUB_REGS - 1] += 1;
    memcpy(keep, t, sizeof(t));
    ok(rb_mmhub_remap(t, &base) == -1 && !memcmp(t, keep, sizeof(t)),
       "mmhub writes nothing when only the last entry differs");
    memset(t, 0, sizeof(t));
    ok(rb_mmhub_remap(t, &base) == -1 && rb_mmhub_remap(0, &base) == -1,
       "mmhub refuses zeros and null");
    ok(rb_mmhub_rd_listed(0x1a70c) && !rb_mmhub_rd_listed(0x1aa00) &&
       !rb_mmhub_rd_listed(0x1a70f) && !rb_mmhub_rd_listed(0x70c),
       "mmhub read list: fault status yes, semaphore and neighbours no");
    return fails;
}
