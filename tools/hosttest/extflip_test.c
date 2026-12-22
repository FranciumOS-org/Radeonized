/* extflip_test.c: 3bnd-dm - -rbgpuextflip pure logic (src/common/rb_extflip.h).
 *
 * Each guard has a case in which that guard alone decides the answer, so a break of
 * that guard flips exactly that case (rule 48). The panel case (fbIdx 0) is the
 * "never alter the panel" check. */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_extflip.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL extflip: %s\n", what); fails++; }
}

static void fresh(struct rb_extflip_st *s) {
    rb_extflip_init(s, RB_EXTFLIP_OK);
    s->routed = 1u;
}

static void case_arm(void) {
    ck(rb_extflip_arm(0, 0, 1, 1) == RB_EXTFLIP_DISARMED, "arm: flag absent disarms");
    ck(rb_extflip_arm(1, 1, 1, 1) == RB_EXTFLIP_DISARMED, "arm: stock boot disarms");
    ck(rb_extflip_arm(1, 0, 0, 1) == RB_EXTFLIP_NOAGDC, "arm: no agdcext refused");
    ck(rb_extflip_arm(1, 0, 1, 0) == RB_EXTFLIP_NOPIPE1, "arm: no pipe1 refused");
    ck(rb_extflip_arm(1, 0, 1, 1) == RB_EXTFLIP_OK, "arm: all present arms");
    struct rb_extflip_st s;
    rb_extflip_init(&s, RB_EXTFLIP_NOPIPE1);
    ck(s.armed == 0u, "init: a refused why leaves the override disarmed");
    rb_extflip_init(&s, RB_EXTFLIP_OK);
    ck(s.armed == 1u && s.why == RB_EXTFLIP_OK, "init: OK arms");
}

static void case_disarmed_is_orig(void) {
    struct rb_extflip_st s;
    rb_extflip_init(&s, RB_EXTFLIP_DISARMED);
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 7u) == 0u, "disarmed: original 0 returned");
    ck(rb_extflip_cmp(&s, 1u, 1u, 1u, 1u, 7u) == 1u, "disarmed: original 1 returned");
    ck(s.calls == 0u && s.held == 0u && s.ready == 0u, "disarmed: no counts, no state");
}

static void case_panel(void) {
    struct rb_extflip_st s;
    fresh(&s);
    ck(rb_extflip_cmp(&s, 0u, RB_EXTFLIP_PANEL, 1u, 1u, 9u) == 0u, "panel: original 0 kept even when current");
    s.tick = 5u;
    ck(rb_extflip_cmp(&s, 0u, RB_EXTFLIP_PANEL, 1u, 1u, 9u) == 0u, "panel: no override after ticks");
    ck(s.pend_valid == 0u && s.ready == 0u && s.calls == 0u, "panel: no pending state, no calls counted");
    ck(s.panel_skip == 2u, "panel: skips counted");
}

static void case_unreadable(void) {
    struct rb_extflip_st s;
    fresh(&s);
    ck(rb_extflip_cmp(&s, 0u, RB_EXTFLIP_FBIX_NONE, 1u, 1u, 9u) == 0u, "unreadable index: original kept");
    ck(s.unreadable == 1u && s.pend_valid == 0u, "unreadable index: counted, no pending");
}

static void case_orig_done(void) {
    struct rb_extflip_st s;
    fresh(&s);
    ck(rb_extflip_cmp(&s, 1u, 1u, 1u, 1u, 3u) == 1u, "orig complete on ext: complete");
    ck(s.done_orig == 1u && s.pend_valid == 0u, "orig complete: counted, pending cleared");
}

static void case_not_current(void) {
    struct rb_extflip_st s;
    fresh(&s);
    ck(rb_extflip_cmp(&s, 0u, 1u, 0u, 1u, 3u) == 0u, "not current: original 0 kept");
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 0u, 3u) == 0u, "no txn ID read: original 0 kept");
    ck(s.not_cur == 2u && s.pend_valid == 0u, "not current: counted, no pending");
}

