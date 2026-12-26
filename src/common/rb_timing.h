/* SPDX-License-Identifier: MIT */
/* rb_timing.h - B1's pure policy for getTimingInfoForDisplayMode().
 *
 * The IOKit IOTimingInformation layout is quoted as constants (not by
 * including IOGraphicsFamily in a common header) and compile-time checked
 * against the SDK in RBAMDFramebuffer.cpp:
 *   IOTimingInformation: 0xa8 bytes = appleTimingID@0x00, flags@0x04,
 *                        detailedInfo.v2@0x08 (0xa0 bytes).
 *   IODetailedTimingInformationV2: 0xa0 bytes; its body is filled by
 *                                  rb_otg_to_v2() and copied here.
 *
 * B1 is READ-ONLY: it captures the native OTG0 timing and refuses every
 * other mode. It writes no register and installs no mode.
 */
#ifndef RB_TIMING_H
#define RB_TIMING_H

#include <stddef.h>
#include <stdint.h>

#include "rb_otg.h"

#define RB_TIMING_INFO_SIZE        0xa8u
#define RB_TIMING_INFO_APPLE_ID    0x00u
#define RB_TIMING_INFO_FLAGS       0x04u
#define RB_TIMING_INFO_V2          0x08u
#define RB_TIMING_DETAILED_VALID   0x80000000u
#define RB_TIMING_APPLE_ID_INVALID 0u
#define RB_TIMING_V2_MODEID        0x00u

/* B2: validateDetailedTiming() receives either a bare
 * IODetailedTimingInformationV2 (0xa0) or the whole
 * IOFBDisplayModeDescription (0xcc on this SDK). In the latter the V2 body
 * starts at 0x2c (info 0x24 + timingInfo.detailedInfo 0x08); the framebuffer
 * pins both layouts with static_assert. */
#define RB_B2_DESC_V2_SIZE          RB_V2_SIZE
#define RB_B2_DESC_FULL_SIZE        0xccu
#define RB_B2_DESC_V2_OFFSET        0x2cu
#define RB_B2_LAYOUT_NONE           0u
#define RB_B2_LAYOUT_V2             1u
#define RB_B2_LAYOUT_FULL           2u

/* The V2 fields a scaled timing may differ in: __reservedA/timing id
 * (0x00..0x0b), insets, scalerFlags and the two scaled dimensions
 * (0x0c..0x1f). Every other byte is base timing and must equal native. */
#define RB_V2_HSCALED_INSET         0x0cu
#define RB_V2_VSCALED_INSET         0x10u
#define RB_V2_SCALER_FLAGS          0x14u
#define RB_V2_HSCALED               0x18u
#define RB_V2_VSCALED               0x1cu
#define RB_B2_SCALED_FIELDS_END     0x20u

/* Declaration limits published in kIOFBScalerInfoKey: downsampling only,
 * 5120x3200 maximum backing raster, and a per-axis cap used by the pure
 * check so a tiny synthetic native cannot admit an absurd ratio. */
#define RB_B2_SCALER_MAX_W          5120u
#define RB_B2_SCALER_MAX_H          3200u
#define RB_B2_MAX_SCALE_RATIO       4u

/* One code per failed check; none may be reused for another check. */
enum rb_timing_err {
    RB_TIMING_OK            = 0,
    RB_TIMING_E_ARGS        = 1, /* NULL buffer or wrong output size       */
    RB_TIMING_E_NOT_ARMED   = 2, /* -rbgpufbtiming is off                  */
    RB_TIMING_E_NO_BASE     = 3, /* no captured native V2                  */
    RB_TIMING_E_MODE        = 4, /* not the native mode                    */
    RB_TIMING_E_CONVERT     = 5  /* startup rb_otg_to_v2() refused         */
};

static inline uint32_t rb_timing_get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t rb_timing_get64(const uint8_t *p)
{
    uint64_t v = 0;
    for (unsigned i = 0; i < 8; i++) {
        v |= (uint64_t)p[i] << (8 * i);
    }
    return v;
}

