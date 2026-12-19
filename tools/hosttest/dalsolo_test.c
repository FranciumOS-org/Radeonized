/* dalsolo_test.c: 3bnd-cw - the -rbgpudalsolo decision logic (src/common/rb_dalsolo.h).
 *
 * Every refusal code has a case in which THAT guard is the only one failing, so a
 * break of that guard flips exactly that case (rule 48). The precedence cases show
 * the order. The return constant is checked against the disassembly of 25G342. */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_dalsolo.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dalsolo: %s\n", what); fails++; }
}

/* A fully-good input for index 0; each case flips one argument. */
static uint32_t pre_good(void) {
    return rb_dalsolo_pre(1, RB_DALSOLO_IDX0, 1, 1, 1, 1);
}

static void case_good(void) {
    ck(pre_good() == RB_DALSOLO_OK, "all gates open on index 0 skips");
    ck(rb_dalsolo_skips(pre_good()) == 1, "OK code means skip");
}

static void case_guard_self(void) {
    ck(rb_dalsolo_pre(0, RB_DALSOLO_IDX0, 1, 1, 1, 1) == RB_DALSOLO_W_SELF,
       "guard self: unusable framebuffer pointer refuses");
}

static void case_guard_idx(void) {
    ck(rb_dalsolo_pre(1, 1u, 1, 1, 1, 1) == RB_DALSOLO_W_NOT_IDX0,
       "guard idx: index 1 is never skipped");
    ck(rb_dalsolo_pre(1, 4u, 1, 1, 1, 1) == RB_DALSOLO_W_NOT_IDX0,
       "guard idx: index 4 is never skipped");
    ck(rb_dalsolo_pre(1, 0xffu, 1, 1, 1, 1) == RB_DALSOLO_W_NOT_IDX0,
       "guard idx: unreadable sentinel is never skipped");
}

static void case_guard_armed(void) {
    ck(rb_dalsolo_pre(1, 0u, 0, 1, 1, 1) == RB_DALSOLO_W_NOT_ARMED,
       "guard armed: -rbgpudalsolo absent refuses");
}

static void case_guard_bind(void) {
    ck(rb_dalsolo_pre(1, 0u, 1, 0, 1, 1) == RB_DALSOLO_W_NO_BIND,
       "guard bind: -rbgpudalbind absent refuses");
}

static void case_guard_os(void) {
    ck(rb_dalsolo_pre(1, 0u, 1, 1, 0, 1) == RB_DALSOLO_W_OS,
       "guard os: OS row without the bind refuses");
}

static void case_guard_fnhash(void) {
    ck(rb_dalsolo_pre(1, 0u, 1, 1, 1, 0) == RB_DALSOLO_W_FNHASH,
       "guard fnhash: function bytes not 25G342 refuse");
}

static void case_precedence(void) {
    /* An earlier guard wins over a later one. */
    ck(rb_dalsolo_pre(0, 1u, 0, 0, 0, 0) == RB_DALSOLO_W_SELF,
       "precedence: self before idx");
    ck(rb_dalsolo_pre(1, 1u, 0, 0, 0, 0) == RB_DALSOLO_W_NOT_IDX0,
       "precedence: idx before armed");
    ck(rb_dalsolo_pre(1, 0u, 0, 0, 0, 0) == RB_DALSOLO_W_NOT_ARMED,
       "precedence: armed before bind");
    ck(rb_dalsolo_pre(1, 0u, 1, 0, 0, 0) == RB_DALSOLO_W_NO_BIND,
       "precedence: bind before os");
    ck(rb_dalsolo_pre(1, 0u, 1, 1, 0, 0) == RB_DALSOLO_W_OS,
       "precedence: os before fnhash");
}

static void case_codes_distinct(void) {
    /* Each refusal has its own code: a readout must name exactly one guard. */
    uint32_t c[] = { RB_DALSOLO_OK, RB_DALSOLO_W_SELF, RB_DALSOLO_W_NOT_IDX0,
                     RB_DALSOLO_W_NOT_ARMED, RB_DALSOLO_W_NO_BIND,
                     RB_DALSOLO_W_OS, RB_DALSOLO_W_FNHASH };
    unsigned i, j;
    for (i = 0; i < sizeof c / sizeof c[0]; i++)
        for (j = i + 1; j < sizeof c / sizeof c[0]; j++)
            ck(c[i] != c[j], "refusal codes are distinct");
    ck(rb_dalsolo_skips(RB_DALSOLO_W_NOT_IDX0) == 0, "NOT_IDX0 does not skip");
    ck(rb_dalsolo_skips(RB_DALSOLO_W_FNHASH) == 0, "a refusal does not skip");
}

static void case_constants(void) {
    /* The skipped hook returns what the original returns: 0 on every exit
     * (25G342, 0xbf692a6: xorl %eax,%eax; retq). */
    ck(RB_DALSOLO_SKIP_RET == 0u, "skipped return equals the original's 0");
    ck(RB_DALSOLO_IDX0 == 0u, "index 0 is the dependent index 0 (fb+0x1e0)");
}

int dalsolo_tests(void) {
    int before = fails;
    case_good();
    case_guard_self();
    case_guard_idx();
    case_guard_armed();
    case_guard_bind();
    case_guard_os();
    case_guard_fnhash();
    case_precedence();
    case_codes_distinct();
    case_constants();
    if (fails == before) { printf("dalsolo: ok\n"); }
    return fails - before;
}
