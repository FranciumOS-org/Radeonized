/* 3bnd-dd: found_framebuffer timing record (src/common/rb_fbadopt.h).
 *
 * Checks the pure logic: the slot cap, the pack and unpack round trip for every field,
 * the pipe-count clamp, the ms field keeping all 32 bits, and that the passed and ret
 * bits do not bleed into the count or the ms.
 *
 * Break-it guards (rule 48): each is a mutated copy of the header, caught by this test
 * (run by the Makefile target that builds hosttest; see journal 3bnd-dd).
 *   F1  cap is off by one (records a fifth call).
 *   F2  count not clamped (a count of 16 spills into the ms bits).
 *   F3  ms truncated to 16 bits.
 *   F4  passed and ret swapped.
 */
#include <stdio.h>
#include <stdint.h>
#include "../../src/common/rb_fbadopt.h"

static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("fbadopt FAIL: %s\n", msg); fails++; } } while (0)

int fbadopt_tests(void) {
    /* cap */
    CHECK(rb_fbadopt_wants(0), "slot 0 records");
    CHECK(rb_fbadopt_wants(RB_FBADOPT_CAP - 1), "last slot records");
    CHECK(!rb_fbadopt_wants(RB_FBADOPT_CAP), "slot at cap does not record");
    CHECK(!rb_fbadopt_wants(RB_FBADOPT_CAP + 1), "slots past cap do not record");

    /* round trip, typical values as measured in boot 738 (ms, count 0, refused) */
    uint64_t v = rb_fbadopt_pack(10236u, 0u, 1, 0);
    CHECK(rb_fbadopt_ms(v) == 10236u, "ms round trip");
    CHECK(rb_fbadopt_cnt(v) == 0u, "count round trip (0)");
    CHECK(rb_fbadopt_passed(v) == 1, "passed round trip");
    CHECK(rb_fbadopt_ret(v) == 0, "ret round trip (false)");

    /* passed and ret each set, count 1 */
    v = rb_fbadopt_pack(1u, 1u, 1, 1);
    CHECK(rb_fbadopt_passed(v) == 1 && rb_fbadopt_ret(v) == 1, "passed and ret both set");
    CHECK(rb_fbadopt_cnt(v) == 1u, "count 1 with both flags");
    CHECK(rb_fbadopt_ms(v) == 1u, "ms 1 with both flags");

    /* refused: not passed, ret forced false */
    v = rb_fbadopt_pack(5u, 3u, 0, 0);
    CHECK(rb_fbadopt_passed(v) == 0, "refused has passed 0");
    CHECK(rb_fbadopt_ret(v) == 0, "refused has ret 0");
    CHECK(rb_fbadopt_cnt(v) == 3u, "refused count kept");

    /* count clamp: 16 would otherwise spill into the ms bits */
    v = rb_fbadopt_pack(7u, 16u, 1, 1);
    CHECK(rb_fbadopt_cnt(v) == RB_FBADOPT_CNT_MAX, "count clamped to 15");
    CHECK(rb_fbadopt_ms(v) == 7u, "clamped count does not touch ms");
    v = rb_fbadopt_pack(7u, 1000u, 0, 0);
    CHECK(rb_fbadopt_cnt(v) == RB_FBADOPT_CNT_MAX, "large count clamped to 15");

    /* ms keeps all 32 bits */
    v = rb_fbadopt_pack(0xffffffffu, 15u, 1, 1);
    CHECK(rb_fbadopt_ms(v) == 0xffffffffu, "ms keeps all 32 bits");
    CHECK(rb_fbadopt_cnt(v) == 15u, "count intact beside max ms");
    CHECK(rb_fbadopt_passed(v) == 1 && rb_fbadopt_ret(v) == 1, "flags intact beside max ms");
    v = rb_fbadopt_pack(0x12345678u, 0u, 0, 0);
    CHECK(rb_fbadopt_ms(v) == 0x12345678u, "ms 0x12345678 keeps every bit");

    /* 3bnd-ff: early framebuffer adoption probe decision logic */
    CHECK(rb_fbadopt_probe_arm(1, 1, 1) == 0, "probe_arm: stock boot disarms");
    CHECK(rb_fbadopt_probe_arm(0, 0, 1) == 0, "probe_arm: no displaypipe disarms");
    CHECK(rb_fbadopt_probe_arm(0, 1, 0) == 0, "probe_arm: no agdcext/pipetry disarms");
    CHECK(rb_fbadopt_probe_arm(0, 1, 1) == 1, "probe_arm: non-stock + displaypipe + agdcext arms");

    struct rb_fbadopt_probe_st ps;
    rb_fbadopt_probe_init(&ps, 0);
    CHECK(ps.armed == 0u && ps.why == RB_FBADOPT_PROBE_DISARMED, "probe_init: disarmed");
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 0u, 1, 1) == 0 && ps.why == RB_FBADOPT_PROBE_DISARMED,
          "probe_decide: disarmed never calls");

    rb_fbadopt_probe_init(&ps, 1);
    CHECK(ps.armed == 1u && ps.done == 0u && ps.calls == 0u && ps.why == RB_FBADOPT_PROBE_NOACCEL,
          "probe_init: armed starts waiting for accel");
    CHECK(rb_fbadopt_probe_decide(&ps, 0, 1, 0u, 1, 1) == 0 && ps.why == RB_FBADOPT_PROBE_NOACCEL,
          "probe_decide: missing accel waits without burning a call");
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 0, 0u, 1, 1) == 0 && ps.why == RB_FBADOPT_PROBE_BADDM,
          "probe_decide: missing displayMachine waits without burning a call");
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 0u, 0, 1) == 0 && ps.why == RB_FBADOPT_PROBE_WAITPAN,
          "probe_decide: missing RBAMDFramebuffer waits (preserves panel index 0)");
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 0u, 1, 0) == 0 && ps.why == RB_FBADOPT_PROBE_WAITEXT,
          "probe_decide: missing external framebuffer waits");
    CHECK(ps.calls == 0u && ps.done == 0u, "probe_decide: waits consume zero calls");

    /* Ready: calls requestProbe(1), readback 6 -> done + OK */
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 0u, 1, 1) == 1, "probe_decide: ready triggers call");
    rb_fbadopt_probe_after(&ps, 0u, 6u);
    CHECK(ps.calls == 1u && ps.fbs == 6u && ps.done == 1u && ps.why == RB_FBADOPT_PROBE_OK,
          "probe_after: >= goal marks done and OK");
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 0u, 1, 1) == 0, "probe_decide: done stops further calls");

    /* Already adopted before our first call -> marks done without calling */
    rb_fbadopt_probe_init(&ps, 1);
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, RB_FBADOPT_PROBE_GOAL, 1, 1) == 0,
          "probe_decide: already >= goal skips call");
    CHECK(ps.done == 1u && ps.calls == 0u && ps.fbs == RB_FBADOPT_PROBE_GOAL &&
          ps.why == RB_FBADOPT_PROBE_OK, "probe_decide: already >= goal marks done/OK");

    /* Partial (1 FB adopted) still calls so externals get adopted */
    rb_fbadopt_probe_init(&ps, 1);
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 1u, 1, 1) == 1,
          "probe_decide: partial count 1 (< goal 2) triggers call");
    rb_fbadopt_probe_after(&ps, 0u, 1u);
    CHECK(ps.done == 0u && ps.calls == 1u && ps.why == RB_FBADOPT_PROBE_CALLED,
          "probe_after: still below goal stays open for retry");

    /* Exhaustion cap */
    rb_fbadopt_probe_init(&ps, 1);
    for (uint32_t i = 0u; i < RB_FBADOPT_PROBE_MAX; i++) {
        CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 0u, 1, 1) == 1, "probe_decide: allows up to MAX");
        rb_fbadopt_probe_after(&ps, 0xe00002f0u, 0u);
    }
    CHECK(ps.calls == RB_FBADOPT_PROBE_MAX && ps.done == 1u && ps.why == RB_FBADOPT_PROBE_EXHAUSTED,
          "probe_after: MAX attempts marks exhausted");
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 0u, 1, 1) == 0, "probe_decide: exhausted stops calls");

    /* Direct calls >= MAX guard inside decide (even if done was 0) */
    rb_fbadopt_probe_init(&ps, 1);
    ps.calls = RB_FBADOPT_PROBE_MAX;
    CHECK(rb_fbadopt_probe_decide(&ps, 1, 1, 0u, 1, 1) == 0 && ps.done == 1u &&
          ps.why == RB_FBADOPT_PROBE_EXHAUSTED, "probe_decide: cap guard stops at MAX");

    if (fails == 0) printf("fbadopt: all checks passed\n");
    return fails;
}