static inline void rb_timing_put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xff);
    p[1] = (uint8_t)((v >> 8) & 0xff);
    p[2] = (uint8_t)((v >> 16) & 0xff);
    p[3] = (uint8_t)((v >> 24) & 0xff);
}

static inline uint32_t rb_timing_start_code(int armed, int has_base,
                                            int convert_ok)
{
    if (!armed) {
        return RB_TIMING_OK;
    }
    if (!has_base) {
        return RB_TIMING_E_NO_BASE;
    }
    if (!convert_ok) {
        return RB_TIMING_E_CONVERT;
    }
    return RB_TIMING_OK;
}

static inline int rb_timing_refusal(int armed, int ready, int native_mode)
{
    if (!armed) {
        return RB_TIMING_E_NOT_ARMED;
    }
    if (!ready) {
        return RB_TIMING_E_NO_BASE;
    }
    if (!native_mode) {
        return RB_TIMING_E_MODE;
    }
    return RB_TIMING_OK;
}

/* Fill one IOTimingInformation. On every refusal the output is untouched. */
static inline int rb_timing_fill(int armed, int ready, int native_mode,
                                 const uint8_t *v2, void *info,
                                 size_t info_size, uint32_t mode_id)
{
    if (!info || info_size != RB_TIMING_INFO_SIZE) {
        return RB_TIMING_E_ARGS;
    }
    if (!v2) {
        return RB_TIMING_E_NO_BASE;
    }
    const int why = rb_timing_refusal(armed, ready, native_mode);
    if (why != RB_TIMING_OK) {
        return why;
    }
    uint8_t *out = (uint8_t *)info;
    for (size_t i = 0; i < RB_TIMING_INFO_SIZE; i++) {
        out[i] = 0;
    }
    rb_timing_put32(out + RB_TIMING_INFO_APPLE_ID, RB_TIMING_APPLE_ID_INVALID);
    for (size_t i = 0; i < RB_V2_SIZE; i++) {
        out[RB_TIMING_INFO_V2 + i] = v2[i];
    }
    rb_timing_put32(out + RB_TIMING_INFO_V2 + RB_TIMING_V2_MODEID, mode_id);
    rb_timing_put32(out + RB_TIMING_INFO_FLAGS, RB_TIMING_DETAILED_VALID);
    return RB_TIMING_OK;
}

/* B2's refusal codes. 0 is the pure check's all-checks-passed result; the
 * policy below converts that to RB_B2_DRY_RUN and never authorizes an
 * install, so no caller can mistake a diagnostic for success. */
enum rb_b2_err {
    RB_B2_OK             = 0,
    RB_B2_E_ARGS         = 1,  /* description is NULL                    */
    RB_B2_E_SIZE         = 2,  /* size is neither 0xa0 nor 0xcc          */
    RB_B2_E_NOT_ARMED    = 3,  /* -rbgpufbscaledtiming is off            */
    RB_B2_E_NO_BASE      = 4,  /* B1 native V2 is not ready              */
    RB_B2_E_BASE_FIELD   = 5,  /* a non-scaled base field differs        */
    RB_B2_E_SCALED_ZERO  = 6,  /* scaled width or height is zero         */
    RB_B2_E_SCALED_RANGE = 7,  /* scaled exceeds 5120x3200               */
    RB_B2_E_SCALED_SMALL = 8,  /* scaled below native (upsample denied)  */
    RB_B2_E_SCALED_RATIO = 9,  /* per-axis scale ratio beyond 4x         */
    RB_B2_DRY_RUN        = 101 /* every check passed; installation still
                                * refused in this phase                  */
};

static inline uint32_t rb_b2_layout(size_t description_size)
{
    if (description_size == RB_B2_DESC_V2_SIZE) {
        return RB_B2_LAYOUT_V2;
    }
    if (description_size == RB_B2_DESC_FULL_SIZE) {
        return RB_B2_LAYOUT_FULL;
    }
    return RB_B2_LAYOUT_NONE;
}

