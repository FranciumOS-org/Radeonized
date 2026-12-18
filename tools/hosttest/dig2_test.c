/* 3bnd-r: -rbgpudaldig2, the DIG2 / DP2 write allowlist and its routes
 * (src/common/rb_dalwrite.h, src/common/rb_dig2.h, src/common/rb_dig2_allow.h).
 *
 * Every guard has a case that only passes when that guard is present: a break
 * that removes the guard changes an outcome here (rule 48). The break-it copies
 * are run by hand and recorded in journal 3bnd-r.
 *
 * Addresses are absolute BAR5 dwords (base 0x34c0 + the 3.1.2 offset):
 *   0x574b DIG2_DIG_FE_CNTL          (in the allowlist)
 *   0x57a5 DIG2_FORCE_DIG_DISABLE 3.1.2 (in the allowlist) and
 *          DIG2_DIG_LANE_ENABLE 3.0.2 (absent from 3.1.2, denied by absdeny)
 *   0x57a6 DIG2_FORCE_DIG_DISABLE 3.0.2 -> 0x57a5 (the remap moves it)
 *   0x554b DIG0_DIG_FE_CNTL, 0x55c8 DP0_DP_LINK_CNTL (internal panel, not allowed)
 *   0x5448 DP_AUX2 (AUX2 allowlist, not DIG2)
 *   0x5de8 DPCS wedge band (PHY wall)
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dig2.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dig2: %s\n", what); fails++; }
}

/* ---- table ------------------------------------------------------------- */
static void case_table(void) {
    uint32_t i;
    static const uint32_t unsorted[4] = { 0x574bu, 0x574du, 0x574cu, 0x574eu };
    static const uint32_t dup[3]      = { 0x574bu, 0x574bu, 0x574cu };
    ck(RB_DIG2_ALLOW_COUNT == 130u, "allowlist count is 130 (DIG2 52 + DP2 78)");
    ck(RB_DIG2_CAP >= 1024u, "3bnd-t: drop and pass capacity is at least 1024");
    ck(rb_dig2_allow_tbl[0] == RB_DIG2_ALLOW_LO, "LO is the first entry");
    ck(rb_dig2_allow_tbl[RB_DIG2_ALLOW_COUNT - 1u] == RB_DIG2_ALLOW_HI, "HI is the last entry");
    ck(rb_dig2_allow_sorted(rb_dig2_allow_tbl, RB_DIG2_ALLOW_COUNT) == 1,
       "generated table is sorted and unique");
    ck(rb_dig2_allow_sorted(unsorted, 4u) == 0, "sorted check refuses an unsorted table");
    ck(rb_dig2_allow_sorted(dup, 3u) == 0, "sorted check refuses a duplicate");
    ck(rb_dig2_allow_sorted(NULL, 4u) == 0, "sorted check refuses NULL");
    ck(rb_dig2_allow_sorted(unsorted, 0u) == 0, "sorted check refuses empty");
    /* Every entry is a member, and none is walled: the wall check runs first
     * on the destination, so an allowlisted walled address would never pass. */
    for (i = 0u; i < RB_DIG2_ALLOW_COUNT; i++) {
        ck(rb_dig2_allowed(rb_dig2_allow_tbl[i]) == 1, "every table entry is a member");
        ck(rb_daw_wall_reason(rb_dig2_allow_tbl[i]) == RB_DAW_WALL_NONE,
           "no allowlisted address is walled");
    }
}

