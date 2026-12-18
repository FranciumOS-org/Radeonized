/* 3bnd-ac/3bnd-ad: PHY snapshots around the DMCUB transmitter commands
 * (src/common/rb_physnap.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * Break-it copies (one guard removed each) are run by hand and recorded in
 * journal 3bnd-ac and 3bnd-ad.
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

/* The offsets of the extra list, as dpcs_4_2_0_offset.h names them (BASE_IDX 2). */
static const uint32_t x_off[RB_PHYSNAP_X_N] = {
    0x2ae0u, 0x2ae1u,                                   /* CNTL, CLOCK_CNTL */
    0x2af0u, 0x2af1u, 0x2af2u, 0x2af3u, 0x2af4u, 0x2af5u,   /* PHY_CNTL0..5 */
    0x2af7u, 0x2af8u, 0x2af9u, 0x2afau, 0x2afbu, 0x2afcu,   /* PHY_CNTL7..12 */
    0x2afdu, 0x2afeu,                                   /* PHY_CNTL13..14 */
    0x2affu, 0x2b00u, 0x2b01u, 0x2b02u,                /* PHY_FUSE0..3 */
};

/* P1: the table, the two lists, and the guards on each. */
static void case_tables(void) {
    uint32_t i, dw;
    /* Safe list: the addresses are the header offsets plus the segment base. */
    ck(rb_physnap_dw(0) == RB_PHYSNAP_BASE + 0x2af6u, "P1 RDPCSTX2 PHY_CNTL6 = base + 0x2af6");
    ck(rb_physnap_dw(1) == RB_PHYSNAP_BASE + 0x2d73u, "P1 RDPCSPIPE0 PHY_CNTL6 = base + 0x2d73");
    ck(rb_physnap_dw(2) == RB_PHYSNAP_BASE + 0x2e4bu, "P1 RDPCSPIPE1 PHY_CNTL6 = base + 0x2e4b");
    ck(rb_physnap_dw(3) == RB_PHYSNAP_BASE + 0x2872u, "P1 UNIPHYC_CHANNEL_XBAR_CNTL = base + 0x2872");
    ck(rb_physnap_dw(4) == RB_PHYSNAP_BASE + 0x0054u, "P1 PHYCSYMCLK_CLOCK_CNTL = base + 0x0054");
    ck(rb_physnap_dw(5) == 0x00c0u + 0x00a2u, "P1 SYMCLKC_CLOCK_ENABLE = seg1 + 0x00a2");
    ck(rb_physnap_dw(6) == RB_PHYSNAP_BASE + 0x1f06u, "P1 DIO_LINKC_CNTL = base + 0x1f06");
    ck(rb_physnap_dw(7) == RB_PHYSNAP_BASE + 0x22b0u, "P1 DIG2_DIG_BE_CNTL = base + 0x22b0");
    ck(rb_physnap_dw(8) == RB_PHYSNAP_BASE + 0x22b1u, "P1 DIG2_DIG_BE_EN_CNTL = base + 0x22b1");
    /* Extra list: indices 9..28 are the header offsets, in the requested order. */
    for (i = 0u; i < RB_PHYSNAP_X_N; i++)
        ck(rb_physnap_dw(RB_PHYSNAP_SAFE_N + i) == RB_PHYSNAP_BASE + x_off[i],
           "P1 extra entry i is base + its header offset, in order");
    ck(RB_PHYSNAP_N == RB_PHYSNAP_SAFE_N + RB_PHYSNAP_X_N && RB_PHYSNAP_N == 29u,
       "P1 29 registers: 9 safe, 20 extra");
    /* Ordering: the nine safe ones come first, none marked extra. */
    for (i = 0u; i < RB_PHYSNAP_SAFE_N; i++)
        ck(rb_physnap_tbl[i].ext == 0u, "P11 the first nine are the safe list");
    for (i = RB_PHYSNAP_SAFE_N; i < RB_PHYSNAP_N; i++)
        ck(rb_physnap_tbl[i].ext == 1u, "P11 indices 9.. are the extra list");

    /* The safe list passes the DAL's guard (table AND band). */
    for (i = 0u; i < RB_PHYSNAP_SAFE_N; i++)
        ck(rb_physnap_allowed(rb_physnap_dw(i)), "P1 every safe entry passes the guard");
    /* The extra registers are refused by the guard the DAL and the safe path use. */
    for (i = RB_PHYSNAP_SAFE_N; i < RB_PHYSNAP_N; i++)
        ck(!rb_physnap_allowed(rb_physnap_dw(i)), "P1 the extra registers fail the band guard");

    /* Band: 0x5de8..0x624e. The band guard passes exactly the six whitelisted
     * PHY_CNTL6 of rb_dalphy.h (RDPCSTX0..4 and RDPCSPIPE0), and no other address. */
    {
        uint32_t n_pass = 0u;
        for (dw = 0x5de8u; dw <= 0x624eu; dw++) {
            if (rb_physnap_band_ok(dw)) {
                n_pass++;
                ck(dw == 0x5e06u || dw == 0x5edeu || dw == 0x5fb6u || dw == 0x608eu ||
                   dw == 0x6166u || dw == 0x6233u,
                   "P1 the band guard passes only the whitelisted PHY_CNTL6");
            }
        }
        ck(n_pass == 6u, "P1 six in-band addresses pass the band guard");
    }
    ck(!rb_physnap_band_ok(0x5fa0u), "P1 band guard refuses RDPCSTX2_CNTL (0x5fa0)");
    ck(!rb_physnap_band_ok(0x5fbfu), "P1 band guard refuses RDPCSTX2_PHY_FUSE0 (0x5fbf)");
    ck(rb_physnap_band_ok(0x630bu) && rb_physnap_band_ok(0x53c6u),
       "P1 band guard passes registers outside the band");

    /* Never CR_ADDR, CR_DATA, or any other address not listed. */
    ck(!rb_physnap_xallowed(0x5fa4u), "P1 CR_ADDR (0x5fa4) is never read");
    ck(!rb_physnap_xallowed(0x5fa5u), "P1 CR_DATA (0x5fa5) is never read");
    ck(!rb_physnap_xallowed(0x5fa2u) && !rb_physnap_xallowed(0x5fa3u),
       "P1 INTERRUPT_CONTROL and the other RDPCSTX2 neighbours are not listed");
    ck(!rb_physnap_xallowed(0x5fb6u), "P1 PHY_CNTL6 is not in the extra list (it is safe)");
    ck(!rb_physnap_xallowed(0x5fa7u) && !rb_physnap_xallowed(0x5fc3u),
       "P1 addresses either side of the extra range are refused");
    ck(!rb_physnap_xallowed(0x5770u) && !rb_physnap_xallowed(0x5571u) && !rb_physnap_xallowed(0x5671u),
       "P1 DIG2/DIG0/DIG1 BE registers are not extra");
    /* The extra list is only the extra entries, nothing else. */
    for (i = 0u; i < RB_PHYSNAP_SAFE_N; i++)
        ck(!rb_physnap_xallowed(rb_physnap_dw(i)), "P1 the extra list never admits a safe entry");
    for (i = RB_PHYSNAP_SAFE_N; i < RB_PHYSNAP_N; i++)
        ck(rb_physnap_xallowed(rb_physnap_dw(i)), "P1 every extra entry is admitted by exact address");
    /* An unlisted register is refused by both lists. */
    ck(!rb_physnap_allowed(0x5772u) && !rb_physnap_xallowed(0x5772u),
       "P1 an unlisted register is refused by both lists");
}