/* The V2 body inside either accepted description layout, or NULL. */
static inline const uint8_t *rb_b2_description_v2(const void *description,
                                                  size_t description_size)
{
    if (!description) {
        return NULL;
    }
    if (description_size == RB_B2_DESC_V2_SIZE) {
        return (const uint8_t *)description;
    }
    if (description_size == RB_B2_DESC_FULL_SIZE) {
        return (const uint8_t *)description + RB_B2_DESC_V2_OFFSET;
    }
    return NULL;
}

/* 1 when every byte outside the scaled-field region equals the native V2. */
static inline int rb_b2_scaled_fields_match(const uint8_t *native,
                                            const uint8_t *candidate)
{
    if (!native || !candidate) {
        return 0;
    }
    for (size_t i = RB_B2_SCALED_FIELDS_END; i < RB_V2_SIZE; i++) {
        if (native[i] != candidate[i]) {
            return 0;
        }
    }
    return 1;
}

/*
 * Pure B2 description check. Reads only; the description buffer is never
 * modified. Order is the contract: malformed buffer, token, captured base,
 * base-field equality, then the scaled geometry. Every refusal has its own
 * code. Returns RB_B2_OK when every check passes.
 */
static inline uint32_t rb_b2_check_description(int armed, int base_ready,
                                               const uint8_t *native,
                                               const void *description,
                                               size_t description_size)
{
    if (!description) {
        return RB_B2_E_ARGS;
    }
    const uint8_t *cand =
        rb_b2_description_v2(description, description_size);
    if (!cand) {
        return RB_B2_E_SIZE;
    }
    if (!armed) {
        return RB_B2_E_NOT_ARMED;
    }
    if (!native || !base_ready) {
        return RB_B2_E_NO_BASE;
    }
    if (!rb_b2_scaled_fields_match(native, cand)) {
        return RB_B2_E_BASE_FIELD;
    }

    const uint32_t sw = rb_timing_get32(cand + RB_V2_HSCALED);
    const uint32_t sh = rb_timing_get32(cand + RB_V2_VSCALED);
    if (!sw || !sh) {
        return RB_B2_E_SCALED_ZERO;
    }
    if (sw > RB_B2_SCALER_MAX_W || sh > RB_B2_SCALER_MAX_H) {
        return RB_B2_E_SCALED_RANGE;
    }

    const uint32_t aw = rb_timing_get32(native + RB_V2_HACTIVE);
    const uint32_t ah = rb_timing_get32(native + RB_V2_VACTIVE);
    if (!aw || !ah) {
        return RB_B2_E_NO_BASE;
    }
    if (sw < aw || sh < ah) {
        return RB_B2_E_SCALED_SMALL;
    }
    if ((uint64_t)sw > (uint64_t)aw * RB_B2_MAX_SCALE_RATIO ||
        (uint64_t)sh > (uint64_t)ah * RB_B2_MAX_SCALE_RATIO) {
        return RB_B2_E_SCALED_RATIO;
    }
    return RB_B2_OK;
}

/*
 * B2 policy: ALWAYS refuses installation in this phase. The return is the
 * diagnostic code (RB_B2_DRY_RUN when every pure check passed), and
 * *install_decision is forced to 0 on every path so nothing can read a
 * "would have passed" as an authorization to install a mode. The caller
 * still returns kIOReturnUnsupported.
 */
static inline uint32_t rb_b2_validate_policy(int armed, int base_ready,
                                             const uint8_t *native,
                                             const void *description,
                                             size_t description_size,
                                             int *install_decision)
{
    if (install_decision) {
        *install_decision = 0;
    }
    const uint32_t why = rb_b2_check_description(armed, base_ready, native,
                                                 description, description_size);
    return (why == RB_B2_OK) ? RB_B2_DRY_RUN : why;
}

#endif /* RB_TIMING_H */
