/* sws_test.c: 3bnd-dx - the -rbgpu1080 software-scaler verdict (src/common/rb_sws.h).
 * Every condition has a case in which it is the only one failing (rule 48). */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_sws.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL sws: %s\n", what); fails++; }
}

int sws_tests(void) {
    int before = fails;
    ck(rb_sws_decide(1u, 1u, 1u, 1920u, 1080u, 0u) == 0u, "verdict: armed, index 1, 1920x1080 clears");
    ck(rb_sws_decide(0u, 1u, 1u, 1920u, 1080u, 0u) == 0u, "verdict: an original 0 stays 0");
    ck(rb_sws_decide(1u, 0u, 1u, 1920u, 1080u, 0u) == 1u, "guard armed: disarmed passes the original");
    ck(rb_sws_decide(1u, 1u, 0u, 1920u, 1080u, 0u) == 0u, "verdict: index 0 (external without dalbind) clears");
    ck(rb_sws_decide(1u, 1u, 2u, 1920u, 1080u, 0u) == 1u, "guard index: index 2 passes the original");
    ck(rb_sws_decide(1u, 1u, 1u, 1280u, 720u, 0u) == 1u, "guard size: 1280x720 passes the original");
    ck(rb_sws_decide(1u, 1u, 1u, 1440u, 900u, 0u) == 1u, "guard size: scaled 1440x900 passes the original");
    ck(rb_sws_decide(1u, 1u, 1u, 1920u, 1200u, 0u) == 1u, "guard size: 1920x1200 passes the original");
    ck(rb_sws_decide(1u, 1u, 1u, 1080u, 1920u, 0u) == 1u, "guard size: swapped 1080x1920 passes the original");
    ck(rb_sws_decide(1u, 1u, 1u, 2560u, 1440u, 0u) == 1u, "1440: without -rbgpu1440 it passes the original");
    ck(rb_sws_decide(1u, 1u, 1u, 2560u, 1440u, 1u) == 0u, "1440: armed, 2560x1440 clears");
    ck(rb_sws_decide(1u, 0u, 1u, 2560u, 1440u, 1u) == 1u, "1440: disarmed still passes the original");
    ck(rb_sws_changed(1u, 0u) == 1u, "changed: 1 -> 0 is a change");
    ck(rb_sws_changed(0u, 0u) == 0u, "changed: 0 -> 0 is not");
    if (fails == before) { printf("sws: ok\n"); }
    return fails - before;
}