/* P10: the read rule. -rbgpuphyregs off reads the safe list only; on reads all. */
static void case_read_rule(void) {
    uint32_t i, off = 0u, on = 0u;
    for (i = 0u; i < RB_PHYSNAP_N; i++) {
        if (rb_physnap_read_ok(i, 0u)) off |= 1u << i;
        if (rb_physnap_read_ok(i, 1u)) on |= 1u << i;
    }
    ck(off == RB_PHYSNAP_MASK_SAFE, "P10 without -rbgpuphyregs only the nine safe registers are read");
    ck(on == RB_PHYSNAP_MASK_ALL, "P10 with -rbgpuphyregs all 29 registers are read");
    ck(rb_physnap_read_ok(RB_PHYSNAP_N, 1u) == 0, "P10 an index past the table is not read");
}

/* P2: no passed transmitter, no record. */
static void case_gate(void) {
    rb_physnap_t st;
    memset(&st, 0, sizeof st);
    fill(0x10u);
    rb_physnap_note_a(&st, 0u, 5u, vals_a, RB_PHYSNAP_MASK_ALL);
    ck(st.walks == 0u && st.snaps_a == 0u && st.pending == 0u && st.last_held == 0u,
       "P2 a walk with no passed transmitter is not a snapshot");
    rb_physnap_note_b(&st, 6u, vals_b, RB_PHYSNAP_MASK_ALL);
    ck(st.orphan_b == 1u && st.snaps_b == 0u, "P2 a B with nothing pending is an orphan, not a snap");
}

