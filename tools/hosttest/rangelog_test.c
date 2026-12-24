/* rangelog_test.c - 3bnd-eh: the validateTimingRange record (src/common/rb_rangelog.h)
 * and the route's prologue rule. Every guard has a case in which it is the only one
 * failing (rule 48). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_rangelog.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL rangelog: %s\n", what); fails++; }
}

/* A timing prefix with the fields the record reads. */
static void timing_set(uint32_t *t, uint32_t hact, uint32_t vact, uint64_t pclk) {
    memset(t, 0, RB_RANGELOG_TIMING_DW * sizeof(uint32_t));
    t[RB_RANGELOG_OFF_HACT / 4u] = hact;
    t[RB_RANGELOG_OFF_VACT / 4u] = vact;
    t[RB_RANGELOG_OFF_PCLK / 4u] = (uint32_t)pclk;
    t[RB_RANGELOG_OFF_PCLK / 4u + 1u] = (uint32_t)(pclk >> 32);
}

int rangelog_tests(void) {
    int before = fails;
    static rb_rangelog_t g;
    static uint32_t w[RB_RANGELOG_BLOB_DW];
    uint32_t t1080[RB_RANGELOG_TIMING_DW], t720[RB_RANGELOG_TIMING_DW];
    uint32_t tbad[RB_RANGELOG_TIMING_DW];
    uint32_t raw[RB_RANGELOG_RANGE_DW], raw2[RB_RANGELOG_RANGE_DW];
    uint32_t i;
    int ok;

    /* sizes: the blob is what the decoder expects */
    ck(RB_RANGELOG_TIMING_DW == 24u, "layout: timing prefix is 0x60 bytes (24 dwords)");
    ck(RB_RANGELOG_RANGE_DW == 64u, "layout: range prefix is 0x100 bytes (64 dwords)");
    ck(RB_RANGELOG_REC_DW == 99u, "layout: record is 11 + 24 + 64 dwords");
    ck(RB_RANGELOG_BLOB_DW == 8u + 16u * 99u, "layout: blob is header + cap records");

    memset(&g, 0, sizeof g);
    timing_set(t1080, 1920u, 1080u, 148500000ull);
    timing_set(t720, 1280u, 720u, 74250000ull);
    memset(raw, 0x11, sizeof raw);
    memset(raw2, 0x22, sizeof raw2);

    /* 1: a failing 1080p offer is recorded and counted */
    ok = rb_rangelog_offer(&g, 0u, 1u, 100u, t1080, raw);
    ck(ok == 1, "offer: first 1080p offer is recorded");
    ck(g.total == 1u && g.n == 1u, "offer: one record after one offer");
    ck(g.calls_1080 == 1u && g.fail_1080 == 1u, "counters: 1080p call and fail counted");
    ck(g.rec[0].hact == 1920u && g.rec[0].vact == 1080u, "record: active H and V from the timing");
    ck(g.rec[0].pclk == 148500000ull, "record: pixel clock is the 64-bit value at +0x28");
    ck(g.rec[0].ret == 0u && g.rec[0].n3 == 1u, "record: result and third argument kept");
    ck(g.rec[0].range[0] == 0x11111111u && g.rec[0].timing[10] == 148500000u,
       "record: raw range and timing prefixes kept");

    /* 2: the same offer again merges: count 2, no new record */
    ok = rb_rangelog_offer(&g, 0u, 1u, 101u, t1080, raw2);
    ck(ok == 1 && g.n == 1u && g.rec[0].count == 2u, "merge: same key adds to count");
    ck(g.rec[0].seq_first == 1u && g.rec[0].seq_last == 2u, "merge: first and last ordinals");
    ck(g.rec[0].up_first == 100u && g.rec[0].up_last == 101u, "merge: first and last uptime");
    ck(g.rec[0].range[0] == 0x11111111u, "merge: the first offer's raw range is the one kept");
    ck(g.fail_1080 == 2u && g.calls_1080 == 2u, "counters: merged offers still counted");

    /* 3: a passing offer for the same mode is its own record (result is part of the key) */
    rb_rangelog_offer(&g, 1u, 1u, 102u, t1080, raw);
    ck(g.n == 2u && g.rec[1].ret == 1u, "key: a passing offer is a separate record");
    ck(g.fail_1080 == 2u, "counters: a passing 1080p offer is not a failure");

    /* 4: a different third argument is its own record */
    rb_rangelog_offer(&g, 0u, 2u, 103u, t1080, raw);
    ck(g.n == 3u && g.rec[2].n3 == 2u, "key: a different third argument is a separate record");

    /* 5: 720p is recorded but is not a 1080p call */
    rb_rangelog_offer(&g, 1u, 1u, 104u, t720, raw);
    ck(g.n == 4u && g.calls_1080 == 4u, "key: 720p recorded, not counted as 1080p");
    ck(g.total == 5u, "counters: every offer counts toward total");

    /* 6: a timing with a different pclk at the same size is its own record */
    timing_set(tbad, 1920u, 1080u, 138000000ull);
    rb_rangelog_offer(&g, 0u, 1u, 105u, tbad, raw);
    ck(g.n == 5u && g.rec[4].pclk == 138000000ull, "key: pixel clock is part of the key");

    /* 7: capacity: fill to cap, then a new key is dropped but an old key still merges */
    for (i = 0u; i < RB_RANGELOG_CAP; i++) {
        timing_set(tbad, 800u + i, 600u, 40000000ull);
        rb_rangelog_offer(&g, 1u, 1u, 106u + i, tbad, raw);
    }
    ck(g.n == RB_RANGELOG_CAP, "capacity: kept records stop at the cap");
    ck(g.dropped == 5u, "capacity: 16 - 5 kept, so the last 5 of 11 new keys are refused and counted");
    {
        uint32_t d0 = g.dropped;
        timing_set(tbad, 2560u, 1440u, 241500000ull);
        ok = rb_rangelog_offer(&g, 0u, 1u, 200u, tbad, raw);
        ck(ok == 0 && g.dropped == d0 + 1u, "capacity: a new key past the cap is refused and counted");
        ok = rb_rangelog_offer(&g, 1u, 1u, 201u, t720, raw);
        ck(ok == 1 && g.dropped == d0 + 1u, "capacity: an existing key still merges past the cap");
    }

    /* 8: the blob carries the header and the first record */
    rb_rangelog_pack(&g, w);
    ck(w[0] == RB_RANGELOG_VER && w[1] == g.total && w[2] == g.n, "pack: version, total, kept");
    ck(w[4] == g.calls_1080 && w[5] == g.fail_1080, "pack: 1080p calls and fails");
    ck(w[6] == RB_RANGELOG_CAP && w[7] == RB_RANGELOG_REC_DW, "pack: cap and record size");
    ck(w[8] == 1920u && w[9] == 1080u && w[10] == 0u, "pack: record 0 is 1920x1080, result 0");
    ck(w[14] == 2u, "pack: record 0 count is 2");
    ck(w[8 + 11 + 16] == 1920u && w[8 + 11 + 20] == 1080u, "pack: record 0 timing prefix holds H and V at +0x40, +0x50");
    ck(w[8 + 11 + RB_RANGELOG_TIMING_DW] == 0x11111111u, "pack: record 0 range prefix follows timing");

    /* 9: the prologue rule: the entry bytes of validateTimingRange are accepted, a branch is not */
    {
        static const uint8_t good[8] = { 0x55, 0x48, 0x89, 0xe5, 0x83, 0xfa, 0x01, 0x00 };
        uint8_t b[8];
        memcpy(b, good, 8);
        ck(rb_rangelog_prologue_ok(good) == 1, "prologue: 55 48 89 e5 83 (cmpl) is accepted");
        b[4] = 0xe9;
        ck(rb_rangelog_prologue_ok(b) == 0, "prologue: a jmp in the fifth byte is refused (rule 2)");
        b[4] = 0x0f;
        ck(rb_rangelog_prologue_ok(b) == 0, "prologue: a two-byte jcc is refused (rule 2)");
        b[4] = 0x74;
        ck(rb_rangelog_prologue_ok(b) == 0, "prologue: a short jcc is refused (rule 2)");
        b[4] = 0x83;
        b[0] = 0x54;
        ck(rb_rangelog_prologue_ok(b) == 0, "prologue: a wrong first byte is refused");
        ck(rb_rangelog_prologue_ok(0) == 0, "prologue: a null pointer is refused");
    }

    /* 10 (3bnd-ej): the lift. Only a 1920x1080 timing with pclk <= 600 MHz and original 0 becomes 1. */
    {
        uint32_t t_1080_50[RB_RANGELOG_TIMING_DW], t_1200[RB_RANGELOG_TIMING_DW];
        uint32_t t_1080_cap[RB_RANGELOG_TIMING_DW], t_1080_over[RB_RANGELOG_TIMING_DW];
        uint32_t t_1080_198[RB_RANGELOG_TIMING_DW], t_1080_228[RB_RANGELOG_TIMING_DW];
        timing_set(t_1080_50, 1920u, 1080u, 148500000ull);   /* 1080p50 shares the 148.5 MHz clock */
        t_1080_50[0x44 / 4u] = 0x1234u;                       /* a different blank field: not the same timing */
        timing_set(t_1200, 1920u, 1200u, 154000000ull);
        timing_set(t_1080_cap, 1920u, 1080u, RB_RANGELOG_LIFT_PCLK_MAX);
        timing_set(t_1080_over, 1920u, 1080u, RB_RANGELOG_LIFT_PCLK_MAX + 1u);
        timing_set(t_1080_198, 1920u, 1080u, 198500000ull);
        timing_set(t_1080_228, 1920u, 1080u, 228000000ull);

        ck(rb_rangelog_lift(0u, t1080, 0u) == 1u, "lift: 1080p60 at 148.5 MHz, original 0, becomes 1");
        ck(rb_rangelog_lift(0u, t_1080_50, 0u) == 1u, "lift: 1080p50 at 148.5 MHz, original 0, becomes 1");
        ck(rb_rangelog_lift(0u, t_1080_cap, 0u) == 1u, "lift: 1080p at exactly the cap (inclusive) becomes 1");
        ck(rb_rangelog_lift(0u, t_1080_over, 0u) == 0u, "lift: 1080p at cap + 1 Hz is not lifted");
        ck(rb_rangelog_lift(0u, t_1080_198, 0u) == 1u, "lift: 1080p 84.9 Hz at 198.5 MHz becomes 1");
        ck(rb_rangelog_lift(0u, t_1080_228, 0u) == 1u, "lift: 1080p 99.65 Hz at 228 MHz becomes 1");
        ck(RB_RANGELOG_LIFT_PCLK_MAX == 600000000ull, "lift: the cap is 600 MHz");
        ck(rb_rangelog_lift(0u, t720, 0u) == 0u, "lift: 720p at 74.25 MHz, original 0, is not lifted");
        ck(rb_rangelog_lift(0u, t_1200, 0u) == 0u, "lift: 1920x1200 at 154 MHz is not lifted (other size)");
        ck(rb_rangelog_lift(1u, t1080, 0u) == 1u, "lift: a result already 1 stays 1");
        ck(rb_rangelog_lift(1u, t_1080_228, 0u) == 1u, "lift: a result already 1 at 228 MHz stays 1, not cleared");
        ck(rb_rangelog_lift(1u, t720, 0u) == 1u, "lift: a result already 1 at 720p stays 1");
        ck(rb_rangelog_lift(0u, 0, 0u) == 0u, "lift: a null timing is not lifted");
        {
            /* the decision reads the same fields the record does: H, V and pclk at the same offsets */
            uint32_t tx[RB_RANGELOG_TIMING_DW];
            timing_set(tx, 1920u, 1080u, 148500000ull);
            ck(rb_rangelog_pclk(tx) == 148500000ull, "lift: pclk helper reads the 64-bit value at +0x28");
            tx[RB_RANGELOG_OFF_HACT / 4u] = 1280u;
            ck(rb_rangelog_lift(0u, tx, 0u) == 0u, "lift: H is read from +0x40 (1280 is not lifted)");
            tx[RB_RANGELOG_OFF_HACT / 4u] = 1920u;
            tx[RB_RANGELOG_OFF_VACT / 4u] = 720u;
            ck(rb_rangelog_lift(0u, tx, 0u) == 0u, "lift: V is read from +0x50 (720 is not lifted)");
        }
    }

    /* 11 (3bnd-ht): 1440p is lifted only under -rbgpu1440 and only up to the 100 Hz cap */
    {
        uint32_t q60[RB_RANGELOG_TIMING_DW], q100[RB_RANGELOG_TIMING_DW], q120[RB_RANGELOG_TIMING_DW];
        timing_set(q60, 2560u, 1440u, 241500000ull);
        timing_set(q100, 2560u, 1440u, 410700000ull);
        timing_set(q120, 2560u, 1440u, 497750000ull);
        ck(rb_rangelog_lift(0u, q60, 0u) == 0u, "1440 lift: off without -rbgpu1440");
        ck(rb_rangelog_lift(0u, q60, 1u) == 1u && rb_rangelog_lift(0u, q100, 1u) == 1u,
           "1440 lift: 60 Hz and 100 Hz pass when armed");
        ck(rb_rangelog_lift(0u, q120, 1u) == 0u, "1440 lift: 120 Hz stays refused");
    }

    if (fails == before) { printf("rangelog: ok\n"); }
    return fails - before;
}