/* ---- membership --------------------------------------------------------- */
static void case_membership(void) {
    ck(rb_dig2_allowed(0x574au) == 0, "one below the first DIG2 entry is out");
    ck(rb_dig2_allowed(0x5823u) == 0, "one above the last DP2 entry is out");
    ck(rb_dig2_allowed(0x554bu) == 0, "DIG0_DIG_FE_CNTL is out (internal panel)");
    ck(rb_dig2_allowed(0x55c8u) == 0, "DP0_DP_LINK_CNTL is out (internal panel)");
    ck(rb_dig2_allowed(0x5448u) == 0, "DP_AUX2 is out (AUX2 has its own arm)");
    ck(rb_dig2_allowed(0x5de8u) == 0, "DPCS wedge band is out");
    ck(rb_dig2_allowed(0x574bu) == 1, "DIG2_DIG_FE_CNTL is in");
    ck(rb_dig2_allowed(0x5822u) == 1, "DP2_DP_GSP_EN_DB_STATUS is in");
    ck(rb_dig2_allowed(0x57a5u) == 1, "3.1.2 DIG2_FORCE_DIG_DISABLE is in");
    ck(rb_dig2_allowed(0x57a6u) == 0, "0x57a6 is not a 3.1.2 DIG2 register");
}

/* ---- verdict ------------------------------------------------------------ */
static void case_verdict(void) {
    uint32_t wr = RB_DAW_WALL_NONE;
    ck(rb_daw_dig2_verdict(0x574bu, 0, 0, &wr) == RB_DAW_DEC_DROP,
       "verdict: not allowed is DROP");
    ck(rb_daw_dig2_verdict(0x574bu, 1, 0, &wr) == RB_DAW_DEC_PASS,
       "verdict: allowed, not moved is PASS");
    ck(rb_daw_dig2_verdict(0x574bu, 1, 1, &wr) == RB_DAW_DEC_REDIRECT,
       "verdict: allowed and moved is REDIRECT");
    wr = RB_DAW_WALL_NONE;
    /* Walled AND allowed: the verdict is WALL, never PASS. A break that drops the
     * final-destination wall check turns this into PASS. */
    ck(rb_daw_dig2_verdict(0x5de8u, 1, 0, &wr) == RB_DAW_DEC_WALL,
       "verdict: a walled destination is WALL even when allowed");
    ck(wr == RB_DAW_WALL_PHY, "verdict: wall reason is PHY");
}

/* ---- decisions ---------------------------------------------------------- */
static uint32_t dec(uint32_t arg, uint32_t enc, uint32_t all, uint32_t aux2,
                    uint32_t dmub, uint32_t dig2, uint32_t remap,
                    uint32_t *out, uint32_t *wr) {
    uint32_t o = 0xdeadbeefu, w = 0xdeadbeefu, d;
    d = rb_daw_decide_full(arg, enc, all, aux2, dmub, dig2, remap, &o, &w);
    if (out) { *out = o; }
    if (wr) { *wr = w; }
    return d;
}

