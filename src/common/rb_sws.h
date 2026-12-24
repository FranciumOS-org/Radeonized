/* SPDX-License-Identifier: MIT */
/* rb_sws.h - 3bnd-dx: -rbgpu1080, the 1920x1080 software-scaler verdict on index 1.
 *
 * WHAT IT REPLACES. AMDRadeonX6000_AmdRadeonFramebuffer::isSoftwareScalerTiming (0xbf9c836,
 * 25G342) is the only input that makes populateAndSaveDisplayModeInformation return
 * 0xe00002c7 for a timing with the bool argument clear (journal 3bnd-dw). The hook routes
 * that symbol and returns 0 for exactly one case: index 1 (the external, fb+0x1e0 == 1),
 * active 1920x1080 (timing +0x40 == 1920, +0x50 == 1080). Every other call returns the
 * original value. Armed only by -rbgpu1080 under the -rbgpudal gate with -rbgpupipe1.
 *
 * Pure logic only: tools/hosttest/sws_test.c runs it on the host. The hook (kern_start.cpp)
 * reads the three fields, calls rb_sws_decide and stages counters. No allocation, no log.
 */
#ifndef RB_SWS_H
#define RB_SWS_H

#include <stdint.h>

/* 3bnd-eg: index 0 or 1. Both are Apple AMD framebuffers, and neither is the
 * panel (ours is RBAMDFramebuffer). Without -rbgpudalbind the monitor sits on
 * index 0 (boot 757: Belknap@0 at 74.25 MHz, sws_idx1 0). */
#define RB_SWS_IDX        1u       /* highest fb+0x1e0 index that is external       */
#define RB_SWS_OFF_IDX    0x1e0u   /* byte in the framebuffer object (rb_dalbind.h) */
#define RB_SWS_OFF_HACT   0x40u    /* timing active H (modelog_decode.py)           */
#define RB_SWS_OFF_VACT   0x50u    /* timing active V                               */
#define RB_SWS_TGT_W      1920u
#define RB_SWS_TGT_H      1080u
#define RB_SWS_QHD_W      2560u   /* 3bnd-ht: under -rbgpu1440 */
#define RB_SWS_QHD_H      1440u

/* The verdict. Returns the original value unless every condition holds. */
static inline uint8_t rb_sws_decide(uint8_t orig, uint32_t armed, uint8_t idx,
                                    uint32_t hact, uint32_t vact, uint32_t cfg1440) {
    if (!armed) return orig;
    if (idx > RB_SWS_IDX) return orig;
    if (!(hact == RB_SWS_TGT_W && vact == RB_SWS_TGT_H) &&
        !(cfg1440 && hact == RB_SWS_QHD_W && vact == RB_SWS_QHD_H)) return orig;
    return 0u;
}

/* 1 when the verdict differs from the original (rule 20: changed beside applied). */
static inline uint32_t rb_sws_changed(uint8_t orig, uint8_t now) {
    return orig != now ? 1u : 0u;
}

#endif /* RB_SWS_H */
