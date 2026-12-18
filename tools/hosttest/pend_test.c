/* 3bnd-af: the hook-safe staging queue (src/common/rb_pend.h).
 *
 * Guards, each with a case that only passes when that guard is present (rule 48):
 *   G1 a zero-cap queue refuses everything and counts it (never a silent drop)
 *   G2 a full queue refuses the next push and counts it; the held slots survive
 *   G3 pops come back in push order, and an empty pop is -1
 *   G4 the indices wrap: many cycles through a small ring stay in order
 *   G5 the trunc counter is the caller's and is cumulative
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_pend.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL pend: %s\n", what); fails++; }
}

static void case_zero_cap(void) {
    rb_pend_t p;
    rb_pend_init(&p, 0u);
    ck(rb_pend_push(&p) == -1, "G1 zero-cap push refused");
    ck(p.dropped == 1u, "G1 zero-cap push counted as dropped");
    ck(rb_pend_pop(&p) == -1, "G1 zero-cap pop is empty");
}

static void case_full(void) {
    rb_pend_t p;
    rb_pend_init(&p, 3u);
    ck(rb_pend_push(&p) == 0, "G2 first push takes slot 0");
    ck(rb_pend_push(&p) == 1, "G2 second push takes slot 1");
    ck(rb_pend_push(&p) == 2, "G2 third push takes slot 2");
    ck(rb_pend_push(&p) == -1, "G2 fourth push refused when full");
    ck(rb_pend_push(&p) == -1, "G2 fifth push refused when full");
    ck(p.dropped == 2u, "G2 both refusals counted");
    ck(p.count == 3u, "G2 the held entries are still counted");
}

static void case_order(void) {
    rb_pend_t p;
    rb_pend_init(&p, 4u);
    (void)rb_pend_push(&p);
    (void)rb_pend_push(&p);
    ck(rb_pend_pop(&p) == 0, "G3 first pop is the first push");
    ck(rb_pend_pop(&p) == 1, "G3 second pop is the second push");
    ck(rb_pend_pop(&p) == -1, "G3 empty pop is -1");
    ck(p.count == 0u, "G3 count back to zero");
}

static void case_wrap(void) {
    rb_pend_t p;
    uint32_t expect = 0u, next = 0u;
    rb_pend_init(&p, 5u);
    for (uint32_t round = 0; round < 40u; round++) {
        /* Fill three, drain three: the indices go round the 5-slot ring. */
        for (uint32_t k = 0; k < 3u; k++) {
            const int32_t s = rb_pend_push(&p);
            if (s < 0) { ck(0, "G4 push in a non-full ring"); return; }
            if ((uint32_t)s != next) { ck(0, "G4 slot follows the head around the ring"); return; }
            next = (next + 1u) % 5u;
        }
        for (uint32_t k = 0; k < 3u; k++) {
            const int32_t s = rb_pend_pop(&p);
            if (s < 0 || (uint32_t)s != expect) { ck(0, "G4 pop order across wraps"); return; }
            expect = (expect + 1u) % 5u;
        }
    }
    ck(p.count == 0u, "G4 drained after 40 rounds");
    ck(p.dropped == 0u, "G4 nothing dropped in 40 rounds");
}

static void case_trunc(void) {
    rb_pend_t p;
    rb_pend_init(&p, 2u);
    rb_pend_note_trunc(&p);
    rb_pend_note_trunc(&p);
    ck(p.trunc == 2u, "G5 trunc counts each cut");
    rb_pend_init(&p, 2u);
    ck(p.trunc == 0u, "G5 init clears the counters");
}

/* 3bnd-ak: the number table. One slot per key, newest value wins, increments add
 * up, and a flood of other keys cannot evict a held one. */
static void case_numtab_coalesce(void) {
    rb_numslot_t slots[8], o;
    rb_numtab_t t;
    uint32_t i, cur = 0;
    rb_numtab_init(&t, slots, 8u);
    for (i = 1u; i <= 1000u; i++) {
        ck(rb_numtab_put(&t, "dal_writes", i) == 1, "N1 a repeated key is held");
    }
    ck(t.used == 1u, "N1 1000 sets of one key take one slot");
    ck(t.coalesced == 999u, "N1 every set after the first coalesces");
    ck(t.dropped == 0u, "N1 nothing dropped");
    ck(rb_numtab_take(&t, &cur, &o) >= 0 && o.set == 1u && o.val == 1000u && o.delta == 0u,
       "N1 the applied value is the newest");
    ck(rb_numtab_take(&t, &cur, &o) == -1, "N1 one dirty slot, applied once");
    cur = 0;
    ck(rb_numtab_take(&t, &cur, &o) == -1, "N1 a second pass does not apply it again");
}

