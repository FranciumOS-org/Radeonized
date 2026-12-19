/* 3bnd-bn: the pipe-1 snapshot table and recorder (src/common/rb_pipesnap.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * The break-it run (the wedge test removed from rb_pipesnap_check in a scratch copy)
 * is recorded in journal 3bnd-bn.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_pipesnap.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL pipesnap: %s\n", what); fails++; }
}

static int name_is(uint32_t i, const char *want) {
    return i < RB_PIPESNAP_N && strcmp(rb_pipesnap_tbl[i].name, want) == 0;
}

/* P1: the table is sound, its anchors are where dcn_3_1_2_offset.h puts them, and
 * every entry is readable under the guard. */
static void case_table(void) {
    uint32_t i, j;
    ck(RB_PIPESNAP_N == 175u, "entry count is 175 (106 + 69 DIG/DP/OTG/SYMCLK, 3bnd-bq)");
    ck(RB_PIPESNAP_N <= RB_PIPESNAP_CAP, "entry count within the cap");
    /* 3bnd-bq: the blob layout is one block of words, no overlap, no gap. */
    ck(RB_PIPESNAP_W_CMASK == RB_PIPESNAP_W_RMASK + RB_PIPESNAP_MASK_DW, "blob: changed mask follows read mask");
    ck(RB_PIPESNAP_W_SKIPPED == RB_PIPESNAP_W_CMASK + RB_PIPESNAP_MASK_DW, "blob: skipped follows changed mask");
    ck(RB_PIPESNAP_W_OTG1_FC == RB_PIPESNAP_W_SKIPPED + 1u, "blob: OTG1 frame follows skipped");
    ck(RB_PIPESNAP_W_OTG0_FC == RB_PIPESNAP_W_OTG1_FC + 4u, "blob: OTG0 frame follows OTG1 frame");
    ck(RB_PIPESNAP_W_VIOL == RB_PIPESNAP_W_OTG0_FC + 4u && RB_PIPESNAP_HDR_DW == 34u, "blob: violations then header end at 34");
    ck(RB_PIPESNAP_VER == 2u, "blob version 2");
    /* 3bnd-bq: every DIG0/DP0 entry (panel) has its DIG2/DP2 twin (external link). The
     * DIG2 side has two older entries (DIG2_DIG_OUTPUT_CRC_*) with no panel twin, so the
     * check is one way: panel -> external. */
    {
        uint32_t k, m, c0 = 0u, miss = 0u;
        for (k = 0u; k < RB_PIPESNAP_N; k++) {
            const char *nm = rb_pipesnap_tbl[k].name;
            const char *tw = 0;
            char buf[64];
            if (strncmp(nm, "DIG0_", 5) == 0) { snprintf(buf, sizeof(buf), "DIG2_%s", nm + 5); tw = buf; }
            else if (strncmp(nm, "DP0_", 4) == 0) { snprintf(buf, sizeof(buf), "DP2_%s", nm + 4); tw = buf; }
            if (!tw)
                continue;
            c0++;
            for (m = 0u; m < RB_PIPESNAP_N; m++)
                if (strcmp(rb_pipesnap_tbl[m].name, tw) == 0)
                    break;
            if (m == RB_PIPESNAP_N)
                miss++;
        }
        ck(c0 == 32u && miss == 0u, "every DIG0/DP0 entry has its DIG2/DP2 twin (32 panel entries)");
    }
    ck(rb_pipesnap_check(rb_pipesnap_tbl, RB_PIPESNAP_N) == 0u, "table sound (no dup, bounds, wedge, null)");
    for (i = 0u; i < RB_PIPESNAP_N; i++) {
        ck(rb_pipesnap_read_ok(i) == 1, "every table entry passes the read guard");
        for (j = 0u; j < i; j++)
            ck(strcmp(rb_pipesnap_tbl[i].name, rb_pipesnap_tbl[j].name) != 0, "names unique");
    }
    /* Anchors: base[BASE_IDX] + offset, the same values as tools/re and rb_pipe_allow.h. */
    ck(name_is(RB_PIPESNAP_IX_OTG1_FC, "OTG1_OTG_STATUS_FRAME_COUNT") && rb_pipesnap_dw(RB_PIPESNAP_IX_OTG1_FC) == 0x508cu,
       "OTG1 frame count index and dword 0x508c");
    ck(name_is(RB_PIPESNAP_IX_OTG0_FC, "OTG0_OTG_STATUS_FRAME_COUNT") && rb_pipesnap_dw(RB_PIPESNAP_IX_OTG0_FC) == 0x500cu,
       "OTG0 frame count index and dword 0x500c");
    ck(name_is(2u, "OTG1_OTG_STATUS_FRAME_COUNT"), "OTG1 frame count is entry 2");
    ck(name_is(105u, "OTG0_OTG_STATUS_FRAME_COUNT"), "OTG0 frame count is entry 105");
    ck(name_is(0u, "OTG1_OTG_CONTROL") && rb_pipesnap_dw(0u) == 0x5081u, "OTG1_OTG_CONTROL dword 0x5081");
    ck(rb_pipesnap_dw(RB_PIPESNAP_N) == 0u, "out-of-range entry has dword 0");
    /* Named anchors from the other blocks (dwords agree with rb_pipe_allow.h). */
    {
        uint32_t k;
        static const struct { const char *n; uint32_t dw; } an[] = {
            { "OTG1_PIXEL_RATE_CNTL", 0x0144u },
            { "SYMCLKC_CLOCK_ENABLE", 0x0162u },
            { "VTG1_CONTROL", 0x39eeu },
            { "DOMAIN1_PG_STATUS", 0x3543u },
            { "DIG2_DIG_BE_CNTL", 0x5770u },
            { "DP2_DP_VID_STREAM_CNTL", 0x57ccu },
            { "HUBPREQ1_DCSURF_SURFACE_INUSE", 0x3bbdu },
            /* 3bnd-bq anchors (base 1 = 0xc0, base 2 = 0x34c0). */
            { "DIG0_DIG_FE_CNTL", 0x554bu },
            { "DP0_DP_LINK_CNTL", 0x55c8u },
            { "DP0_DP_VID_STREAM_CNTL", 0x55ccu },
            { "DIO_LINKA_CNTL", 0x53c4u },
            { "OPP_PIPE0_OPP_PIPE_CONTROL", 0x4d4cu },
            { "OTG0_OTG_H_TOTAL", 0x4feau },
            { "OTG0_PIXEL_RATE_CNTL", 0x0140u },
            { "SYMCLKA_CLOCK_ENABLE", 0x0160u },
            { "DPSTREAMCLK_CNTL", 0x010au },
        };
        for (k = 0u; k < sizeof(an) / sizeof(an[0]); k++) {
            int found = 0;
            for (i = 0u; i < RB_PIPESNAP_N; i++) {
                if (strcmp(rb_pipesnap_tbl[i].name, an[k].n) == 0) {
                    found = 1;
                    ck(rb_pipesnap_tbl[i].dw == an[k].dw, an[k].n);
                }
            }
            ck(found, an[k].n);
        }
    }
}

