/* 3bnd-ac: PHY snapshots around the DMCUB transmitter commands (src/common/rb_physnap.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * Break-it copies (one guard removed each) are run by hand and recorded in
 * journal 3bnd-ac.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_physnap.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL physnap: %s\n", what); fails++; }
}

static uint32_t vals_a[RB_PHYSNAP_N], vals_b[RB_PHYSNAP_N];

static void fill(uint32_t base) {
    uint32_t i;
    for (i = 0u; i < RB_PHYSNAP_N; i++) {
        vals_a[i] = base + i;
        vals_b[i] = base + 0x100u + i;
    }
}

/* P1: the table, and the allowlist that guards every read. */
static void case_allowlist(void) {
    uint32_t i, dw;
    /* The addresses are the dpcs_4_2_0 / dcn_3_1_2 offsets plus the segment base. */
    ck(rb_physnap_dw(0) == 0x34c0u + 0x2af6u, "P1 RDPCSTX2 PHY_CNTL6 = base + 0x2af6");
    ck(rb_physnap_dw(1) == 0x34c0u + 0x2d73u, "P1 RDPCSPIPE0 PHY_CNTL6 = base + 0x2d73");
    ck(rb_physnap_dw(2) == 0x34c0u + 0x2e4bu, "P1 RDPCSPIPE1 PHY_CNTL6 = base + 0x2e4b");
    ck(rb_physnap_dw(3) == 0x34c0u + 0x2872u, "P1 UNIPHYC_CHANNEL_XBAR_CNTL = base + 0x2872");
    ck(rb_physnap_dw(4) == 0x34c0u + 0x0054u, "P1 PHYCSYMCLK_CLOCK_CNTL = base + 0x0054");
    ck(rb_physnap_dw(5) == 0x00c0u + 0x00a2u, "P1 SYMCLKC_CLOCK_ENABLE = seg1 + 0x00a2");
    ck(rb_physnap_dw(6) == 0x34c0u + 0x1f06u, "P1 DIO_LINKC_CNTL = base + 0x1f06");
    ck(rb_physnap_dw(6) == 0x53c6u, "P1 DIO_LINKC_CNTL is 0x53c6");
    ck(rb_physnap_dw(7) == 0x34c0u + 0x22b0u, "P1 DIG2_DIG_BE_CNTL = base + 0x22b0");
    ck(rb_physnap_dw(8) == 0x34c0u + 0x22b1u, "P1 DIG2_DIG_BE_EN_CNTL = base + 0x22b1");
    for (i = 0u; i < RB_PHYSNAP_N; i++)
        ck(rb_physnap_allowed(rb_physnap_dw(i)), "P1 every table entry passes the guard");
    /* Band: 0x5de8..0x624e. Only the two whitelisted PHY_CNTL6 registers in it
     * are readable: RDPCSTX2 (0x5fb6) and RDPCSPIPE0 (0x6233). */
    for (dw = 0x5de8u; dw <= 0x624eu; dw++) {
        const int want = (dw == 0x5fb6u || dw == 0x6233u);
        if (rb_physnap_allowed(dw) != want)
            ck(0, "P1 in the DPCS band only the two whitelisted PHY_CNTL6 are read");
    }
    /* The band guard on its own: the unverified in-band registers are refused even
     * when a future table edit lists them (B1 and B2 in journal 3bnd-ac). */
    ck(!rb_physnap_band_ok(0x5fa0u), "P1 band guard refuses RDPCSTX2_CNTL (0x5fa0)");
    ck(!rb_physnap_band_ok(0x5fbfu), "P1 band guard refuses RDPCSTX2_PHY_FUSE0 (0x5fbf)");
    ck(rb_physnap_band_ok(0x5fb6u) && rb_physnap_band_ok(0x6233u),
       "P1 band guard passes the two whitelisted PHY_CNTL6");
    ck(rb_physnap_band_ok(0x630bu) && rb_physnap_band_ok(0x53c6u),
       "P1 band guard passes registers outside the band");
    /* The in-band registers the request named, which are not on the whitelist. */
    ck(!rb_physnap_allowed(0x5fa0u), "P1 RDPCSTX2_CNTL (0x5fa0) is refused");
    ck(!rb_physnap_allowed(0x5fa1u), "P1 RDPCSTX2_CLOCK_CNTL (0x5fa1) is refused");
    ck(!rb_physnap_allowed(0x5fb0u), "P1 RDPCSTX2_PHY_CNTL0 (0x5fb0) is refused");
    ck(!rb_physnap_allowed(0x5fbeu), "P1 RDPCSTX2_PHY_CNTL14 (0x5fbe) is refused");
    ck(!rb_physnap_allowed(0x5fc2u), "P1 RDPCSTX2_PHY_FUSE3 (0x5fc2) is refused");
    /* Not in the table and outside the band: refused by the table, not the band. */
    ck(!rb_physnap_allowed(0x5772u), "P1 an unlisted register is refused");
    ck(!rb_physnap_allowed(0x5570u), "P1 DIG0 BE_CNTL is refused (not listed)");
    ck(!rb_physnap_allowed(0x5571u), "P1 DIG0 BE_EN_CNTL is refused (not listed)");
    ck(!rb_physnap_allowed(0x5fb7u), "P1 the unlisted neighbour of PHY_CNTL6 is refused");
}

