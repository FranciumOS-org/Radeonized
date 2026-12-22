/* 3dlp: the DP link preference's pure logic (src/common/rb_dlpref.h).
 *
 * Guards, each with a case that only passes when that guard is present (rule 48):
 *   Q1..Q8  the plan refuses in priority order; Q8 is the replace verdict
 *   M1, M2  the merge: NULL zeroes bytes 8..15, a pointer keeps them; lanes at +0,
 *           rate at +4, little-endian
 *   I1      the index search: found, absent, count 0, the 8-link cap
 *   S1      the default lanes and rate are table values
 *   A1      anchor + delta is the verified VA for SET and GET
 *   R1      both prologue tables equal the bytes in build/re (skipped when absent)
 *   SL      the round-robin slot stays inside the buffer ring
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dlpref.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dlpref: %s\n", what); fails++; }
}

static struct rb_dlp_in dlp_base(void) {
    struct rb_dlp_in in;
    memset(&in, 0, sizeof(in));
    in.armed = 1; in.osOk = 1; in.fnTextOk = 1; in.prologueOk = 1;
    in.linkPtrOk = 1; in.linkSig = RB_DLS_SIG_DP;
    return in;
}

static void case_plan(void) {
    struct rb_dlp_in in;
    in = dlp_base();
    ck(rb_dlp_plan(&in) == RB_DLP_V_REPLACE, "Q8 DP link replaces");
    in = dlp_base(); in.linkSig = RB_DLS_SIG_DP_MST;
    ck(rb_dlp_plan(&in) == RB_DLP_V_REPLACE, "Q8 DP MST link replaces");

    in = dlp_base(); in.armed = 0;
    ck(rb_dlp_plan(&in) == RB_DLP_V_DISARMED, "Q1 disarmed refuses");
    in = dlp_base(); in.osOk = 0;
    ck(rb_dlp_plan(&in) == RB_DLP_V_OS_UNMEASURED, "Q2 OS not measured refuses");
    in = dlp_base(); in.fnTextOk = 0;
    ck(rb_dlp_plan(&in) == RB_DLP_V_FN_TEXT, "Q3 function text refused");
    in = dlp_base(); in.prologueOk = 0;
    ck(rb_dlp_plan(&in) == RB_DLP_V_PROLOGUE, "Q4 prologue mismatch refused");
    in = dlp_base(); in.linkPtrOk = 0;
    ck(rb_dlp_plan(&in) == RB_DLP_V_LINK_PTR, "Q5 link pointer refused");
    in = dlp_base(); in.linkSig = RB_DLS_SIG_EDP;
    ck(rb_dlp_plan(&in) == RB_DLP_V_PANEL, "Q6 eDP refused (the internal panel)");
    in = dlp_base(); in.linkSig = RB_DLS_SIG_LVDS;
    ck(rb_dlp_plan(&in) == RB_DLP_V_PANEL, "Q6 LVDS refused");
    in = dlp_base(); in.linkSig = 0u;
    ck(rb_dlp_plan(&in) == RB_DLP_V_NOT_DP, "Q7 unknown signal refused (fail closed)");
    in = dlp_base(); in.linkSig = 0x10u;
    ck(rb_dlp_plan(&in) == RB_DLP_V_NOT_DP, "Q7 other signal refused");

    /* Priority: a disarmed boot refuses before any other guard is read. */
    in = dlp_base(); in.armed = 0; in.linkSig = RB_DLS_SIG_EDP;
    ck(rb_dlp_plan(&in) == RB_DLP_V_DISARMED, "Q1 wins over Q6");
    /* Priority: a bad pointer refuses before the signal is looked at. */
    in = dlp_base(); in.linkPtrOk = 0; in.linkSig = RB_DLS_SIG_EDP;
    ck(rb_dlp_plan(&in) == RB_DLP_V_LINK_PTR, "Q5 wins over Q6");
}

static void case_merge(void) {
    uint8_t src[RB_DLP_BUF_BYTES], out[RB_DLP_BUF_BYTES];
    uint32_t i;
    for (i = 0u; i < RB_DLP_BUF_BYTES; i++) { src[i] = (uint8_t)(0xa0u + i); }

    rb_dlp_merge(out, src, 2u, 0x0au);
    ck(out[0] == 2u && out[1] == 0u && out[2] == 0u && out[3] == 0u,
       "M2 lanes dword is 2, little-endian");
    ck(out[4] == 0x0au && out[5] == 0u && out[6] == 0u && out[7] == 0u,
       "M2 rate dword is 0x0a at +4");
    ck(memcmp(out + 8, src + 8, 8) == 0, "M1 non-NULL keeps bytes 8..15");

    rb_dlp_merge(out, NULL, 2u, 0x0au);
    ck(out[0] == 2u && out[4] == 0x0au, "M1 NULL: lanes and rate set");
    {
        uint8_t zero[8];
        memset(zero, 0, sizeof(zero));
        ck(memcmp(out + 8, zero, 8) == 0, "M1 NULL zeroes bytes 8..15");
    }
    rb_dlp_merge(out, src, 4u, 0x14u);
    ck(out[0] == 4u && out[4] == 0x14u, "M2 4 lanes, rate 0x14 accepted by the merge");
}

