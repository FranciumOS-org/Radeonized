/* SPDX-License-Identifier: MIT */
/* 3dcn-e: the dcn302 -> dcn312 access policy for Apple's DAL (absolute BAR5
 * dword addresses across segments 0..4).
 */

#include "rb_dcn_addr.h"
#include <stdio.h>

static int fails;
#define A(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int dcn_addr_tests(void);

int dcn_addr_tests(void)
{
    uint32_t out;
    int moved;

    fails = 0;

    /* 1. Both compiled tables are sorted and duplicate-free. */
    A(RB_DCN_REMAP_ABSOLUTE == 1u);
    A(rb_dcn_addr_table_ok() == 1);
    A(rb_dcn_absdeny_ok() == 1);
    A(RB_DCN_REMAP_COUNT == 298u);
    A(RB_DCN_ABSDENY_COUNT == 245u);
    A(RB_DCN_ADDR_BASE_IDX == 2u);

    /* 1b. Sortedness predicates exercised against non-trivial negative fixtures. */
    {
        static const struct rb_dcn_remap good[3] = {
            { 0x10u, 0x20u }, { 0x11u, 0x21u }, { 0x12u, 0x22u }
        };
        static const struct rb_dcn_remap unsorted[3] = {
            { 0x10u, 0x20u }, { 0x12u, 0x22u }, { 0x11u, 0x21u }
        };
        static const struct rb_dcn_remap duped[3] = {
            { 0x10u, 0x20u }, { 0x11u, 0x21u }, { 0x11u, 0x99u }
        };
        static const uint32_t dgood[3] = { 0x10u, 0x20u, 0x30u };
        static const uint32_t dunsorted[3] = { 0x10u, 0x30u, 0x20u };
        static const uint32_t dduped[3] = { 0x10u, 0x20u, 0x20u };

        A(rb_dcn_addr_sorted(good, 3) == 1);
        A(rb_dcn_addr_sorted(unsorted, 3) == 0);
        A(rb_dcn_addr_sorted(duped, 3) == 0);
        A(rb_dcn_addr_sorted(good, 0) == 0);
        A(rb_dcn_addr_sorted(0, 3) == 0);
        A(rb_dcn_addr_sorted(good, 1) == 1);

        A(rb_dcn_absdeny_sorted(dgood, 3) == 1);
        A(rb_dcn_absdeny_sorted(dunsorted, 3) == 0);
        A(rb_dcn_absdeny_sorted(dduped, 3) == 0);
        A(rb_dcn_absdeny_sorted(dgood, 0) == 0);
        A(rb_dcn_absdeny_sorted(0, 3) == 0);
        A(rb_dcn_absdeny_sorted(dgood, 1) == 1);
    }

    /* 2. Hardware anchors: unmoved DCN registers pass untouched. */
    {
        static const uint32_t observed[4] = { 0x5001u, 0x501cu, 0x5448u, 0x3ac7u };
        unsigned i;
        for (i = 0; i < 4; i++) {
            out = 0xdeadu;
            A(rb_dcn_dal_action(observed[i], &out) == RB_DCN_ACT_PASS);
            A(out == observed[i]);
        }
    }

    /* 3. REDIRECT in absolute BAR5 dword space.
     * DOMAIN16_PG_CONFIG is 0x34c0 + 0x0a1 = 0x3561 in dcn302 and 0x3549 in dcn312. */
    out = 0;
    A(rb_dcn_dal_action(0x3561u, &out) == RB_DCN_ACT_REDIRECT);
    A(out == 0x3549u);
    /* DCN_VM_FB_LOCATION_BASE: 0x34c0 + 0x493 = 0x3953 -> 0x34c0 + 0x475 = 0x3935. */
    A(rb_dcn_dal_action(0x3953u, &out) == RB_DCN_ACT_REDIRECT);
    A(out == 0x3935u);

    /* 4. BLOCK: 0x3549 is DOMAIN4_PG_STATUS in dcn302 and DOMAIN16_PG_CONFIG in dcn312. */
    out = 0;
    A(rb_dcn_dal_action(0x3549u, &out) == RB_DCN_ACT_BLOCK);
    A(out == 0x3549u);

    /* 5. DCHUBBUB moves must REDIRECT rather than BLOCK. */
    A(rb_dcn_dal_action(0x394fu, &out) == RB_DCN_ACT_REDIRECT);
    A(out == 0x392fu);          /* DCHUBBUB_SDPIF_CFG0 */
    A(rb_dcn_dal_action(0x3951u, &out) == RB_DCN_ACT_REDIRECT);
    A(out == 0x3933u);          /* DCHUBBUB_FORCE_IO_STATUS_0 */
    A(rb_dcn_dal_action(0x3952u, &out) == RB_DCN_ACT_REDIRECT);
    A(out == 0x3934u);          /* DCHUBBUB_FORCE_IO_STATUS_1 */

    /* 6. Split across the absolute denylist: 172 REDIRECT + 73 BLOCK == 245, 0 PASS. */
    {
        uint32_t i, redirected = 0, blocked = 0;
        for (i = 0; i < (uint32_t)RB_DCN_ABSDENY_COUNT; i++) {
            const uint32_t act = rb_dcn_dal_action(rb_dcn_absdeny[i], &out);
            if (act == RB_DCN_ACT_REDIRECT) { redirected++; }
            else if (act == RB_DCN_ACT_BLOCK) { blocked++; }
            else { A(0); }
        }
        A(redirected == 172u);
        A(blocked == 73u);
        A(redirected + blocked == (uint32_t)RB_DCN_ABSDENY_COUNT);
    }

    /* 7. Every table entry is findable, none maps to itself, and all REDIRECT. */
    {
        uint32_t i;
        for (i = 0; i < (uint32_t)RB_DCN_REMAP_COUNT; i++) {
            moved = -1;
            A(rb_dcn_off_312(rb_dcn_remap_tbl[i].from, &moved)
              == rb_dcn_remap_tbl[i].to);
            A(moved == 1);
            A(rb_dcn_remap_tbl[i].from != rb_dcn_remap_tbl[i].to);
            A(rb_dcn_dal_action(rb_dcn_remap_tbl[i].from, &out)
              == RB_DCN_ACT_REDIRECT);
        }
    }

    /* 8. Boundaries: first and last entries. */
    A(rb_dcn_off_312(rb_dcn_remap_tbl[0].from, &moved)
      == rb_dcn_remap_tbl[0].to);
    A(moved == 1);
    A(rb_dcn_off_312(rb_dcn_remap_tbl[RB_DCN_REMAP_COUNT - 1u].from, &moved)
      == rb_dcn_remap_tbl[RB_DCN_REMAP_COUNT - 1u].to);
    A(moved == 1);

    /* 9. Double-application hazard in absolute space:
     * 0x3d1bu -> 0x3c3fu -> 0x3b63u (0x34c0 + 0x85b -> +0x77f -> +0x6a3). */
    moved = -1;
    A(rb_dcn_off_312(0x5001u, &moved) == 0x5001u);
    A(moved == 0);
    A(rb_dcn_off_312(0x3ac7u, &moved) == 0x3ac7u);
    A(moved == 0);
    A(rb_dcn_off_312(0x3d1bu, 0) == 0x3c3fu);
    A(rb_dcn_off_312(0x3c3fu, 0) == 0x3b63u);
    A(rb_dcn_dal_action(0u, &out) == RB_DCN_ACT_PASS);
    A(rb_dcn_dal_action(0xffffffffu, &out) == RB_DCN_ACT_PASS);

    /* 10. Optional pointers. */
    A(rb_dcn_off_312(0x3561u, 0) == 0x3549u);
    A(rb_dcn_dal_action(0x3561u, 0) == RB_DCN_ACT_REDIRECT);
    A(rb_dcn_dal_action(0x3549u, 0) == RB_DCN_ACT_BLOCK);

    /* 10b. Encoded unit decode/re-encode (dword & byte, misaligned & enc=0). */
    out = 0xdeadu;
    A(rb_dcn_dal_action_enc(0x3561u, RB_DCN_ENC_DWORD, &out)
      == RB_DCN_ACT_REDIRECT);
    A(out == 0x3549u);
    A(rb_dcn_dal_action_enc(0x3561u << 2, RB_DCN_ENC_BYTE, &out)
      == RB_DCN_ACT_REDIRECT);
    A(out == (0x3549u << 2));
    {
        uint32_t i;
        for (i = 0; i < (uint32_t)RB_DCN_REMAP_COUNT; i++) {
            const uint32_t b = rb_dcn_remap_tbl[i].from << 2;
            A(rb_dcn_dal_action_enc(b, RB_DCN_ENC_BYTE, &out)
              == RB_DCN_ACT_REDIRECT);
            A(out == (rb_dcn_remap_tbl[i].to << 2));
            A((out >> 2) == rb_dcn_remap_tbl[i].to);
        }
    }
    {
        uint32_t k;
        for (k = 1u; k <= 3u; k++) {
            const uint32_t b = (0x3561u << 2) | k;
            out = 0xdeadu;
            A(rb_dcn_dal_action_enc(b, RB_DCN_ENC_BYTE, &out)
              == RB_DCN_ACT_UNTRANSLATABLE);
            A(out == b);
        }
    }
    out = 0xdeadu;
    A(rb_dcn_dal_action_enc(0x3561u, RB_DCN_ENC_NONE, &out)
      == RB_DCN_ACT_UNTRANSLATABLE);
    A(out == 0x3561u);
    A(rb_dcn_dal_action_enc(0x3561u, 99u, &out) == RB_DCN_ACT_UNTRANSLATABLE);
    A(rb_dcn_dal_action_enc(0x3549u << 2, RB_DCN_ENC_BYTE, &out)
      == RB_DCN_ACT_BLOCK);
    A(out == (0x3549u << 2));
    A(rb_dcn_dal_action_enc(0x5001u << 2, RB_DCN_ENC_BYTE, &out)
      == RB_DCN_ACT_PASS);
    A(out == (0x5001u << 2));
    A(rb_dcn_dal_action_enc(0x5001u, RB_DCN_ENC_DWORD, 0) == RB_DCN_ACT_PASS);
    A(rb_dcn_dal_action_enc(0xffffffffu, RB_DCN_ENC_DWORD, &out)
      == RB_DCN_ACT_PASS);
    A(out == 0xffffffffu);

    /* 10c. Binary search on rb_dcn_abs_is_denied agrees with linear scan across [0..0xa000]. */
    {
        uint32_t i, off, mismatches = 0, found = 0;
        for (off = 0; off <= 0xa000u; off++) {
            uint32_t ref = 0;
            for (i = 0; i < (uint32_t)RB_DCN_ABSDENY_COUNT; i++) {
                if (rb_dcn_absdeny[i] == off) { ref = 1; break; }
            }
            if ((uint32_t)rb_dcn_off_dangerous(off) != ref) { mismatches++; }
            if (ref) { found++; }
        }
        A(mismatches == 0);
        A(found == (uint32_t)RB_DCN_ABSDENY_COUNT);
        for (i = 0; i < (uint32_t)RB_DCN_ABSDENY_COUNT; i++) {
            const uint32_t d = rb_dcn_absdeny[i];
            A(rb_dcn_off_dangerous(d) == 1);
            if (d > 0u && !rb_dcn_abs_is_denied(d - 1u)) {
                A(rb_dcn_off_dangerous(d - 1u) == 0);
            }
            if (!rb_dcn_abs_is_denied(d + 1u)) {
                A(rb_dcn_off_dangerous(d + 1u) == 0);
            }
        }
        A(rb_dcn_off_dangerous(0u) == rb_dcn_abs_is_denied(0u));
        A(rb_dcn_off_dangerous(0xffffffffu) == 0);
    }

    /* 11. Action codes are distinct. */
    A(RB_DCN_ACT_PASS != RB_DCN_ACT_REDIRECT);
    A(RB_DCN_ACT_PASS != RB_DCN_ACT_BLOCK);
    A(RB_DCN_ACT_REDIRECT != RB_DCN_ACT_BLOCK);
    A(RB_DCN_ACT_UNTRANSLATABLE != RB_DCN_ACT_PASS);
    A(RB_DCN_ACT_UNTRANSLATABLE != RB_DCN_ACT_REDIRECT);
    A(RB_DCN_ACT_UNTRANSLATABLE != RB_DCN_ACT_BLOCK);

    /* 12. At least one `to` is itself a `from` (non-involutive table). */
    {
        uint32_t i, j, both = 0;
        for (i = 0; i < (uint32_t)RB_DCN_REMAP_COUNT; i++) {
            for (j = 0; j < (uint32_t)RB_DCN_REMAP_COUNT; j++) {
                if (rb_dcn_remap_tbl[i].to == rb_dcn_remap_tbl[j].from) {
                    both++;
                    break;
                }
            }
        }
        A(both > 0);
    }

    if (!fails) {
        printf("dcn addr: absolute BAR5 policy, %u redirects and %u blocks "
               "(%u total absdeny, 172/73 split), sortedness and units: passed\n",
               (unsigned)RB_DCN_REMAP_COUNT, 73u, (unsigned)RB_DCN_ABSDENY_COUNT);
    }
    return fails;
}
