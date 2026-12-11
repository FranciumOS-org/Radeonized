/* SPDX-License-Identifier: MIT */
/* 3ext-n: the DCIO / DCCG / PHY-symclk survey's pure logic (src/common/rb_dcio.h).
 *
 * The cases pin three things: the two DMU segments against THIS MACHINE's own
 * captured discovery table (the same pin dpdto_test.c makes), every relative
 * dword and BASE_IDX against dcn_3_1_2_offset.h (3ext-n's script), and every
 * decode against the sh_mask bits. Each guard in the header has a case that
 * fails when it is broken (rule 48). */
#include <stdio.h>
#include <stdint.h>
#include "rb_dcio.h"
#include "rb_discovery.h"

int dcio_tests(const struct rb_disc *real);

int dcio_tests(const struct rb_disc *real)
{
    int bad = 0;
    unsigned r;

#define CHECK(c, msg) do { \
    if (!(c)) { printf("FAIL dcio: %s\n", (msg)); bad++; } \
} while (0)

    /* ---------------------------------------------------- the segments
     * Against the captured table. base[2] is the control: the segment this
     * kext already reads. A missing table is a FAILURE, not a quiet pass. */
    if (!real) {
        printf("FAIL dcio: no real discovery table was passed, so RB_DCIO_SEG1 "
               "could not be pinned - tests/data/rembrandt-680m-*.bin missing\n");
        bad++;
    } else {
        const struct rb_ip *dmu = rb_disc_find(real, RB_HWID_DMU, 0);
        CHECK(dmu != NULL, "the captured table has a DMU IP entry");
        if (dmu) {
            CHECK(dmu->nbase >= 3, "the DMU entry carries base[1] and base[2]");
            CHECK(dmu->base[2] == RB_DCIO_SEG2,
                  "base[2] is 0x34c0 - the control segment");
            CHECK(dmu->base[1] == RB_DCIO_SEG1,
                  "base[1] is 0xc0 - BASE_IDX 1, where the DCCG gates live");
        }
    }
    CHECK(rb_dcio_seg(1) == RB_DCIO_SEG1, "seg(1) is the BASE_IDX 1 segment");
    CHECK(rb_dcio_seg(2) == RB_DCIO_SEG2, "seg(2) is the BASE_IDX 2 segment");
    CHECK(rb_dcio_seg(3) == 0u, "seg(3) refuses: no third segment is read");
    CHECK(rb_dcio_seg(0) == 0u, "seg(0) refuses");

    /* ---------------------------------------- offsets and BASE_IDX, pinned
     * Written from dcn_3_1_2_offset.h (script-verified, 3ext-n):
     *   DCIO_SOFT_RESET 0x289e b2 | DCCG_GATE_DISABLE_CNTL2 0x007c b1
     *   DCCG_GATE_DISABLE_CNTL4 0x0049 b1 | DCCG_PERFMON_CNTL2 0x004e b1
     *   SYMCLK32_SE_CNTL 0x0065 b1 | PHY{A..E}SYMCLK 0x0052..0x0056 b2 */
    {
        static const uint32_t want_rel[RB_DCIO_REG_COUNT] = {
            0x289eu, 0x007cu, 0x0049u, 0x004eu, 0x0065u,
            0x0052u, 0x0053u, 0x0054u, 0x0055u, 0x0056u };
        static const uint32_t want_base[RB_DCIO_REG_COUNT] = {
            2u, 1u, 1u, 1u, 1u, 2u, 2u, 2u, 2u, 2u };
        static const uint32_t want_abs[RB_DCIO_REG_COUNT] = {
            0x5d5eu, 0x013cu, 0x0109u, 0x010eu, 0x0125u,
            0x3512u, 0x3513u, 0x3514u, 0x3515u, 0x3516u };

        for (r = 0; r < RB_DCIO_REG_COUNT; r++) {
            CHECK(rb_dcio_rel_dw(r) == want_rel[r], "relative dword mismatch");
            CHECK(rb_dcio_base_idx(r) == want_base[r], "BASE_IDX mismatch");
            CHECK(rb_dcio_abs_dw(r) == want_abs[r],
                  "absolute dword is not segment + relative");
        }
        CHECK(rb_dcio_rel_dw(RB_DCIO_REG_COUNT) == RB_DCIO_DW_INVALID,
              "an unknown register has no relative dword");
        CHECK(rb_dcio_abs_dw(RB_DCIO_REG_COUNT) == RB_DCIO_DW_INVALID,
              "an unknown register has no absolute dword");
        CHECK(rb_dcio_base_idx(RB_DCIO_REG_COUNT) == 0u,
              "an unknown register names no BASE_IDX");
    }

    /* The F and G symclk controls do not exist in the header, so they are not
     * in the enum. Assert the enum really stops at E. */
    CHECK(RB_DCIO_REG_COUNT == 10u, "ten registers: no PHYF or PHYG symclk");

    /* ---------------------------------------------------- the wedge range
     * The table is clear of 0x2928..0x2d8e (a claim about the table, pinned
     * above). The guard itself is checked on synthetic dwords, because a
     * table that never reaches the range cannot tell whether the range check
     * works. */
    for (r = 0; r < RB_DCIO_REG_COUNT; r++) {
        const uint32_t rel = rb_dcio_rel_dw(r);
        CHECK(rel < RB_DCIO_WEDGE_LO || rel > RB_DCIO_WEDGE_HI,
              "a surveyed register sits in the RDPCS wedge range");
    }
    CHECK(rb_dcio_dw_ok(0x2927u) == 1, "0x2927 is just below the wedge range");
    CHECK(rb_dcio_dw_ok(0x2928u) == 0, "0x2928 is the first wedge dword");
    CHECK(rb_dcio_dw_ok(0x2930u) == 0, "0x2930 (PHY CNTL0) is refused");
    CHECK(rb_dcio_dw_ok(0x2d8eu) == 0, "0x2d8e is the last wedge dword");
    CHECK(rb_dcio_dw_ok(0x2d8fu) == 1, "0x2d8f is just above the wedge range");
    CHECK(rb_dcio_dw_ok(0u) == 0, "relative dword 0 is refused");

    /* ------------------------------------------------- the group bounds
     * Highest absolute dwords: BASE_IDX 1 is 0x13c (GATE2 at 0xc0+0x7c) and
     * BASE_IDX 2 is 0x5d5e (DCIO_SOFT_RESET at 0x34c0+0x289e). The boundary
     * is exact: (max+1)*4 bytes fits, one byte less does not. */
    CHECK(rb_dcio_group_max(1) == 0x013cu, "BASE_IDX 1 group max is 0x13c");
    CHECK(rb_dcio_group_max(2) == 0x5d5eu, "BASE_IDX 2 group max is 0x5d5e");
    CHECK(rb_dcio_group_max(3) == 0u, "no BASE_IDX 3 group exists");
    CHECK(rb_dcio_group_fits(1, 0x13cu * 4u + 4u) == 1,
          "BASE_IDX 1 fits at exactly (max+1)*4 bytes");
    CHECK(rb_dcio_group_fits(1, 0x13cu * 4u + 3u) == 0,
          "BASE_IDX 1 does NOT fit one byte short");
    CHECK(rb_dcio_group_fits(2, 0x5d5eull * 4u + 4u) == 1,
          "BASE_IDX 2 fits at exactly (max+1)*4 bytes");
    CHECK(rb_dcio_group_fits(2, 0x5d5eull * 4u + 3u) == 0,
          "BASE_IDX 2 does NOT fit one byte short");
    CHECK(rb_dcio_group_fits(2, 0u) == 0, "a zero aperture fits nothing");
    CHECK(rb_dcio_group_fits(3, 0xffffffffull) == 0,
          "a group that names no register never fits");

    /* --------------------------------------------- DCIO_SOFT_RESET masks
     * sh_mask: UNIPHYA 0x1, B 0x4, C 0x10, D 0x40, E 0x100, F 0x400, G 0x1000. */
    {
        static const uint32_t want_mask[RB_DCIO_RST_PHY_COUNT] = {
            0x1u, 0x4u, 0x10u, 0x40u, 0x100u, 0x400u, 0x1000u };
        unsigned p;
        for (p = 0; p < RB_DCIO_RST_PHY_COUNT; p++) {
            CHECK(rb_dcio_rst_mask(p) == want_mask[p], "reset mask mismatch");
        }
        CHECK(rb_dcio_rst_mask(RB_DCIO_RST_PHY_COUNT) == 0u,
              "PHY 7 names no reset bit");
    }

    /* ------------------------------------------------ the reset decode
     * Set bit = HELD. Each PHY is tested alone, so a swapped pair cannot pass. */
    CHECK(rb_dcio_rst_held(0x00000010u, 2) == RB_DCIO_RST_HELD,
          "C's bit set reads HELD for C");
    CHECK(rb_dcio_rst_held(0x00000010u, 0) == RB_DCIO_RST_RELEASED,
          "C's bit set does not read HELD for A");
    CHECK(rb_dcio_rst_held(0x00000010u, 3) == RB_DCIO_RST_RELEASED,
          "C's bit set does not read HELD for D");
    CHECK(rb_dcio_rst_held(0x00000400u, 5) == RB_DCIO_RST_HELD,
          "F's bit reads HELD for F");
    CHECK(rb_dcio_rst_held(0x00001000u, 6) == RB_DCIO_RST_HELD,
          "G's bit reads HELD for G");
    CHECK(rb_dcio_rst_held(0x00000000u, 2) == RB_DCIO_RST_RELEASED,
          "an all-clear word reads RELEASED, not REFUSED");
    /* PWRSEQ0 (bit 16) is defined, not reserved: it must read through. */
    CHECK(rb_dcio_rst_held(0x00010000u, 2) == RB_DCIO_RST_RELEASED,
          "a defined PWRSEQ bit is not a reserved-bit refusal");
    CHECK(rb_dcio_rst_held(0xFFFFFFFFu, 2) == RB_DCIO_RST_REFUSED,
          "all-ones is an unreadable aperture, REFUSED for every PHY");
    CHECK(rb_dcio_rst_held(0xFFFFFFFFu, 0) == RB_DCIO_RST_REFUSED,
          "all-ones is REFUSED for A too");
    CHECK(rb_dcio_rst_held(0x00004000u, 2) == RB_DCIO_RST_REFUSED,
          "bit 14 is reserved: a word that sets it is not this register");
    CHECK(rb_dcio_rst_held(0x80000000u, 2) == RB_DCIO_RST_REFUSED,
          "bit 31 is reserved: refused");
    CHECK(rb_dcio_rst_held(0x00000010u, 7) == RB_DCIO_RST_REFUSED,
          "a PHY with no reset bit is REFUSED, not read as released");

    /* ------------------------------------------- the live-panel control
     * 1 only for a sample that ran and a word that is neither 0 nor all-ones. */
    CHECK(rb_dcio_ok(1, 0x00000001u) == 1, "a live PHYA word is OK");
    CHECK(rb_dcio_ok(1, 0x00000000u) == 0, "a zero PHYA word is NOT OK");
    CHECK(rb_dcio_ok(1, 0xFFFFFFFFu) == 0, "an all-ones PHYA word is NOT OK");
    CHECK(rb_dcio_ok(0, 0x00000001u) == 0,
          "a sample that did not run is NOT OK, whatever the word says");

    /* -------------------------------------------------- the sampled bit */
    CHECK(rb_dcio_sampled(0, 0) == 0, "no group read: not sampled");
    CHECK(rb_dcio_sampled(1, 0) == 1, "BASE_IDX 1 alone counts as sampled");
    CHECK(rb_dcio_sampled(0, 1) == 1,
          "BASE_IDX 2 alone counts as sampled (the DIO arm does not need dto)");
    CHECK(rb_dcio_sampled(1, 1) == 1, "both groups: sampled");

#undef CHECK
    if (bad) {
        printf("dcio: %d FAIL\n", bad);
    } else {
        printf("dcio: segments, offsets, wedge refusal, bounds, masks, "
               "reset decode and the OK predicate passed\n");
    }
    return bad;
}