static void case_index(void) {
    uint64_t links[4] = { 0xffffff8000001000ULL, 0xffffff8000002000ULL,
                          0xffffff8000003000ULL, 0xffffff8000004000ULL };
    ck(rb_dlp_find_index(links, 4u, 0xffffff8000003000ULL) == 2u, "I1 found at index 2");
    ck(rb_dlp_find_index(links, 4u, 0xffffff8000009000ULL) == RB_DLP_IDX_NONE,
       "I1 absent gives none");
    ck(rb_dlp_find_index(links, 0u, 0xffffff8000001000ULL) == RB_DLP_IDX_NONE,
       "I1 count 0 gives none");
    ck(rb_dlp_find_index(links, 4u, 0u) == RB_DLP_IDX_NONE, "I1 null link gives none");
    ck(rb_dlp_find_index(NULL, 4u, 0xffffff8000001000ULL) == RB_DLP_IDX_NONE,
       "I1 null array gives none");
    ck(rb_dlp_find_index(links, 4u, 0xffffff8000001000ULL) == 0u, "I1 index zero is found");
}

static void case_defaults(void) {
    ck(rb_dls_lanes_ok(RB_DLP_LANES_DEF) == 1u, "S1 default lanes is a table value");
    ck(rb_dls_rate_ok(RB_DLP_RATE_DEF) == 1u, "S1 default rate is a table value");
    ck(RB_DLP_LANES_DEF == 2u && RB_DLP_RATE_DEF == 0x0au, "S1 default is 2 lanes, 0x0a");
    ck(rb_dlp_rate(0u) == 0x0au, "3bnd-fk without -rbgpudalhbr2 the rate is HBR");
    ck(rb_dlp_rate(1u) == 0x14u, "3bnd-fk -rbgpudalhbr2 asks for HBR2");
    ck(rb_dls_rate_ok(RB_DLP_RATE_HBR2) == 1u, "3bnd-fk HBR2 is a table value");
}

static void case_anchor(void) {
    ck(RB_DLP_SET_DELTA == 0x140900ULL, "A1 SET delta from the anchor is 0x140900");
    ck(RB_DLP_GET_DELTA == 0x140a64ULL, "A1 GET delta from the anchor is 0x140a64");
    ck(RB_DLS_ANCHOR_VA + RB_DLP_SET_DELTA == RB_DLP_SET_VA, "A1 anchor + SET delta is SET");
    ck(RB_DLS_ANCHOR_VA + RB_DLP_GET_DELTA == RB_DLP_GET_VA, "A1 anchor + GET delta is GET");
}

static void case_slots(void) {
    uint32_t n;
    for (n = 0u; n < 64u; n++) {
        ck(rb_dlp_slot(n) < RB_DLP_SLOTS, "SL slot inside the ring");
    }
    ck(rb_dlp_slot(0u) == 0u && rb_dlp_slot(RB_DLP_SLOTS) == 0u, "SL wraps to slot 0");
}

static void case_tables(void) {
    /* The tables are the shape the routes check (rule 41). Each table is exact. */
    uint8_t set[RB_DLP_SET_PROLOGUE_N], get[RB_DLP_GET_PROLOGUE_N];
    memcpy(set, rb_dlp_set_prologue, sizeof(set));
    memcpy(get, rb_dlp_get_prologue, sizeof(get));
    ck(rb_dlp_set_prologue_eq(set) == 1u, "R1 SET table matches itself");
    ck(rb_dlp_get_prologue_eq(get) == 1u, "R1 GET table matches itself");
    set[19] ^= 1u;
    ck(rb_dlp_set_prologue_eq(set) == 0u, "R1 one SET byte changed is refused");
    get[13] ^= 1u;
    ck(rb_dlp_get_prologue_eq(get) == 0u, "R1 one GET byte changed is refused");
    ck(rb_dlp_set_prologue_eq(NULL) == 0u && rb_dlp_get_prologue_eq(NULL) == 0u,
       "R1 NULL refused");
}

static void case_build_re(void) {
    const char *path = "build/re/AMDRadeonX6000Framebuffer";
    FILE *f = fopen(path, "rb");
    uint8_t buf[RB_DLP_SET_PROLOGUE_N];
    if (!f) { printf("dlpref: R1 skipped (%s absent)\n", path); return; }
    if (fseek(f, (long)(RB_DLP_SET_VA - 0xbf54000ULL), SEEK_SET) == 0 &&
        fread(buf, 1, RB_DLP_SET_PROLOGUE_N, f) == RB_DLP_SET_PROLOGUE_N) {
        ck(rb_dlp_set_prologue_eq(buf) == 1u, "R1 25G342 SET bytes match the table");
    } else {
        ck(0, "R1 could not read the SET bytes");
    }
    if (fseek(f, (long)(RB_DLP_GET_VA - 0xbf54000ULL), SEEK_SET) == 0 &&
        fread(buf, 1, RB_DLP_GET_PROLOGUE_N, f) == RB_DLP_GET_PROLOGUE_N) {
        ck(rb_dlp_get_prologue_eq(buf) == 1u, "R1 25G342 GET bytes match the table");
    } else {
        ck(0, "R1 could not read the GET bytes");
    }
    fclose(f);
}

int dlpref_tests(void) {
    fails = 0;
    case_plan();
    case_merge();
    case_index();
    case_defaults();
    case_anchor();
    case_slots();
    case_tables();
    case_build_re();
    if (fails == 0) { printf("dlpref: all guards pass\n"); }
    return fails;
}
