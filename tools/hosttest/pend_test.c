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

int pend_tests(void) {
    fails = 0;
    case_zero_cap();
    case_full();
    case_order();
    case_wrap();
    case_trunc();
    if (fails == 0) printf("pend_test: all passed\n");
    return fails;
}