static void case_hold_then_ready(void) {
    struct rb_extflip_st s;
    fresh(&s);
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 3u) == 0u, "first sight: held, not yet ready");
    ck(s.pend_valid == 1u && s.pend_id == 3u && s.held == 1u, "first sight: pending recorded");
    ck(rb_extflip_tick(&s, 1u, 1u) == 1u, "tick with pending, pipe and cur active: signal the pipe");
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 3u) == 1u, "after HOLD ticks: ready, complete");
    ck(s.ready == 1u && s.pend_valid == 1u, "ready: counted, pending kept until cur_active drops");
    ck(rb_extflip_tick(&s, 1u, 0u) == 0u, "tick after cur_active drops: no signal");
    ck(s.pend_valid == 0u && s.vbl_skip == 1u, "tick after cur_active drops: pending cleared and skip counted");
}

static void case_timeout_race(void) {
    struct rb_extflip_st s;
    uint32_t i;
    fresh(&s);
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 5u) == 0u, "race: first sight held");
    ck(rb_extflip_tick(&s, 1u, 1u) == 1u, "race: tick 1 signals");
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 5u) == 1u && s.ready == 1u, "race: timeout timer sees ready=1");
    ck(rb_extflip_tick(&s, 1u, 1u) == 1u && s.vbl_called == 2u,
       "race: still signals while cur_active remains 1 after ready=1");
    ck(rb_extflip_tick(&s, 1u, 0u) == 0u && s.pend_valid == 0u,
       "race: clears pending once completeTransaction clears cur_active");
    for (i = 0u; i < 200u; i++) rb_extflip_tick(&s, 1u, 0u);
    ck(s.armed == 1u && s.stall_disarm == 0u && s.vbl_called == 2u,
       "race: 200 idle ticks never signal or disarm watchdog");
}

static void case_new_id_restarts(void) {
    struct rb_extflip_st s;
    fresh(&s);
    rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 3u);
    rb_extflip_tick(&s, 1u, 1u);
    rb_extflip_tick(&s, 1u, 1u);
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 4u) == 0u, "new txn ID: age restarts, not ready");
    ck(s.pend_id == 4u, "new txn ID: pending ID updated");
}

static void case_tick_no_pipe(void) {
    struct rb_extflip_st s;
    fresh(&s);
    rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 3u);
    ck(rb_extflip_tick(&s, 0u, 1u) == 0u, "tick without pipe pointer: no call");
    ck(s.vbl_skip == 1u, "tick without pipe pointer: skip counted");
    struct rb_extflip_st idle;
    fresh(&idle);
    ck(rb_extflip_tick(&idle, 1u, 0u) == 0u, "tick with nothing pending: no call");
}

static void case_watchdog(void) {
    struct rb_extflip_st s;
    uint32_t i;
    fresh(&s);
    rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 3u);
    for (i = 0u; i < RB_EXTFLIP_STALL; i++) rb_extflip_tick(&s, 1u, 1u);
    ck(s.armed == 1u, "watchdog: pending age at STALL does not yet disarm");
    rb_extflip_tick(&s, 1u, 1u);
    ck(s.armed == 0u && s.why == RB_EXTFLIP_STALLED, "watchdog: pending past STALL disarms");
    ck(s.stall_disarm == 1u && s.note_due == 1u, "watchdog: counted and note requested");
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 3u) == 0u, "after disarm: the override never answers");
    ck(rb_extflip_cmp(&s, 1u, 1u, 1u, 1u, 3u) == 1u, "after disarm: original answers");
}

static void case_watchdog_clears_on_completion(void) {
    struct rb_extflip_st s;
    uint32_t i;
    fresh(&s);
    rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 3u);
    for (i = 0u; i < 50u; i++) rb_extflip_tick(&s, 1u, 1u);
    ck(rb_extflip_cmp(&s, 1u, 1u, 1u, 1u, 3u) == 1u, "completion by the original");
    for (i = 0u; i < 200u; i++) rb_extflip_tick(&s, 1u, 0u);
    ck(s.armed == 1u && s.stall_disarm == 0u, "watchdog: no pending transaction, no disarm");
}

static void case_dial(void) {
    struct rb_extflip_st s;
    fresh(&s);
    ck(rb_extflip_dial(&s, 0u) == 0u && s.armed == 0u && s.why == RB_EXTFLIP_DIAL_OFF,
       "dial 0: disarms with DIAL_OFF");
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 3u) == 0u && s.calls == 0u, "dial off: override answers nothing");
    ck(rb_extflip_dial(&s, 1u) == 0u && s.armed == 1u, "dial 1: re-arms a routed hook");
    ck(rb_extflip_dial(&s, 2u) == 1u, "dial 2: refused");
    struct rb_extflip_st u;
    rb_extflip_init(&u, RB_EXTFLIP_DIAL_OFF);
    ck(rb_extflip_dial(&u, 1u) == 1u && u.armed == 0u, "dial 1: refused when the hook is not routed");
    struct rb_extflip_st w;
    fresh(&w);
    w.armed = 0u; w.why = RB_EXTFLIP_STALLED;
    ck(rb_extflip_dial(&w, 1u) == 1u && w.armed == 0u, "dial 1: refused after the watchdog disarm");
}