static void case_numtab_inc(void) {
    rb_numslot_t slots[4], o;
    rb_numtab_t t;
    uint32_t cur = 0;
    rb_numtab_init(&t, slots, 4u);
    (void)rb_numtab_inc(&t, "n");
    (void)rb_numtab_inc(&t, "n");
    (void)rb_numtab_inc(&t, "n");
    ck(rb_numtab_take(&t, &cur, &o) >= 0 && o.set == 0u && o.delta == 3u, "N6 increments add up");
    (void)rb_numtab_inc(&t, "n");
    cur = 0;
    ck(rb_numtab_take(&t, &cur, &o) >= 0 && o.delta == 1u, "N6 a taken delta is not applied twice");
    (void)rb_numtab_put(&t, "n", 10);
    (void)rb_numtab_inc(&t, "n");
    cur = 0;
    ck(rb_numtab_take(&t, &cur, &o) >= 0 && o.set == 1u && o.val == 10u && o.delta == 1u,
       "N6 set then inc keeps both");
    (void)rb_numtab_inc(&t, "n");
    (void)rb_numtab_put(&t, "n", 5);
    cur = 0;
    ck(rb_numtab_take(&t, &cur, &o) >= 0 && o.val == 5u && o.delta == 0u, "N6 a set discards older increments");
}

static void case_numtab_full(void) {
    rb_numslot_t slots[3];
    rb_numtab_t t;
    rb_numtab_init(&t, slots, 3u);
    ck(rb_numtab_put(&t, "a", 1) == 1, "N2 first key held");
    ck(rb_numtab_put(&t, "b", 2) == 1, "N2 second key held");
    ck(rb_numtab_put(&t, "c", 3) == 1, "N2 third key held");
    ck(rb_numtab_put(&t, "d", 4) == 0, "N2 a fourth key is refused when full");
    ck(t.dropped == 1u, "N2 the refusal is counted");
    ck(rb_numtab_put(&t, "b", 9) == 1, "N2 a held key still updates when full");
    ck(t.dropped == 1u && t.coalesced == 1u, "N2 the update coalesces and drops nothing");
}

static void case_numtab_pass_ends(void) {
    rb_numslot_t slots[4], o;
    rb_numtab_t t;
    uint32_t cur = 0, n = 0;
    rb_numtab_init(&t, slots, 4u);
    (void)rb_numtab_put(&t, "x", 1);
    (void)rb_numtab_put(&t, "y", 2);
    while (n < 16u && rb_numtab_take(&t, &cur, &o) >= 0) {
        (void)rb_numtab_put(&t, o.key, 7);      /* a producer that never stops */
        n++;
    }
    ck(n == 2u, "N4 one pass takes each key once even while producers write");
    cur = 0;
    ck(rb_numtab_take(&t, &cur, &o) >= 0 && o.val == 7u, "N4 the later set is there for the next pass");
}

static void case_numtab_zero(void) {
    rb_numslot_t slots[1], o;
    rb_numtab_t t;
    uint32_t cur = 0;
    rb_numtab_init(&t, slots, 0u);
    ck(rb_numtab_put(&t, "z", 1) == 0 && t.dropped == 1u, "N5 a zero-cap table refuses and counts");
    ck(rb_numtab_take(&t, &cur, &o) == -1, "N5 a zero-cap table has nothing to take");
}

/* 3bnd-ak: the reserve. A flooding producer stops short of the queue's end. */
static void case_reserve(void) {
    rb_pend_t p;
    uint32_t i;
    rb_pend_init(&p, 8u);
    for (i = 0; i < 100u; i++) { (void)rb_pend_push_reserve(&p, 3u); }
    ck(p.count == 5u, "R1 the flood leaves the reserved slots free");
    ck(p.dropped == 95u, "R1 the refused pushes are counted");
    ck(rb_pend_push(&p) >= 0, "R1 an unreserved push still fits");
    rb_pend_init(&p, 2u);
    ck(rb_pend_push_reserve(&p, 3u) == -1, "R2 a reserve above the cap refuses, no underflow");
}

/* 3bnd-al: the queued-slot walk used to coalesce strings, across the wrap. */
static void case_at(void) {
    rb_pend_t p;
    rb_pend_init(&p, 4u);
    (void)rb_pend_push(&p); (void)rb_pend_push(&p); (void)rb_pend_push(&p);
    (void)rb_pend_pop(&p);  (void)rb_pend_pop(&p);
    (void)rb_pend_push(&p); (void)rb_pend_push(&p);      /* slots 2, 3, 0 queued */
    ck(p.count == 3u && rb_pend_at(&p, 0u) == 2u && rb_pend_at(&p, 1u) == 3u &&
       rb_pend_at(&p, 2u) == 0u, "A1 the walk is oldest first and wraps");
}

int pend_tests(void) {
    fails = 0;
    case_zero_cap();
    case_full();
    case_order();
    case_wrap();
    case_trunc();
    case_numtab_coalesce();
    case_numtab_inc();
    case_numtab_full();
    case_numtab_pass_ends();
    case_numtab_zero();
    case_reserve();
    case_at();
    if (fails == 0) printf("pend_test: all passed\n");
    return fails;
}
