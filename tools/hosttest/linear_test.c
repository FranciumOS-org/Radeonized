/* 3bnd-ge: the linear force's exclusions (src/common/rb_linear.h). */
#include <stdio.h>
#include "../../src/common/rb_linear.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL linear: %s\n", what); fails++; }
}

int linear_tests(void) {
    ck(rb_linear_possible(0x0, 1) == 1, "plain surface is forced");
    ck(rb_linear_possible(0x1, 1) == 1, "colour surface is forced");
    ck(rb_linear_possible(0x220, 1) == 1, "other flag bits do not matter");
    ck(rb_linear_possible(0x0, 0) == 1, "zero samples counts as one");
    ck(rb_linear_possible(0x2, 1) == 0, "depth is left alone");
    ck(rb_linear_possible(0x4, 1) == 0, "stencil is left alone");
    ck(rb_linear_possible(0x1, 4) == 0, "multisample colour is left alone");
    ck(RB_LINEAR_IN_FLAGS == 4 && RB_LINEAR_IN_SAMPLES == 0x28, "input offsets");
    return fails;
}
