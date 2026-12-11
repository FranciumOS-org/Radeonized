/* 3dmc-c: the DMCUB_SCRATCH survey's pure logic (src/common/rb_dmubscr.h).
 *
 * Each case pins a value the survey can actually publish, or an answer the
 * judgement must refuse. A break-it sweep removes one guard at a time in the
 * header and requires a FAIL for each (rule 48).
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_dmubscr.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dmubscr: %s\n", what); fails++; }
}

int dmubscr_tests(void);

int dmubscr_tests(void) {
    unsigned i;
    fails = 0;

    /* ---- the offsets: each named register is 0x01e3 + n, and no more ---- */
    ck(RB_DMUB_DW_SCRATCH0  == 0x01e3u, "SCRATCH0 is 0x01e3");
    ck(RB_DMUB_DW_SCRATCH1  == 0x01e4u, "SCRATCH1 is 0x01e4");
    ck(RB_DMUB_DW_SCRATCH2  == 0x01e5u, "SCRATCH2 is 0x01e5");
    ck(RB_DMUB_DW_SCRATCH3  == 0x01e6u, "SCRATCH3 is 0x01e6");
    ck(RB_DMUB_DW_SCRATCH4  == 0x01e7u, "SCRATCH4 is 0x01e7");
    ck(RB_DMUB_DW_SCRATCH5  == 0x01e8u, "SCRATCH5 is 0x01e8");
    ck(RB_DMUB_DW_SCRATCH6  == 0x01e9u, "SCRATCH6 is 0x01e9");
    ck(RB_DMUB_DW_SCRATCH7  == 0x01eau, "SCRATCH7 is 0x01ea");
    ck(RB_DMUB_DW_SCRATCH8  == 0x01ebu, "SCRATCH8 is 0x01eb");
    ck(RB_DMUB_DW_SCRATCH9  == 0x01ecu, "SCRATCH9 is 0x01ec");
    ck(RB_DMUB_DW_SCRATCH10 == 0x01edu, "SCRATCH10 is 0x01ed");
    ck(RB_DMUB_DW_SCRATCH11 == 0x01eeu, "SCRATCH11 is 0x01ee");
    ck(RB_DMUB_DW_SCRATCH12 == 0x01efu, "SCRATCH12 is 0x01ef");
    ck(RB_DMUB_DW_SCRATCH13 == 0x01f0u, "SCRATCH13 is 0x01f0");
    ck(RB_DMUB_DW_SCRATCH14 == 0x01f1u, "SCRATCH14 is 0x01f1");
    ck(RB_DMUB_DW_SCRATCH15 == 0x01f2u, "SCRATCH15 is 0x01f2");

    ck(RB_DMUBSCR_COUNT == 16u, "survey is SCRATCH0..15, no SCRATCH16 exists");

    /* ---- the index gate and the accessor -------------------------------- */
    ck(rb_dmubscr_index_ok(0u),  "index 0 is in range");
    ck(rb_dmubscr_index_ok(15u), "index 15 is in range");
    ck(!rb_dmubscr_index_ok(16u), "index 16 is refused (no SCRATCH16)");
    ck(!rb_dmubscr_index_ok(0xffffffffu), "a wrapped index is refused");

    for (i = 0; i < RB_DMUBSCR_COUNT; i++) {
        ck(rb_dmubscr_dw(i) == 0x01e3u + i, "dw(i) is 0x01e3 + i for every i");
    }
    ck(rb_dmubscr_dw(7u)  == 0x01eau, "dw(7) is SCRATCH7");
    ck(rb_dmubscr_dw(14u) == 0x01f1u, "dw(14) is SCRATCH14");
    ck(rb_dmubscr_dw(16u) == 0u, "dw(16) is refused as 0, never a real offset");

    /* ---- the OK predicate on SCRATCH7 ---------------------------------- */
    ck(rb_dmubscr_ok(RB_DMUBSCR_KNOWN_S7) == 1, "the known word 0x04001547 is OK");
    ck(rb_dmubscr_ok(0x00000001u) == 1,         "a small non-zero word is OK");
    ck(rb_dmubscr_ok(0x80000000u) == 1,         "a high-bit word is OK");
    ck(rb_dmubscr_ok(0u) == 0,                  "a cleared word is not data");
    ck(rb_dmubscr_ok(RB_DMUBSCR_ALL_ONES) == 0, "an all-ones word is an unreadable aperture");
    ck(rb_dmubscr_ok(0xfffffffeu) == 1,         "one below all-ones is OK");

    /* ---- the publish gate: an unsampled pass is never data (rule 14) --- */
    ck(rb_dmubscr_publish_ok(0, RB_DMUBSCR_KNOWN_S7) == 0,
       "an unsampled pass publishes 0 even with the known word in the buffer");
    ck(rb_dmubscr_publish_ok(0, 0u) == 0, "an unsampled pass publishes 0 on zero");
    ck(rb_dmubscr_publish_ok(1, RB_DMUBSCR_KNOWN_S7) == 1,
       "a sampled pass with the known word publishes 1");
    ck(rb_dmubscr_publish_ok(1, 0u) == 0, "a sampled pass with zero publishes 0");
    ck(rb_dmubscr_publish_ok(1, RB_DMUBSCR_ALL_ONES) == 0,
       "a sampled pass with all-ones publishes 0");

    if (fails == 0) { printf("dmubscr: ok\n"); }
    return fails;
}