/* P2: no passed transmitter, no record. */
static void case_gate(void) {
    rb_physnap_t st;
    memset(&st, 0, sizeof st);
    fill(0x10u);
    rb_physnap_note_a(&st, 0u, 5u, vals_a, 0x1ffu);
    ck(st.walks == 0u && st.snaps_a == 0u && st.pending == 0u && st.last_held == 0u,
       "P2 a walk with no passed transmitter is not a snapshot");
    rb_physnap_note_b(&st, 6u, vals_b, 0x1ffu);
    ck(st.orphan_b == 1u && st.snaps_b == 0u, "P2 a B with nothing pending is an orphan, not a snap");
}

/* P3: A then B close a record; the values and the flags are the ones given. */
static void case_pair(void) {
    rb_physnap_t st;
    uint32_t *r;
    uint32_t i;
    memset(&st, 0, sizeof st);
    fill(0x20u);
    rb_physnap_note_a(&st, 2u, 100u, vals_a, 0x1ffu);
    ck(st.walks == 1u && st.snaps_a == 1u && st.pending == 1u, "P3 A is taken and pending");
    ck(rb_physnap_wants_b(&st) == 1, "P3 wants_b while A is pending");
    rb_physnap_note_b(&st, 200u, vals_b, 0x1ffu);
    ck(st.snaps_b == 1u && st.pending == 0u && rb_physnap_wants_b(&st) == 0,
       "P3 B closes the pending A");
    r = st.last[0];
    ck(r[0] == 1u && r[1] == 2u && r[2] == 100u && r[3] == 200u,
       "P3 seq, passed count and both timestamps");
    ck(r[4] == 3u, "P3 flags say A and B");
    ck(r[5] == ((0x1ffu << 16) | 0x1ffu), "P3 read masks for A and B");
    for (i = 0u; i < RB_PHYSNAP_N; i++) {
        ck(r[6u + i] == vals_a[i], "P3 A values stored by register");
        ck(r[6u + RB_PHYSNAP_N + i] == vals_b[i], "P3 B values stored by register");
    }
    ck(st.first[0][4] == 3u && st.first[0][6] == vals_a[0], "P3 the first block has the same record");
}

/* P4: a register not read is UNREAD and its mask bit is clear, never a value. */
static void case_partial_mask(void) {
    rb_physnap_t st;
    uint32_t *r;
    memset(&st, 0, sizeof st);
    fill(0x30u);
    rb_physnap_note_a(&st, 1u, 1u, vals_a, 0x0fu);      /* only registers 0..3 read */
    rb_physnap_note_b(&st, 2u, vals_b, 0x03u);          /* only 0..1 for B */
    r = st.last[0];
    ck(r[6] == vals_a[0] && r[9] == vals_a[3], "P4 registers that were read keep their value");
    ck(r[6u + 4u] == RB_PHYSNAP_UNREAD && r[6u + 8u] == RB_PHYSNAP_UNREAD,
       "P4 a register not read in A is UNREAD");
    ck(r[6u + RB_PHYSNAP_N + 2u] == RB_PHYSNAP_UNREAD, "P4 a register not read in B is UNREAD");
    ck(r[6u + RB_PHYSNAP_N + 0u] == vals_b[0], "P4 a read B value is kept");
}

/* P5: a B with nothing pending is counted, and changes no record. */
static void case_orphan(void) {
    rb_physnap_t st;
    memset(&st, 0, sizeof st);
    fill(0x40u);
    rb_physnap_note_b(&st, 7u, vals_b, 0x1ffu);
    rb_physnap_note_b(&st, 8u, vals_b, 0x1ffu);
    ck(st.orphan_b == 2u && st.snaps_b == 0u && st.last_held == 0u,
       "P5 two B without an A are two orphans");
}

