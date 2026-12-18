/* 3bi: -rbgpumodeallow, the refusal override (src/common/rb_modeallow.h).
 *
 * Checks the pure decision (only the exact refusal code changes, and only when
 * armed) and the counters (calls, refused, changed, last_ret, the per-value
 * tally with its overflow bucket). The route, the prologue check and the arm
 * guard live in the plugin (journal 3bnd-bi).
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#include "../../src/common/rb_modeallow.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL modeallow: %s\n", what); fails++; }
}

int modeallow_tests(void);

int modeallow_tests(void) {
    rb_modeallow_t *st = (rb_modeallow_t *)calloc(1, sizeof(rb_modeallow_t));
    uint32_t out;
    uint32_t i;
    static const uint32_t vals[] = {
        0xe00002c9u, 0xe00002c7u, 0xe00002bcu, 0xe00002f0u, 0xe00002c2u,
        0xe00002a8u, 0xe00002b1u, 0u, 0xe00002ffu
    };

    if (!st) { printf("FAIL modeallow: allocation\n"); fails++; return 1; }

    /* ---- the decision ---------------------------------------------------------- */
    ck(RB_MODEALLOW_REFUSED == 0xe00002e6u, "refusal code is 0xe00002e6");
    ck(rb_modeallow_result(1, 0xe00002e6u) == 0u, "armed: refusal becomes 0");
    ck(rb_modeallow_result(0, 0xe00002e6u) == 0xe00002e6u, "not armed: refusal passes");
    ck(rb_modeallow_result(1, 0u) == 0u, "armed: 0 stays 0");
    for (i = 0u; i < sizeof(vals) / sizeof(vals[0]); i++) {
        out = rb_modeallow_result(1, vals[i]);
        if (out != vals[i]) { printf("FAIL modeallow: value %#x changed\n", vals[i]); fails++; }
    }
    ck(rb_modeallow_result(1, 0xe00002e5u) == 0xe00002e5u, "a code one below the refusal passes");
    ck(rb_modeallow_result(1, 0xe00002e7u) == 0xe00002e7u, "a code one above the refusal passes");
    ck(rb_modeallow_result(1, 0xe10002e6u) == 0xe10002e6u, "a code differing in one high nibble passes");

    /* ---- counters: a refused call that is changed ------------------------------ */
    rb_modeallow_note(st, 0xe00002e6u, rb_modeallow_result(1, 0xe00002e6u));
    ck(st->calls == 1u && st->refused == 1u && st->changed == 1u, "refused and changed both count");
    ck(st->last_ret == 0xe00002e6u, "last_ret is the original value");
    ck(st->t_n == 1u && st->t_ret[0] == 0xe00002e6u && st->t_cnt[0] == 1u, "tally holds the original");

    /* ---- a call that passes through unchanged ---------------------------------- */
    rb_modeallow_note(st, 0xe00002c9u, rb_modeallow_result(1, 0xe00002c9u));
    ck(st->calls == 2u && st->refused == 1u && st->changed == 1u, "pass-through counts a call only");
    ck(st->last_ret == 0xe00002c9u, "last_ret moves to the newest call");

    /* ---- repeats add to the tally, not to new slots ---------------------------- */
    rb_modeallow_note(st, 0xe00002e6u, rb_modeallow_result(1, 0xe00002e6u));
    ck(st->t_n == 2u && st->t_cnt[0] == 2u, "repeat value adds to its own slot");
    ck(st->refused == 2u && st->changed == 2u, "second refusal counts again");

    /* ---- not armed: nothing is changed, refusals are still counted ------------- */
    {
        rb_modeallow_t *u = (rb_modeallow_t *)calloc(1, sizeof(rb_modeallow_t));
        if (u) {
            rb_modeallow_note(u, 0xe00002e6u, rb_modeallow_result(0, 0xe00002e6u));
            ck(u->refused == 1u && u->changed == 0u, "not armed: refused counted, changed 0");
            free(u);
        }
    }

    /* ---- tally overflow: eight slots, then the other bucket -------------------- */
    for (i = 0u; i < sizeof(vals) / sizeof(vals[0]); i++)
        rb_modeallow_note(st, vals[i], rb_modeallow_result(1, vals[i]));
    ck(st->t_n == RB_MODEALLOW_TALLY, "tally holds at most eight distinct values");
    ck(st->t_other == 2u, "values past the eighth distinct go to t_other (two of nine)");
    ck(st->calls == 2u + 1u + 9u, "every call counts, overflow included");
    ck(st->changed == 2u, "changed only moves on the refusal, not on the pass-through values");

    /* ---- the counters saturate, they do not wrap ------------------------------- */
    st->calls = 0xffffffffu;
    rb_modeallow_note(st, 0xe00002c9u, 0xe00002c9u);
    ck(st->calls == 0xffffffffu, "calls saturates at 0xffffffff");

    free(st);
    if (!fails)
        printf("modeallow: refusal-only override, armed gate, counters, tally and overflow: passed\n");
    return fails ? 1 : 0;
}