static void case_free_prologue(void) {
    static const uint8_t good[RB_EXTFLIP_FREE_PRO_N] = { 0x55u, 0x48u, 0x89u, 0xe5u, 0x53u };
    static const uint8_t txlog_pro[RB_EXTFLIP_FREE_PRO_N] = { 0x55u, 0x48u, 0x89u, 0xe5u, 0x41u };
    uint32_t i;
    ck(rb_extflip_free_prologue_ok(good, RB_EXTFLIP_FREE_PRO_N) == 1, "free prologue: exact 25G342 bytes pass");
    ck(rb_extflip_free_prologue_ok(good, 8u) == 1, "free prologue: longer buffer passes");
    ck(rb_extflip_free_prologue_ok(NULL, RB_EXTFLIP_FREE_PRO_N) == 0, "free prologue: NULL refused");
    ck(rb_extflip_free_prologue_ok(good, RB_EXTFLIP_FREE_PRO_N - 1u) == 0, "free prologue: short length refused");
    ck(rb_extflip_free_prologue_ok(txlog_pro, RB_EXTFLIP_FREE_PRO_N) == 0, "free prologue: 0x41 txlog prologue refused");
    for (i = 0u; i < RB_EXTFLIP_FREE_PRO_N; i++) {
        uint8_t bad[RB_EXTFLIP_FREE_PRO_N];
        uint32_t j;
        for (j = 0u; j < RB_EXTFLIP_FREE_PRO_N; j++) bad[j] = good[j];
        bad[i] ^= 0x01u;
        ck(rb_extflip_free_prologue_ok(bad, RB_EXTFLIP_FREE_PRO_N) == 0, "free prologue: single byte flip refused");
    }
}

static void case_pres_prologues(void) {
    static const uint8_t good_h[RB_EXTFLIP_PRES_HANDLE_PRO_N] = {
        0x55u, 0x48u, 0x89u, 0xe5u, 0x41u, 0x57u
    };
    static const uint8_t good_d[RB_EXTFLIP_PRES_DEQ_PRO_N] = {
        0x55u, 0x48u, 0x89u, 0xe5u, 0x48u
    };
    uint32_t i;

    ck(rb_extflip_pres_handle_prologue_ok(good_h, RB_EXTFLIP_PRES_HANDLE_PRO_N) == 1,
       "pres handle/lock prologue: exact 25G342 bytes pass");
    ck(rb_extflip_pres_handle_prologue_ok(good_h, 8u) == 1,
       "pres handle/lock prologue: longer buffer passes");
    ck(rb_extflip_pres_handle_prologue_ok(NULL, RB_EXTFLIP_PRES_HANDLE_PRO_N) == 0,
       "pres handle/lock prologue: NULL refused");
    ck(rb_extflip_pres_handle_prologue_ok(good_h, RB_EXTFLIP_PRES_HANDLE_PRO_N - 1u) == 0,
       "pres handle/lock prologue: short length refused");
    for (i = 0u; i < RB_EXTFLIP_PRES_HANDLE_PRO_N; i++) {
        uint8_t bad[RB_EXTFLIP_PRES_HANDLE_PRO_N];
        uint32_t j;
        for (j = 0u; j < RB_EXTFLIP_PRES_HANDLE_PRO_N; j++) bad[j] = good_h[j];
        bad[i] ^= 0x01u;
        ck(rb_extflip_pres_handle_prologue_ok(bad, RB_EXTFLIP_PRES_HANDLE_PRO_N) == 0,
           "pres handle/lock prologue: single byte flip refused");
    }

    ck(rb_extflip_pres_deq_prologue_ok(good_d, RB_EXTFLIP_PRES_DEQ_PRO_N) == 1,
       "pres deq prologue: exact 25G342 bytes pass");
    ck(rb_extflip_pres_deq_prologue_ok(good_d, 8u) == 1,
       "pres deq prologue: longer buffer passes");
    ck(rb_extflip_pres_deq_prologue_ok(NULL, RB_EXTFLIP_PRES_DEQ_PRO_N) == 0,
       "pres deq prologue: NULL refused");
    ck(rb_extflip_pres_deq_prologue_ok(good_d, RB_EXTFLIP_PRES_DEQ_PRO_N - 1u) == 0,
       "pres deq prologue: short length refused");
    for (i = 0u; i < RB_EXTFLIP_PRES_DEQ_PRO_N; i++) {
        uint8_t bad[RB_EXTFLIP_PRES_DEQ_PRO_N];
        uint32_t j;
        for (j = 0u; j < RB_EXTFLIP_PRES_DEQ_PRO_N; j++) bad[j] = good_d[j];
        bad[i] ^= 0x01u;
        ck(rb_extflip_pres_deq_prologue_ok(bad, RB_EXTFLIP_PRES_DEQ_PRO_N) == 0,
           "pres deq prologue: single byte flip refused");
    }
}