/* P2: the check rejects each kind of break. A copy with the break is run, not the
 * shipped table. Break-it count: each case must report at least one violation. */
static void case_guards(void) {
    static rb_pipesnap_reg_t t[RB_PIPESNAP_CAP + 1u];
    uint32_t i;
    for (i = 0u; i < 4u; i++) {
        t[i].dw = 0x1000u + i;
        t[i].name = "x";
    }
    ck(rb_pipesnap_check(t, 4u) == 0u, "clean synthetic table passes");

    t[2].dw = t[1].dw;
    ck(rb_pipesnap_check(t, 4u) > 0u, "duplicate dword rejected");
    t[2].dw = 0x1002u;

    t[3].dw = RB_PIPESNAP_BAR5_DW;
    ck(rb_pipesnap_check(t, 4u) > 0u, "dword at BAR5 end rejected");
    t[3].dw = 0x1003u;

    t[3].dw = 0u;
    ck(rb_pipesnap_check(t, 4u) > 0u, "dword 0 rejected");
    t[3].dw = 0x1003u;

    t[1].dw = 0x5e00u;   /* inside the DPCS wedge band [0x5de8..0x624e] */
    ck(rb_pipesnap_check(t, 4u) > 0u, "wedge-band dword rejected");
    t[1].dw = 0x1001u;

    t[0].name = 0;
    ck(rb_pipesnap_check(t, 4u) > 0u, "null name rejected");
    t[0].name = "x";

    ck(rb_pipesnap_check(t, 0u) > 0u, "n = 0 rejected");
    ck(rb_pipesnap_check(t, RB_PIPESNAP_CAP + 1u) > 0u, "n over the cap rejected");
    ck(rb_pipesnap_check(t, 4u) == 0u, "copy restored passes");

    ck(rb_pipesnap_read_ok(RB_PIPESNAP_N) == 0, "index past the table is never read");
}

/* P3: the recorder. Unread entries are never values; frame counters and the sticky
 * changed mask follow the reads; the blob carries the same facts. */
