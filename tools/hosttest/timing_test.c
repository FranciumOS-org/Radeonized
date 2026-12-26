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

    /* B2: a direct V2 and a full IOFBDisplayModeDescription carrying the
     * same native raster with only the scaled fields changed. */
    uint8_t cand[RB_V2_SIZE];
    memcpy(cand, v2, sizeof(cand));
    rb_timing_put32(cand + RB_V2_HSCALED, 2880);
    rb_timing_put32(cand + RB_V2_VSCALED, 1800);
    rb_timing_put32(cand + RB_V2_HSCALED_INSET, 0);
    rb_timing_put32(cand + RB_V2_VSCALED_INSET, 0);
    rb_timing_put32(cand + RB_V2_SCALER_FLAGS, 0);

    ck(rb_b2_check_description(1, 1, v2, cand, sizeof(cand)) == RB_B2_OK,
       "B2 direct V2 valid scaled timing passes pure check");
    ck(rb_b2_layout(sizeof(cand)) == RB_B2_LAYOUT_V2 &&
       rb_b2_layout(RB_B2_DESC_FULL_SIZE) == RB_B2_LAYOUT_FULL &&
       rb_b2_layout(0x9f) == RB_B2_LAYOUT_NONE,
       "B2 layout sizes map to their own codes");

    uint8_t full[RB_B2_DESC_FULL_SIZE];
    memset(full, 0x5a, sizeof(full));
    memcpy(full + RB_B2_DESC_V2_OFFSET, cand, sizeof(cand));
    uint8_t fullBefore[RB_B2_DESC_FULL_SIZE];
    memcpy(fullBefore, full, sizeof(full));
    ck(rb_b2_check_description(1, 1, v2, full, sizeof(full)) == RB_B2_OK,
       "B2 full 0xcc description parses its V2 body at 0x2c");
    ck(memcmp(full, fullBefore, sizeof(full)) == 0,
       "B2 accepted description remains untouched");

    /* Changed base field: the same scaled request with one non-scaled byte
     * altered must have its own refusal and leave the buffer untouched. */
    uint8_t badBase[RB_V2_SIZE];
    memcpy(badBase, cand, sizeof(badBase));
    rb_timing_put32(badBase + RB_V2_HACTIVE, 2561);
    uint8_t badBefore[RB_V2_SIZE];
    memcpy(badBefore, badBase, sizeof(badBefore));
    ck(rb_b2_check_description(1, 1, v2, badBase, sizeof(badBase)) ==
           RB_B2_E_BASE_FIELD,
       "B2 changed base field refuses with its distinct code");
    ck(memcmp(badBase, badBefore, sizeof(badBase)) == 0,
       "B2 refused description remains untouched");

    /* Allowed scaled-only changes: reservedA, insets, scalerFlags. */
    uint8_t scaledFields[RB_V2_SIZE];
    memcpy(scaledFields, cand, sizeof(scaledFields));
    rb_timing_put32(scaledFields + RB_TIMING_V2_MODEID, 0x11223344u);
    rb_timing_put32(scaledFields + 0x04, 0x55667788u);
    rb_timing_put32(scaledFields + 0x08, 0x99aabbccu);
    rb_timing_put32(scaledFields + RB_V2_HSCALED_INSET, 16);
    rb_timing_put32(scaledFields + RB_V2_VSCALED_INSET, 8);
    rb_timing_put32(scaledFields + RB_V2_SCALER_FLAGS, 1);
    ck(rb_b2_check_description(1, 1, v2, scaledFields, sizeof(scaledFields)) ==
           RB_B2_OK,
       "B2 allowed scaled fields may differ from native");

    /* B2 policy still refuses installation even after the pure check passes. */
    int install = 1;
    uint32_t b2why = rb_b2_validate_policy(1, 1, v2, cand, sizeof(cand),
                                           &install);
    ck(b2why == RB_B2_DRY_RUN && install == 0,
       "B2 policy returns dry-run code and never authorizes install");
    b2why = rb_b2_validate_policy(1, 1, v2, full, sizeof(full), &install);
    ck(b2why == RB_B2_DRY_RUN && install == 0,
       "B2 policy refuses installation for valid full description");

    /* Scaled dimension refusals are distinct. */
    uint8_t dim[RB_V2_SIZE];
    memcpy(dim, cand, sizeof(dim));
    rb_timing_put32(dim + RB_V2_HSCALED, 0);
    ck(rb_b2_check_description(1, 1, v2, dim, sizeof(dim)) ==
           RB_B2_E_SCALED_ZERO,
       "B2 zero scaled width refuses");
    memcpy(dim, cand, sizeof(dim));
    rb_timing_put32(dim + RB_V2_VSCALED, 0);
    ck(rb_b2_check_description(1, 1, v2, dim, sizeof(dim)) ==
           RB_B2_E_SCALED_ZERO,
       "B2 zero scaled height refuses");
    memcpy(dim, cand, sizeof(dim));
    rb_timing_put32(dim + RB_V2_HSCALED, 5121);
    ck(rb_b2_check_description(1, 1, v2, dim, sizeof(dim)) ==
           RB_B2_E_SCALED_RANGE,
       "B2 scaled width over 5120 refuses");
    memcpy(dim, cand, sizeof(dim));
    rb_timing_put32(dim + RB_V2_VSCALED, 3201);
    ck(rb_b2_check_description(1, 1, v2, dim, sizeof(dim)) ==
           RB_B2_E_SCALED_RANGE,
       "B2 scaled height over 3200 refuses");
    memcpy(dim, cand, sizeof(dim));
    rb_timing_put32(dim + RB_V2_HSCALED, 2559);
    ck(rb_b2_check_description(1, 1, v2, dim, sizeof(dim)) ==
           RB_B2_E_SCALED_SMALL,
       "B2 scaled width below native refuses");
    memcpy(dim, cand, sizeof(dim));
    rb_timing_put32(dim + RB_V2_VSCALED, 1599);
    ck(rb_b2_check_description(1, 1, v2, dim, sizeof(dim)) ==
           RB_B2_E_SCALED_SMALL,
       "B2 scaled height below native refuses");
    ck(rb_b2_check_description(1, 1, v2, cand, sizeof(cand)) == RB_B2_OK &&
       RB_B2_E_SCALED_ZERO != RB_B2_E_SCALED_RANGE &&
       RB_B2_E_SCALED_RANGE != RB_B2_E_SCALED_SMALL,
       "B2 scaled refusals use distinct codes");

    /* Large ratio: synthetic small native, scaled inside the 5120x3200 cap
     * but more than 4x on each axis. */
    uint8_t smallNative[RB_V2_SIZE];
    uint8_t smallCand[RB_V2_SIZE];
    memcpy(smallNative, v2, sizeof(smallNative));
    rb_timing_put32(smallNative + RB_V2_HACTIVE, 640);
    rb_timing_put32(smallNative + RB_V2_VACTIVE, 400);
    memcpy(smallCand, smallNative, sizeof(smallCand));
    rb_timing_put32(smallCand + RB_V2_HSCALED, 5120);
    rb_timing_put32(smallCand + RB_V2_VSCALED, 3200);
    ck(rb_b2_check_description(1, 1, smallNative, smallCand,
                                sizeof(smallCand)) == RB_B2_E_SCALED_RATIO,
       "B2 scaled ratio beyond 4x refuses");

    /* Argument, size, token and base readiness errors. */
    ck(rb_b2_check_description(1, 1, v2, NULL, 0) == RB_B2_E_ARGS,
       "B2 NULL description refuses");
    ck(rb_b2_check_description(1, 1, v2, cand, 0x9f) == RB_B2_E_SIZE,
       "B2 short size refuses with its own code");
    ck(rb_b2_check_description(1, 1, v2, cand, 0xa8) == RB_B2_E_SIZE,
       "B2 unknown layout size refuses");
    ck(rb_b2_check_description(0, 1, v2, cand, sizeof(cand)) ==
           RB_B2_E_NOT_ARMED,
       "B2 disarmed token refuses");
    ck(rb_b2_check_description(1, 0, v2, cand, sizeof(cand)) ==
           RB_B2_E_NO_BASE,
       "B2 unready B1 native base refuses");
    b2why = rb_b2_validate_policy(0, 1, v2, cand, sizeof(cand), &install);
    ck(b2why == RB_B2_E_NOT_ARMED && install == 0,
       "B2 policy maps sub-check refusal and still forbids install");
    b2why = rb_b2_validate_policy(1, 1, v2, badBase, sizeof(badBase),
                                  &install);
    ck(b2why == RB_B2_E_BASE_FIELD && install == 0,
       "B2 policy preserves distinct base-field refusal");

    return fails;
}