/* P6: A, A: the first A is superseded (dup) and keeps no B. */
static void case_dup(void) {
    rb_physnap_t st;
    memset(&st, 0, sizeof st);
    fill(0x50u);
    rb_physnap_note_a(&st, 1u, 1u, vals_a, 0x1ffu);
    rb_physnap_note_a(&st, 1u, 2u, vals_a, 0x1ffu);
    ck(st.dup == 1u, "P6 an A superseded before its B is counted");
    ck(st.last[0][4] == 1u, "P6 the superseded record keeps only its A flag");
    ck(st.pending == 1u && st.snaps_a == 2u, "P6 the new A is the pending one");
    rb_physnap_note_b(&st, 3u, vals_b, 0x1ffu);
    ck(st.last[1][4] == 3u && st.snaps_b == 1u, "P6 the second record closes");
}

/* P7: ring wrap. 40 pairs: the last 32 are seq 9..40, the first 32 are seq 1..32. */
static void case_ring(void) {
    rb_physnap_t st;
    uint32_t k, slot;
    memset(&st, 0, sizeof st);
    for (k = 1u; k <= 40u; k++) {
        fill(k * 0x1000u);
        rb_physnap_note_a(&st, 1u, k, vals_a, 0x1ffu);
        rb_physnap_note_b(&st, k + 1u, vals_b, 0x1ffu);
    }
    ck(st.walks == 40u && st.snaps_a == 40u && st.snaps_b == 40u, "P7 40 pairs counted");
    ck(st.last_held == RB_PHYSNAP_CAP && st.last_head == 40u % RB_PHYSNAP_CAP,
       "P7 the last ring holds 32 and the next slot is 8");
    ck(st.first_n == RB_PHYSNAP_CAP, "P7 the first block holds its 32");
    for (k = 1u; k <= 32u; k++)
        ck(st.first[k - 1u][0] == k, "P7 the first block is seq 1..32 in order");
    for (k = 9u; k <= 40u; k++) {
        slot = (k - 1u) % RB_PHYSNAP_CAP;
        ck(st.last[slot][0] == k, "P7 the last ring slot for seq k is (k-1) % 32");
    }
}

/* P8: the first block is full: the pending record is in last only. */
static void case_first_full(void) {
    rb_physnap_t st;
    uint32_t k;
    memset(&st, 0, sizeof st);
    fill(0x60u);
    for (k = 1u; k <= RB_PHYSNAP_CAP; k++) {
        rb_physnap_note_a(&st, 1u, k, vals_a, 0x1ffu);
        rb_physnap_note_b(&st, k, vals_b, 0x1ffu);
    }
    rb_physnap_note_a(&st, 1u, 99u, vals_a, 0x1ffu);
    ck(st.pend_first == RB_PHYSNAP_CAP, "P8 a record past the first block is not in first");
    rb_physnap_note_b(&st, 100u, vals_b, 0x1ffu);
    ck(st.first[RB_PHYSNAP_CAP - 1u][4] == 3u, "P8 the first block keeps its own records");
    ck(st.last[st.pend_last][4] == 3u, "P8 the late record is closed in last");
}

/* P9: the blob. Header, then the first block, then the last block. */
static void case_pack(void) {
    static uint32_t w[RB_PHYSNAP_DW];
    rb_physnap_t st;
    uint32_t i;
    memset(&st, 0, sizeof st);
    fill(0x70u);
    rb_physnap_note_a(&st, 3u, 11u, vals_a, 0x1ffu);
    rb_physnap_note_b(&st, 12u, vals_b, 0x1ffu);
    rb_physnap_pack(&st, w);
    ck(w[0] == 1u && w[1] == 1u && w[2] == 1u && w[3] == 0u && w[4] == 0u,
       "P9 header counts");
    ck(w[5] == 1u && w[6] == 1u && w[8] == RB_PHYSNAP_VER && w[9] == RB_PHYSNAP_N,
       "P9 header held, version, N");
    ck(w[10] == RB_PHYSNAP_CAP && w[11] == RB_PHYSNAP_REC_DW, "P9 header cap and record size");
    ck(w[RB_PHYSNAP_HDR_DW + 0u] == 1u && w[RB_PHYSNAP_HDR_DW + 1u] == 3u,
       "P9 the first record starts at the header end");
    i = RB_PHYSNAP_HDR_DW + RB_PHYSNAP_CAP * RB_PHYSNAP_REC_DW;
    ck(w[i] == 1u && w[i + 6u] == vals_a[0], "P9 the last block follows the first one");
    ck(RB_PHYSNAP_DW == RB_PHYSNAP_HDR_DW + 2u * RB_PHYSNAP_CAP * RB_PHYSNAP_REC_DW,
       "P9 the blob size");
}

int physnap_tests(void) {
    int before = fails;
    case_allowlist();
    case_gate();
    case_pair();
    case_partial_mask();
    case_orphan();
    case_dup();
    case_ring();
    case_first_full();
    case_pack();
    printf("physnap: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef PHYSNAP_TEST_MAIN
int main(void) {
    int n = physnap_tests();
    return n != 0;
}
#endif