/* P3: A then B close a record; the values, masks and flags are the ones given. */
static void case_pair(void) {
    rb_physnap_t st;
    uint32_t *r;
    uint32_t i;
    memset(&st, 0, sizeof st);
    fill(0x20u);
    rb_physnap_note_a(&st, 2u, 100u, vals_a, RB_PHYSNAP_MASK_ALL);
    ck(st.walks == 1u && st.snaps_a == 1u && st.pending == 1u, "P3 A is taken and pending");
    ck(rb_physnap_wants_b(&st) == 1, "P3 wants_b while A is pending");
    rb_physnap_note_b(&st, 200u, vals_b, RB_PHYSNAP_MASK_ALL);
    ck(st.snaps_b == 1u && st.pending == 0u && rb_physnap_wants_b(&st) == 0,
       "P3 B closes the pending A");
    r = st.last[0];
    ck(r[0] == 1u && r[1] == 2u && r[2] == 100u && r[3] == 200u,
       "P3 seq, passed count and both timestamps");
    ck(r[4] == 3u, "P3 flags say A and B");
    ck(r[5] == RB_PHYSNAP_MASK_ALL && r[6] == RB_PHYSNAP_MASK_ALL, "P3 the A and B read masks");
    for (i = 0u; i < RB_PHYSNAP_N; i++) {
        ck(r[7u + i] == vals_a[i], "P3 A values stored by register");
        ck(r[7u + RB_PHYSNAP_N + i] == vals_b[i], "P3 B values stored by register");
    }
    ck(st.first[0][4] == 3u && st.first[0][7] == vals_a[0], "P3 the first block has the same record");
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
    ck(r[5] == 0x0fu && r[6] == 0x03u, "P4 the masks are stored in their own words");
    ck(r[7] == vals_a[0] && r[10] == vals_a[3], "P4 registers that were read keep their value");
    ck(r[7u + 4u] == RB_PHYSNAP_UNREAD && r[7u + 8u] == RB_PHYSNAP_UNREAD,
       "P4 a register not read in A is UNREAD");
    ck(r[7u + RB_PHYSNAP_N + 2u] == RB_PHYSNAP_UNREAD, "P4 a register not read in B is UNREAD");
    ck(r[7u + RB_PHYSNAP_N + 0u] == vals_b[0], "P4 a read B value is kept");
}

/* P5: a B with nothing pending is counted, and changes no record. */
static void case_orphan(void) {
    rb_physnap_t st;
    memset(&st, 0, sizeof st);
    fill(0x40u);
    rb_physnap_note_b(&st, 7u, vals_b, RB_PHYSNAP_MASK_ALL);
    rb_physnap_note_b(&st, 8u, vals_b, RB_PHYSNAP_MASK_ALL);
    ck(st.orphan_b == 2u && st.snaps_b == 0u && st.last_held == 0u,
       "P5 two B without an A are two orphans");
}

