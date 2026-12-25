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

#endif /* RB_TIMING_H */