static void case_pres_flow(void) {
    struct rb_extflip_st s;

    /* set_pres preserves route state and note ignores non-zero ret / disarmed / unrouted. */
    rb_extflip_init(&s, RB_EXTFLIP_DISARMED);
    ck(s.pres_routed == 0u && s.pres_why == RB_EXTFLIP_PRES_DISARMED, "pres init: disarmed");
    rb_extflip_set_pres(&s, 1u, RB_EXTFLIP_PRES_OK);
    ck(s.pres_routed == 1u && s.pres_why == RB_EXTFLIP_PRES_OK, "pres set_pres: records routed");
    rb_extflip_pres_note(&s, 0u);
    ck(s.pres_seen == 0u && s.pres_pend == 0u, "pres note: disarmed ignored");
    ck(rb_extflip_pres_tick(&s, 1u, 1u) == 0u, "pres tick: disarmed returns 0");

    fresh(&s);
    rb_extflip_pres_note(&s, 0u);
    ck(s.pres_seen == 0u && s.pres_pend == 0u, "pres note: unrouted ignored");
    ck(rb_extflip_pres_tick(&s, 1u, 1u) == 0u, "pres tick: unrouted returns 0");

    rb_extflip_set_pres(&s, 1u, RB_EXTFLIP_PRES_OK);
    rb_extflip_pres_note(&s, 0xe00002d8u);
    ck(s.pres_seen == 0u && s.pres_pend == 0u, "pres note: non-zero ret ignored");

    /* Happy path: handleTransactions -> cmp holds while pres_pend -> tick dequeues -> orig completes. */
    rb_extflip_pres_note(&s, 0u);
    ck(s.pres_seen == 1u && s.pres_pend == 1u, "pres note: success latched");
    ck(rb_extflip_pres_tick(&s, 0u, 1u) == 0u, "pres tick: !pres_ok returns 0");
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 10u) == 0u, "pres cmp: initial check held");
    s.tick = 5u; /* well past RB_EXTFLIP_HOLD */
    ck(rb_extflip_cmp(&s, 0u, 1u, 1u, 1u, 10u) == 0u && s.ready == 0u,
       "pres cmp: refuses override 1 while pres_routed && pres_pend");

    s.tick = 0u;
    ck(rb_extflip_pres_tick(&s, 1u, 1u) == 1u, "pres tick: returns 1 on hold tick when out_nz==1");
    rb_extflip_pres_done(&s, 0u, 0u);
    ck(s.pres_busy == 1u && s.pres_deq == 0u && s.pres_pend == 1u,
       "pres done: lock busy keeps pres_pend and bumps pres_busy");
    ck(rb_extflip_pres_tick(&s, 1u, 1u) == 1u, "pres tick: retries after lock busy");
    rb_extflip_pres_done(&s, 1u, 1u);
    ck(s.pres_deq == 1u && s.pres_pend == 0u, "pres done: dequeued clears pres_pend");
    ck(rb_extflip_cmp(&s, 1u, 1u, 1u, 1u, 10u) == 1u && s.done_orig == 1u,
       "pres cmp: native completion counted in done_orig");

    /* Defensive latch when out_nz==1 without prior pres_note: waits 1 hold tick. */
    fresh(&s);
    rb_extflip_set_pres(&s, 1u, RB_EXTFLIP_PRES_OK);
    ck(rb_extflip_pres_tick(&s, 1u, 1u) == 0u && s.pres_pend == 1u,
       "pres tick: out_nz without pres_pend latches and waits");
    ck(rb_extflip_pres_tick(&s, 1u, 1u) == 1u,
       "pres tick: fires on next tick after defensive latch");
    rb_extflip_pres_done(&s, 1u, 0u);
    ck(s.pres_zero == 1u && s.pres_deq == 0u && s.pres_pend == 0u,
       "pres done: locked with 0xd8==0 clears pres_pend and bumps pres_zero");

    /* out_nz==0 clears stale pres_pend. */
    rb_extflip_pres_note(&s, 0u);
    ck(s.pres_pend == 1u, "pres note: re-latched");
    ck(rb_extflip_pres_tick(&s, 1u, 0u) == 0u && s.pres_pend == 0u && s.pres_zero == 2u,
       "pres tick: out_nz==0 clears stale pres_pend and bumps pres_zero");

    /* Dial 0 clears pres_pend. */
    rb_extflip_pres_note(&s, 0u);
    ck(s.pres_pend == 1u, "pres note: latched before dial 0");
    ck(rb_extflip_dial(&s, 0u) == 0u && s.pres_pend == 0u,
       "dial 0: clears pres_pend");
}