/* P6: A, A: the first A is superseded (dup) and keeps no B. */
static void case_dup(void) {
    rb_physnap_t st;
    memset(&st, 0, sizeof st);
    fill(0x50u);
    rb_physnap_note_a(&st, 1u, 1u, vals_a, RB_PHYSNAP_MASK_ALL);
    rb_physnap_note_a(&st, 1u, 2u, vals_a, RB_PHYSNAP_MASK_ALL);
    ck(st.dup == 1u, "P6 an A superseded before its B is counted");
    ck(st.last[0][4] == 1u, "P6 the superseded record keeps only its A flag");
    ck(st.pending == 1u && st.snaps_a == 2u, "P6 the new A is the pending one");
    rb_physnap_note_b(&st, 3u, vals_b, RB_PHYSNAP_MASK_ALL);
    ck(st.last[1][4] == 3u && st.snaps_b == 1u, "P6 the second record closes");
}

/* P7: ring wrap. 40 pairs: the last 32 are seq 9..40, the first 32 are seq 1..32. */
static void case_ring(void) {
    rb_physnap_t st;
    uint32_t k, slot;
    memset(&st, 0, sizeof st);
    for (k = 1u; k <= 40u; k++) {
        fill(k * 0x1000u);
        rb_physnap_note_a(&st, 1u, k, vals_a, RB_PHYSNAP_MASK_ALL);
        rb_physnap_note_b(&st, k + 1u, vals_b, RB_PHYSNAP_MASK_ALL);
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
        rb_physnap_note_a(&st, 1u, k, vals_a, RB_PHYSNAP_MASK_ALL);
        rb_physnap_note_b(&st, k, vals_b, RB_PHYSNAP_MASK_ALL);
    }
    rb_physnap_note_a(&st, 1u, 99u, vals_a, RB_PHYSNAP_MASK_ALL);
    ck(st.pend_first == RB_PHYSNAP_CAP, "P8 a record past the first block is not in first");
    rb_physnap_note_b(&st, 100u, vals_b, RB_PHYSNAP_MASK_ALL);
    ck(st.first[RB_PHYSNAP_CAP - 1u][4] == 3u, "P8 the first block keeps its own records");
    ck(st.last[st.pend_last][4] == 3u, "P8 the late record is closed in last");
}

/* P9: the blob. Header (version 2), then the first block, then the last block. */
static void case_pack(void) {
    static uint32_t w[RB_PHYSNAP_DW];
    rb_physnap_t st;
    uint32_t i;
    memset(&st, 0, sizeof st);
    fill(0x70u);
    rb_physnap_note_a(&st, 3u, 11u, vals_a, RB_PHYSNAP_MASK_ALL);
    rb_physnap_note_b(&st, 12u, vals_b, RB_PHYSNAP_MASK_ALL);
    rb_physnap_pack(&st, w);
    ck(w[0] == 1u && w[1] == 1u && w[2] == 1u && w[3] == 0u && w[4] == 0u,
       "P9 header counts");
    ck(w[5] == 1u && w[6] == 1u && w[7] == 1u, "P9 header held and next slot");
    ck(w[8] == RB_PHYSNAP_VER && w[8] == 2u && w[9] == RB_PHYSNAP_N, "P9 header version 2, N");
    ck(w[10] == RB_PHYSNAP_CAP && w[11] == RB_PHYSNAP_REC_DW, "P9 header cap and record size");
    ck(w[RB_PHYSNAP_HDR_DW + 0u] == 1u && w[RB_PHYSNAP_HDR_DW + 1u] == 3u,
       "P9 the first record starts at the header end");
    i = RB_PHYSNAP_HDR_DW + RB_PHYSNAP_CAP * RB_PHYSNAP_REC_DW;
    ck(w[i] == 1u && w[i + 7u] == vals_a[0], "P9 the last block follows the first one");
    ck(RB_PHYSNAP_DW == RB_PHYSNAP_HDR_DW + 2u * RB_PHYSNAP_CAP * RB_PHYSNAP_REC_DW,
       "P9 the blob size");
}

int physnap_tests(void) {
    int before = fails;
    case_tables();
    case_read_rule();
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