static void case_decisions(void) {
    uint32_t out = 0, wr = 0;

    /* Navi21 FORCE_DIG_DISABLE (0x57a6) moved to 0x57a5 by the remap. */
    ck(dec(0x57a6u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 1, &out, &wr) == RB_DAW_DEC_REDIRECT,
       "remap: 0x57a6 with dig2 is REDIRECT");
    ck(out == 0x57a5u, "remap: 0x57a6 lands on 0x57a5");
    ck(dec(0x57a6u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "no remap: 0x57a6 is not allowlisted, DROP");
    ck(out == 0x57a6u, "no remap: 0x57a6 unchanged on DROP");

    /* Navi21 DIG2_DIG_LANE_ENABLE at 0x57a5 has no 3.1.2 home and is denied. It
     * shares an address with an ALLOWED 3.1.2 register, so the answer must come
     * from the block, not the allowlist. */
    ck(dec(0x57a5u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 1, &out, &wr) == RB_DAW_DEC_DROP,
       "remap: denied Navi21 0x57a5 is DROP, not PASS");
    ck(dec(0x57a5u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "no remap: denied 0x57a5 is DROP");

    /* Plain allowed DIG2 write, dword and byte. */
    ck(dec(0x574bu, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_PASS,
       "dword: DIG2_DIG_FE_CNTL PASS");
    ck(out == 0x574bu, "dword: PASS leaves the arg unchanged");
    ck(dec(0x574bu << 2, RB_DCN_ENC_BYTE, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_PASS,
       "byte: DIG2_DIG_FE_CNTL PASS");
    ck(out == (0x574bu << 2), "byte: PASS leaves the arg unchanged");
    ck(dec(0x57a6u << 2, RB_DCN_ENC_BYTE, 0, 0, 0, 1, 1, &out, &wr) == RB_DAW_DEC_REDIRECT,
       "byte: remapped FORCE_DIG_DISABLE is REDIRECT");
    ck(out == (0x57a5u << 2), "byte: REDIRECT rebuilds the byte address");
    ck(dec((0x574bu << 2) | 1u, RB_DCN_ENC_BYTE, 0, 0, 0, 1, 0, &out, &wr)
       == RB_DAW_DEC_UNTRANSLATABLE, "byte: misaligned is UNTRANSLATABLE");
    ck(dec(0x574bu, RB_DCN_ENC_NONE, 0, 0, 0, 1, 0, &out, &wr)
       == RB_DAW_DEC_UNTRANSLATABLE, "undeclared units are UNTRANSLATABLE");

    /* Panel and AUX2 are not DIG2: with only the DIG2 arm they are DROP. */
    ck(dec(0x554bu, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_WALL,
       "DIG0 is the panel WALL under the DIG2 arm");
    ck(wr == RB_DAW_WALL_PANEL, "DIG0 wall reason is PANEL");
    ck(dec(0x55c8u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 1, &out, &wr) == RB_DAW_DEC_WALL,
       "DP0 is the panel WALL under the DIG2 arm, remap on");
    ck(dec(0x5448u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "AUX2 is DROP when only the DIG2 arm is on");

    /* Source walls win over the DIG2 route. 0x5de8 is not allowlisted, so a
     * break that moves the route ahead of the wall check reads DROP. */
    ck(dec(0x5de8u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_WALL,
       "source PHY wall beats the DIG2 route");
    ck(wr == RB_DAW_WALL_PHY, "source PHY wall reason");

    /* The DIG2 arm does not open the DMCUB window for anything but DMCUB_*. */
    ck(dec(0x36a3u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_WALL,
       "DMCUB window stays walled without the DMCUB arm");

    /* The pass_all==0 gating: with AUX2 off, a DIG2 arm must not pass AUX2. */
    ck(dec(0x5448u, RB_DCN_ENC_DWORD, 0, 1, 0, 1, 0, &out, &wr) == RB_DAW_DEC_PASS,
       "AUX2 PASS with the AUX2 arm, DIG2 on");
    ck(dec(0x5448u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "AUX2 DROP without the AUX2 arm, DIG2 on");

    /* The DMCUB-only branch must not swallow the DIG2 arm. */
    ck(dec(0x574bu, RB_DCN_ENC_DWORD, 0, 0, 1, 1, 0, &out, &wr) == RB_DAW_DEC_PASS,
       "DMCUB arm + DIG2 arm: DIG2 write PASS");
    ck(dec(0x574bu, RB_DCN_ENC_DWORD, 0, 0, 1, 0, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "DMCUB arm alone: DIG2 write still DROP");

    /* pass_all on: the existing path. 0x574b is not denied, so PASS either way. */
    ck(dec(0x574bu, RB_DCN_ENC_DWORD, 1, 0, 0, 1, 0, &out, &wr) == RB_DAW_DEC_PASS,
       "pass_all on: unchanged PASS");

    /* Stock zeros: nothing armed is DROP, as before. */
    ck(dec(0x574bu, RB_DCN_ENC_DWORD, 0, 0, 0, 0, 0, &out, &wr) == RB_DAW_DEC_DROP,
       "no arm: DROP");
    /* The old entry points still answer as they did with no DIG2 arm. */
    ck(rb_daw_decide_dmub(0x574bu, RB_DCN_ENC_DWORD, 0, 0, 0, 0, &out, &wr)
       == RB_DAW_DEC_DROP, "decide_dmub with no DIG2 arg: DROP");
    ck(rb_daw_decide(0x5448u, RB_DCN_ENC_DWORD, 0, 1, 0, &out, &wr)
       == RB_DAW_DEC_PASS, "decide (AUX2 arm): unchanged PASS");
}

/* ---- waits -------------------------------------------------------------- */
static void case_waits(void) {
    uint32_t dw = 0xdeadu;
    ck(rb_daw_should_wait_full(0x574bu, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &dw) == 1,
       "wait: allowed DIG2 runs for real");
    ck(dw == 0x574bu, "wait: dword out");
    ck(rb_daw_should_wait_full(0x554bu, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 0, &dw) == 0,
       "wait: DIG0 stays short-circuited");
    ck(rb_daw_should_wait_full((0x574bu << 2), RB_DCN_ENC_BYTE, 0, 0, 0, 1, 0, &dw) == 1,
       "wait: byte DIG2 runs for real");
    ck(dw == 0x574bu, "wait: byte out is the dword");
    ck(rb_daw_should_wait_full((0x574bu << 2) | 1u, RB_DCN_ENC_BYTE, 0, 0, 0, 1, 0, &dw) == 0,
       "wait: misaligned byte short-circuits");
    ck(rb_daw_should_wait_full(0x57a6u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 1, &dw) == 1,
       "wait: remapped FORCE_DIG_DISABLE runs for real");
    ck(rb_daw_should_wait_full(0x57a5u, RB_DCN_ENC_DWORD, 0, 0, 0, 1, 1, &dw) == 0,
       "wait: denied 0x57a5 short-circuits");
    ck(rb_daw_should_wait_full(0x574bu, RB_DCN_ENC_DWORD, 0, 0, 0, 0, 0, &dw) == 0,
       "wait: no DIG2 arm, DIG2 wait short-circuits");
    ck(rb_daw_should_wait_dmub(0x574bu, RB_DCN_ENC_DWORD, 0, 0, 0, 0, &dw) == 0,
       "wait: the old entry point is unchanged");

    ck(rb_daw_need_wait_route_full(0, 0, 0, 0, 1, RB_DCN_ENC_DWORD) == 1,
       "route: DIG2 arm alone needs the route");
    ck(rb_daw_need_wait_route_full(0, 0, 0, 0, 0, RB_DCN_ENC_DWORD) == 0,
       "route: nothing armed, no route");
    ck(rb_daw_need_wait_route_full(0, 0, 0, 0, 1, RB_DCN_ENC_NONE) == 0,
       "route: undeclared units, no route");
    ck(rb_daw_need_wait_route_dmub(0, 0, 0, 0, RB_DCN_ENC_DWORD) == 0,
       "route: old entry point unchanged");
}

/* ---- drop destinations and recording ----------------------------------- */
static void case_dest(void) {
    ck(rb_dig2_dest_dw(0x57a6u, RB_DCN_ENC_DWORD, 1) == 0x57a5u,
       "dest: remapped dword is the target");
    ck(rb_dig2_dest_dw(0x57a6u, RB_DCN_ENC_DWORD, 0) == 0x57a6u,
       "dest: no remap is the source");
    ck(rb_dig2_dest_dw(0x57a6u << 2, RB_DCN_ENC_BYTE, 1) == 0x57a5u,
       "dest: byte remap is the dword target");
    ck(rb_dig2_dest_dw((0x57a6u << 2) | 1u, RB_DCN_ENC_BYTE, 1) == RB_DIG2_NODEST,
       "dest: misaligned byte has no destination");
    ck(rb_dig2_dest_dw(0x57a6u, RB_DCN_ENC_NONE, 1) == RB_DIG2_NODEST,
       "dest: undeclared units have no destination");
}

static void case_record(void) {
    static rb_dig2_t st;
    static uint32_t w[RB_DIG2_PASS_DW];
    static uint32_t wd[RB_DIG2_DROP_DW];
    uint32_t i, pub = 0;

    memset(&st, 0, sizeof st);
    ck(rb_daw_publish_due(1) && rb_daw_publish_due(256) && rb_daw_publish_due(512),
       "publish cadence: 1, 256, 512 are due");
    ck(!rb_daw_publish_due(2) && !rb_daw_publish_due(255), "publish cadence: 2, 255 not due");

    /* Pass log: CAP + 44 writes. CAP held, 44 past the cap, count is CAP + 44.
     * Publish cadence 1, 256, 512, ... up to CAP + 44: 1 + floor((CAP+44)/256). */
    for (i = 0u; i < RB_DIG2_CAP + 44u; i++)
        pub += (uint32_t)rb_dig2_note_pass(&st, 0x574bu + (i & 7u), 0x100u + i, 0x200u + i);
    ck(st.pass_n == RB_DIG2_CAP + 44u, "pass: count is CAP + 44");
    ck(st.pass_rec == RB_DIG2_CAP, "pass: held records are capped at RB_DIG2_CAP");
    ck(pub == 1u + (RB_DIG2_CAP + 44u) / 256u,
       "pass: published at 1 and every 256th, nothing else");
    rb_dig2_pack_pass(&st, w);
    ck(w[0] == RB_DIG2_CAP + 44u && w[1] == RB_DIG2_CAP && w[2] == 44u, "pass blob header");
    ck(w[RB_DIG2_PASS_HDR + 0] == 0x574bu && w[RB_DIG2_PASS_HDR + 1] == 0x100u &&
       w[RB_DIG2_PASS_HDR + 2] == 0x200u, "pass blob record 0 (dest, value, arg)");
    ck(w[RB_DIG2_PASS_HDR + 3u * 255u + 2u] == 0x200u + 255u,
       "pass blob last held record");

    /* Drop log: one address hit three times, then CAP distinct addresses and
     * one more, which must count as over. NODEST is not recorded at all. */
    memset(&st, 0, sizeof st);
    ck(rb_dig2_note_drop(&st, 0x6000u, 1u) == 1, "drop: a new address publishes");
    ck(rb_dig2_note_drop(&st, 0x6000u, 2u) == 0, "drop: a repeat does not publish");
    ck(rb_dig2_note_drop(&st, 0x6000u, 3u) == 0, "drop: a repeat does not publish");
    ck(st.drop_distinct == 1u && st.drop_hits[0] == 3u && st.drop_last[0] == 3u,
       "drop: one address, 3 hits, last value 3");
    ck(rb_dig2_note_drop(&st, RB_DIG2_NODEST, 9u) == 0 && st.drop_n == 3u,
       "drop: NODEST is never recorded");
    for (i = 1u; i < RB_DIG2_CAP; i++)
        (void)rb_dig2_note_drop(&st, 0x6000u + i, i);
    ck(st.drop_distinct == RB_DIG2_CAP, "drop: CAP distinct recorded");
    ck(st.drop_over == 0u, "drop: nothing over at exactly CAP");
    (void)rb_dig2_note_drop(&st, 0x7000u, 7u);
    ck(st.drop_distinct == RB_DIG2_CAP && st.drop_over == 1u,
       "drop: a CAP+1th distinct address is counted over, not recorded");
    (void)rb_dig2_note_drop(&st, 0x6001u, 0x55u);
    ck(st.drop_hits[1] == 2u && st.drop_last[1] == 0x55u,
       "drop: an old address keeps counting past the cap");
    rb_dig2_pack_drop(&st, wd);
    ck(wd[0] == st.drop_n && wd[1] == RB_DIG2_CAP && wd[2] == 1u,
       "drop blob header");
    ck(wd[RB_DIG2_DROP_HDR + 0] == 0x6000u && wd[RB_DIG2_DROP_HDR + 1] == 3u &&
       wd[RB_DIG2_DROP_HDR + 2] == 3u, "drop blob record 0 (dest, hits, last)");
}

int dig2_tests(void) {
    int before = fails;
    case_table();
    case_membership();
    case_verdict();
    case_decisions();
    case_waits();
    case_dest();
    case_record();
    printf("dig2: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef DIG2_TEST_MAIN
int main(void) {
    int n = dig2_tests();
    return n ? 1 : 0;
}
#endif