static void case_record(void) {
    static rb_pipesnap_t s;
    static uint32_t vals[RB_PIPESNAP_N], mask[RB_PIPESNAP_MASK_DW], out[RB_PIPESNAP_BLOB_DW];
    uint32_t i, n;

    memset(&s, 0, sizeof(s));
    memset(mask, 0, sizeof(mask));
    for (i = 0u; i < RB_PIPESNAP_N; i++)
        vals[i] = 0u;

    /* R1: nothing read (DAL self not live). Counted, and every entry is UNREAD. */
    rb_pipesnap_note(&s, vals, mask, 100u, RB_PIPESNAP_WHY_NOSELF);
    ck(s.seq == 1u && s.nolive == 1u && s.why == RB_PIPESNAP_WHY_NOSELF, "R1 no-self counted");
    ck(s.skipped == RB_PIPESNAP_N, "R1 every entry skipped");
    ck(s.fc1.samples == 0u && s.fc0.samples == 0u, "R1 frame counters not sampled");
    n = rb_pipesnap_pack(&s, out);
    ck(n == RB_PIPESNAP_BLOB_DW, "R1 pack length");
    ck(out[0] == RB_PIPESNAP_VER && out[4] == RB_PIPESNAP_N, "R1 version and N");
    ck(out[RB_PIPESNAP_HDR_DW] == RB_PIPESNAP_UNREAD, "R1 unread entry is UNREAD, not a value");
    ck(out[RB_PIPESNAP_W_SKIPPED] == RB_PIPESNAP_N, "R1 skipped count in blob");

    /* R2: full read, frames 5, 5, 7 for OTG1 and 9, 9, 9 for OTG0. Entry 10 moves,
     * entry 11 does not. */
    for (i = 0u; i < RB_PIPESNAP_N; i++) {
        rb_pipesnap_mask_set(mask, i);
        vals[i] = 0x1000u + i;
    }
    vals[RB_PIPESNAP_IX_OTG1_FC] = 5u;
    vals[RB_PIPESNAP_IX_OTG0_FC] = 9u;
    rb_pipesnap_note(&s, vals, mask, 200u, RB_PIPESNAP_WHY_OK);
    ck(s.first_mask[0] != 0u, "R2 first values recorded");
    vals[RB_PIPESNAP_IX_OTG1_FC] = 5u;
    vals[RB_PIPESNAP_IX_OTG0_FC] = 9u;
    vals[10] = 0x2000u;
    rb_pipesnap_note(&s, vals, mask, 300u, RB_PIPESNAP_WHY_OK);
    vals[RB_PIPESNAP_IX_OTG1_FC] = 7u;
    rb_pipesnap_note(&s, vals, mask, 400u, RB_PIPESNAP_WHY_OK);
    ck(s.fc1.first == 5u && s.fc1.last == 7u, "R2 OTG1 frame first and last");
    ck(s.fc1.changes == 1u && s.fc1.samples == 3u, "R2 OTG1 frame changes and samples");
    ck(s.fc0.changes == 0u && s.fc0.samples == 3u, "R2 OTG0 control: flat, sampled");
    ck(rb_pipesnap_mask_get(s.changed_mask, 10) == 1, "R2 moved entry marked changed");
    ck(rb_pipesnap_mask_get(s.changed_mask, 11) == 0, "R2 steady entry not marked");
    ck(rb_pipesnap_mask_get(s.changed_mask, RB_PIPESNAP_IX_OTG1_FC) == 1, "R2 OTG1 frame marked changed");

    /* R3: the frame counter of OTG0 is not read; its record stays 0 samples and the
     * latest blob says so (rule 14), not a stale value. */
    mask[RB_PIPESNAP_IX_OTG0_FC >> 5] &= ~(1u << (RB_PIPESNAP_IX_OTG0_FC & 31u));
    rb_pipesnap_note(&s, vals, mask, 500u, RB_PIPESNAP_WHY_OK);
    ck(rb_pipesnap_mask_get(s.read_mask, RB_PIPESNAP_IX_OTG0_FC) == 0, "R3 unread frame not in read mask");
    n = rb_pipesnap_pack(&s, out);
    ck(out[RB_PIPESNAP_HDR_DW + RB_PIPESNAP_IX_OTG0_FC] == RB_PIPESNAP_UNREAD, "R3 unread frame is UNREAD in blob");
    ck(out[RB_PIPESNAP_HDR_DW + 10] == 0x2000u, "R3 blob carries the moved value");
    ck(out[1] == 5u && out[2] == 500u, "R3 seq and ms of the latest");
    ck(out[RB_PIPESNAP_W_OTG1_FC] == 5u && out[RB_PIPESNAP_W_OTG1_FC + 1u] == 7u &&
       out[RB_PIPESNAP_W_OTG1_FC + 2u] == 1u && out[RB_PIPESNAP_W_OTG1_FC + 3u] == 4u,
       "R3 OTG1 frame words in blob (4 reads)");
    ck(out[RB_PIPESNAP_W_OTG0_FC] == 9u && out[RB_PIPESNAP_W_OTG0_FC + 3u] == 3u, "R3 OTG0 frame words in blob");
    ck(n == RB_PIPESNAP_BLOB_DW, "R3 pack length");
}

int pipesnap_tests(void) {
    int before = fails;
    case_table();
    case_guards();
    case_record();
    printf("pipesnap: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef RB_PIPESNAP_STANDALONE
int main(void) {
    int n = pipesnap_tests();
    return n ? 1 : 0;
}
#endif
