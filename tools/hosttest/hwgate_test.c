/* hwgate_test.c - rb_hwgate.h: the wait ends, and not before MAX. */
#include <stdio.h>
#include "rb_hwgate.h"

static int fails;
static void ok(int cond, const char *what)
{
    if (cond) { printf("ok   %s\n", what); }
    else      { printf("FAIL %s\n", what); fails++; }
}

int hwgate_tests(void)
{
    uint32_t ms = 0, step, polls = 0;
    fails = 0;
    ok(rb_hwgate_step(0) == RB_HWGATE_STEP_MS && rb_hwgate_step(RB_HWGATE_FAST_MS) == RB_HWGATE_SLOW_MS,
       "hwgate polls fast, then slowly");
    while ((step = rb_hwgate_step(ms)) != 0u && polls < 100000u) { ms += step; polls++; }
    ok(ms == RB_HWGATE_MAX_MS && polls < 100000u, "hwgate gives up at exactly the limit");
    ok(rb_hwgate_step(25000) != 0u, "hwgate still waits past the old 20 s");
    ok(RB_HWGATE_MAX_MS < 180000u, "hwgate ends before the sentinel's 180 s");
    return fails;
}
