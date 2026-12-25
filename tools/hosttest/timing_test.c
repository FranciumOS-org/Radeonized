#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "rb_timing.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL timing: %s\n", what); fails++; }
}

int timing_tests(void) {
    uint8_t v2[RB_V2_SIZE];
    for (size_t i = 0; i < sizeof(v2); i++) v2[i] = (uint8_t)(i * 7 + 3);
    /* realistic active values for a 2560x1600 raster */
    rb_otg_put32(v2 + RB_V2_HACTIVE, 2560);
    rb_otg_put32(v2 + RB_V2_VACTIVE, 1600);
    rb_otg_put64(v2 + RB_V2_PIXELCLOCK, 537381110ull);

    uint8_t info[RB_TIMING_INFO_SIZE];
    memset(info, 0xA5, sizeof(info));
    int why = rb_timing_fill(1, 1, 1, v2, info, sizeof(info), 100);
    ck(why == RB_TIMING_OK, "valid native fill succeeds");
    ck(rb_timing_get32(info + RB_TIMING_INFO_FLAGS) == RB_TIMING_DETAILED_VALID,
       "detailed-valid flag is set");
    ck(rb_timing_get32(info + RB_TIMING_INFO_APPLE_ID) == RB_TIMING_APPLE_ID_INVALID,
       "apple timing id is invalid");
    ck(rb_timing_get32(info + RB_TIMING_INFO_V2 + RB_TIMING_V2_MODEID) == 100,
       "mode id lands at reservedA[0]");
    ck(rb_timing_get32(info + RB_TIMING_INFO_V2 + RB_V2_HACTIVE) == 2560 &&
       rb_timing_get32(info + RB_TIMING_INFO_V2 + RB_V2_VACTIVE) == 1600,
       "V2 body is copied at +0x08");
    ck(rb_timing_get64(info + RB_TIMING_INFO_V2 + RB_V2_PIXELCLOCK) == 537381110ull,
       "pixel clock survives the copy");

    uint8_t untouched[RB_TIMING_INFO_SIZE];
    uint8_t before[RB_TIMING_INFO_SIZE];
    memset(before, 0xA5, sizeof(before));
    memcpy(untouched, before, sizeof(untouched));
    why = rb_timing_fill(0, 1, 1, v2, untouched, sizeof(untouched), 100);
    ck(why == RB_TIMING_E_NOT_ARMED && memcmp(untouched, before, sizeof(before)) == 0,
       "disarmed refuses with its own code and leaves output untouched");
    memset(untouched, 0xA5, sizeof(untouched));
    why = rb_timing_fill(1, 0, 1, v2, untouched, sizeof(untouched), 100);
    ck(why == RB_TIMING_E_NO_BASE && memcmp(untouched, before, sizeof(before)) == 0,
       "no base refuses and leaves output untouched");
    why = rb_timing_fill(1, 1, 0, v2, untouched, sizeof(untouched), 100);
    ck(why == RB_TIMING_E_MODE && memcmp(untouched, before, sizeof(before)) == 0,
       "non-native mode refuses and leaves output untouched");
    why = rb_timing_fill(1, 1, 1, v2, NULL, 0, 100);
    ck(why == RB_TIMING_E_ARGS, "NULL output is an argument error");
    why = rb_timing_fill(1, 1, 1, v2, untouched, sizeof(untouched) - 1, 100);
    ck(why == RB_TIMING_E_ARGS, "short output buffer is an argument error");
    why = rb_timing_fill(1, 1, 1, NULL, untouched, sizeof(untouched), 100);
    ck(why == RB_TIMING_E_NO_BASE, "NULL V2 is a no-base refusal");
    ck(rb_timing_start_code(0, 0, 0) == RB_TIMING_OK,
       "start code: disarm publishes success");
    ck(rb_timing_start_code(1, 0, 0) == RB_TIMING_E_NO_BASE,
       "start code: armed without base");
    ck(rb_timing_start_code(1, 1, 0) == RB_TIMING_E_CONVERT,
       "start code: armed but converter refused");
    ck(rb_timing_start_code(1, 1, 1) == RB_TIMING_OK,
       "start code: converted");
    ck(sizeof(struct { uint8_t a[RB_TIMING_INFO_SIZE]; }) == 0xa8 &&
       RB_V2_SIZE == 0xa0, "layout sizes pinned");
    return fails;
}