/* 3bnd-fm: scanout pacing gate. */
static void vbl_pace_tests(void)
{
    struct rb_extflip_vbl v;
    rb_extflip_vbl_init(&v, 1u);
    ck(rb_extflip_vbl_period(&v, 0u) == RB_EXTFLIP_TICK_MS, "pace: before any read the period is the old one");
    ck(rb_extflip_vbl_gate(&v, 0u, 1u, 100u, 0u, 1000u) == 0u, "pace: nothing outstanding");
    ck(rb_extflip_vbl_period(&v, 1000u) == RB_EXTFLIP_VBL_IDLE_MS, "pace: idle period");
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 100u, 0u, 1001u) == 0u, "pace: first sight waits");
    ck(rb_extflip_vbl_period(&v, 1001u) == RB_EXTFLIP_VBL_FAST_MS, "pace: fast while waiting");
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 100u, 0u, 1009u) == 0u, "pace: same frame waits");
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 101u, RB_EXTFLIP_FLIP_PENDING, 1010u) == 0u, "pace: pending flip waits");
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 0u, 0u, 1011u) == 0u, "pace: counter 0 is no information");
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 101u, 0u, 1012u) == 1u && v.paced == 1u, "pace: new frame releases");
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 101u, 0u, 1013u) == 1u, "pace: stays released until done");
    rb_extflip_vbl_done(&v);
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 101u, 0u, 1014u) == 0u, "pace: after done the next flip waits");
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 101u, 0u, 1014u + RB_EXTFLIP_VBL_MAX_MS) == 1u && v.timeout == 1u,
       "pace: stopped counter times out");
    rb_extflip_vbl_done(&v);
    ck(rb_extflip_vbl_gate(&v, 0u, 1u, 101u, 0u, 2000u) == 0u &&
       rb_extflip_vbl_period(&v, 2000u) == RB_EXTFLIP_VBL_IDLE_MS, "pace: back to idle");
    ck(rb_extflip_vbl_gate(&v, 1u, 0u, 0u, 0u, 2001u) == 1u && v.unread == 1u &&
       rb_extflip_vbl_period(&v, 2001u) == RB_EXTFLIP_TICK_MS, "pace: unreadable keeps the old behaviour");
    v.on = 0u;
    ck(rb_extflip_vbl_gate(&v, 1u, 1u, 101u, 0u, 2002u) == 1u &&
       rb_extflip_vbl_period(&v, 2002u) == RB_EXTFLIP_TICK_MS, "pace: dial off keeps the old behaviour");
}

int extflip_tests(void) {
    const int before = fails;
    case_arm();
    case_free_prologue();
    case_pres_prologues();
    case_pres_flow();
    case_disarmed_is_orig();
    case_panel();
    case_unreadable();
    case_orig_done();
    case_not_current();
    case_hold_then_ready();
    case_timeout_race();
    case_new_id_restarts();
    case_tick_no_pipe();
    case_watchdog();
    case_watchdog_clears_on_completion();
    case_dial();
    vbl_pace_tests();
    if (fails == before) printf("extflip: ok\n");
    return fails - before;
}
