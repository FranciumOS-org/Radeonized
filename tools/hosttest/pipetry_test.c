/* pipetry_test.c: 3bnd-fe - rbgpu-pipetry one-shot pure logic (src/common/rb_pipetry.h).
 *
 * Each guard has a case where that guard alone decides the outcome so a break
 * flips a failure (rule 48).
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_pipetry.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL pipetry: %s\n", what); fails++; }
}

static void case_decide(void) {
    ck(rb_pipetry_decide(1, 1, 0u) == RB_PIPETRY_STOCK,     "stock overrides consumed+why=0");
    ck(rb_pipetry_decide(1, 0, 2u) == RB_PIPETRY_STOCK,     "stock overrides absent");
    ck(rb_pipetry_decide(0, 1, 0u) == RB_PIPETRY_ON,        "non-stock consumed with why=0 arms");
    ck(rb_pipetry_decide(0, 0, 1u) == RB_PIPETRY_NOOPT,     "os_why=1 -> NOOPT");
    ck(rb_pipetry_decide(0, 0, 2u) == RB_PIPETRY_ABSENT,    "os_why=2 -> ABSENT");
    ck(rb_pipetry_decide(0, 0, 3u) == RB_PIPETRY_ZERO,      "os_why=3 -> ZERO");
    ck(rb_pipetry_decide(0, 0, 4u) == RB_PIPETRY_CLEARFAIL, "os_why=4 -> CLEARFAIL");
    ck(rb_pipetry_decide(0, 0, 0u) == RB_PIPETRY_CLEARFAIL, "consumed=0 with os_why=0 fails closed");
    ck(rb_pipetry_decide(0, 1, 4u) == RB_PIPETRY_CLEARFAIL, "consumed=1 with os_why=4 fails closed");
    ck(rb_pipetry_decide(0, 0, 99u) == RB_PIPETRY_CLEARFAIL, "unknown os_why fails closed");
}

static void case_gates(void) {
    /* agdcext truth table */
    ck(rb_pipetry_agdcext(0, 0) == 0, "agdcext(0,0) = 0");
    ck(rb_pipetry_agdcext(1, 0) == 1, "agdcext(1,0) = 1");
    ck(rb_pipetry_agdcext(0, 1) == 1, "agdcext(0,1) = 1");
    ck(rb_pipetry_agdcext(1, 1) == 1, "agdcext(1,1) = 1");

    /* extflip truth table */
    ck(rb_pipetry_extflip(0, 0) == 0, "extflip(0,0) = 0");
    ck(rb_pipetry_extflip(1, 0) == 1, "extflip(1,0) = 1");
    ck(rb_pipetry_extflip(0, 1) == 1, "extflip(0,1) = 1");
    ck(rb_pipetry_extflip(1, 1) == 1, "extflip(1,1) = 1");

    /* follow truth table: pipetry_on forces follower OFF */
    ck(rb_pipetry_follow(0, 0) == 0, "follow(0,0) = 0");
    ck(rb_pipetry_follow(1, 0) == 1, "follow(1,0) = 1");
    ck(rb_pipetry_follow(0, 1) == 0, "follow(0,1) = 0");
    ck(rb_pipetry_follow(1, 1) == 0, "follow(1,1) = 0 (forced off)");
}

static void case_budget(void) {
    ck(rb_pipetry_note_budget(0u) == 1, "seq 0 allowed");
    ck(rb_pipetry_note_budget(RB_PIPETRY_MAX_NOTES - 1u) == 1, "last seq allowed");
    ck(rb_pipetry_note_budget(RB_PIPETRY_MAX_NOTES) == 0, "MAX_NOTES refused");
    ck(rb_pipetry_note_budget(0xffffffffu) == 0, "max uint32 refused");
}

static void case_format(void) {
    struct rb_pipetry_snap s;
    char buf[300];
    uint32_t len;

    memset(&s, 0, sizeof(s));
    s.seq = 3u;
    s.ms = 6123u;
    s.gate = 155u;
    s.stage = 2u;
    s.step = 9u;
    s.peer_stage = 0x0fu;
    s.agdc_ext_on = 1u;
    s.agdc_count = 6u;
    s.agdc_cap = 4u;
    s.agdc_req = 2u;
    s.ext_armed = 1u;
    s.ext_why = 0u;
    s.ext_routed = 1u;
    s.ext_sig_ok = 1u;
    s.ext_tick = 12u;
    s.ext_calls = 5u;
    s.ext_ready = 2u;
    s.ext_held = 3u;
    s.ext_done = 1u;
    s.ext_vbl = 4u;
    s.ext_panel = 7u;
    s.ext_stall = 0u;
    s.fo_want = 0u;
    s.fo_routed = 0u;
    s.p1_stage = 1u;
    s.hubp1_lo = 0xcae4000u;
    s.fb_probe_calls = 1u;
    s.fb_probe_fbs = 6u;
    s.ext_pres_routed = 1u;
    s.ext_pres_seen = 4u;
    s.ext_pres_deq = 3u;
    s.ext_pres_busy = 0u;

    ck(rb_pipetry_format(NULL, buf, (uint32_t)sizeof(buf)) == 0u, "NULL snap refused");
    ck(rb_pipetry_format(&s, NULL, 64u) == 0u, "NULL buf refused");
    buf[0] = 'X';
    ck(rb_pipetry_format(&s, buf, 1u) == 0u && buf[0] == '\0', "cap=1 refused and cleared");
    buf[0] = 'X';
    ck(rb_pipetry_format(&s, buf, 10u) == 0u && buf[0] == '\0', "cap=10 refused and cleared");

    len = rb_pipetry_format(&s, buf, (uint32_t)sizeof(buf));
    const char *want =
        "n=3 t=6123 g=155 st=2/9/f a=1/6/4/2 e=1/0/1/1 tk=12 c=5 r=2 h=3 d=1 v=4 p=7 sd=0 fo=0/0 p1=1 h1=cae4000 fb=1/6 pr=1/4/3/0";
    ck(len == (uint32_t)strlen(want), "exact formatted length");
    ck(strcmp(buf, want) == 0, "exact formatted string");

    /* Exact boundary: cap == len must fail (no room for NUL); cap == len + 1 must succeed. */
    buf[0] = 'X';
    ck(rb_pipetry_format(&s, buf, len) == 0u && buf[0] == '\0', "cap==len refuses overflow");
    ck(rb_pipetry_format(&s, buf, len + 1u) == len && strcmp(buf, want) == 0,
       "cap==len+1 succeeds exactly");
}

int pipetry_tests(void) {
    const int before = fails;
    case_decide();
    case_gates();
    case_budget();
    case_format();
    if (fails == before) printf("pipetry: ok\n");
    return fails - before;
}
