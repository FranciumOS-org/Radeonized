/* rb_dmubfw.h - what the _IpiSetFwEntry hook does with PSP id 35 (3bnd-h).
 *
 * WHY. Apple's HWLibs loads the DMUB image through the PSP under fw id 35
 * (the km fw-id map entry 35 -> PSP type 51, GFX_FW_TYPE_DMUB; 3bnd-g (b)).
 * Since 2al the hook has skipped ids 31-35 unconditionally, which means the
 * DMCUB image Apple would have sent is never sent at all, and the firmware the
 * PSP runs is whatever the pre-OS state left. 3bnd-g (a) read how Linux hands
 * this image to the PSP; `-rbgpudmubfw` is the experiment that replaces Apple's
 * id-35 image with the yellow_carp one, and it is opt-in.
 *
 * THE RULE THIS FILE ENCODES. Apple's own id-35 image never goes through. Every
 * way out that is not a successful slice returns SKIP, and SKIP is exactly
 * what 2al did before this file existed (report success without calling the
 * original). Reasons are CODES, never bools, and 0 is never a refusal (rule 14).
 *
 * Pure logic, freestanding, no logging: the kext owns the log and the diag
 * publish, the hosttest owns the decision. */
#ifndef RB_DMUBFW_H
#define RB_DMUBFW_H

#include <stdint.h>
#include "rb_fwhdr.h"

/* Apple's fw id for the DMUB image. NOT the PSP type (51): the sibling's
 * "fw type 35" was this id read as a type (3bnd-g (b)). */
#define RB_DMUBFW_ID            35u

#define RB_DMUBFW_SKIP           0   /* leave 2al's behaviour: report success, do not call the original */
#define RB_DMUBFW_SWAP           1   /* swap the image in and call the original */

/* Reasons. 0 is deliberately NOT a reason: it is the value published for a
 * swap, and it is never a refusal. RB_DMUBFW_R_NONE is what the diag publishes
 * before the hook has seen id 35 at all, so "not reached" is its own value. */
#define RB_DMUBFW_R_SWAPPED      0u
#define RB_DMUBFW_R_NOT_ID       3u   /* the hook asked about another id (a caller bug, not a boot state) */
#define RB_DMUBFW_R_NOT_ARMED    1u   /* -rbgpudmubfw not in boot-args */
#define RB_DMUBFW_R_NO_IMAGE     2u   /* the image is not embedded (RB_FW_DMCUB off, or NOFW=1) */
#define RB_DMUBFW_R_SLICE_BASE  16u   /* 16 + rb_fwhdr code: the container refused the slice */
#define RB_DMUBFW_R_NONE        0xffffffffu

/* Decide one call. `have_image` is 1 when an embedded image exists; `slice_rc`
 * is rb_fwhdr_dmcub()'s code and is only consulted when the image exists and
 * the token is armed. Returns RB_DMUBFW_SWAP only when every guard passes, and
 * writes *why on every path. */
static inline int rb_dmubfw_decide(uint32_t id, int armed, int have_image,
                                   int slice_rc, uint32_t *why)
{
    if (!why) {
        return RB_DMUBFW_SKIP;
    }
    if (id != RB_DMUBFW_ID) {
        *why = RB_DMUBFW_R_NOT_ID;
        return RB_DMUBFW_SKIP;
    }
    if (!armed) {
        *why = RB_DMUBFW_R_NOT_ARMED;
        return RB_DMUBFW_SKIP;
    }
    if (!have_image) {
        *why = RB_DMUBFW_R_NO_IMAGE;
        return RB_DMUBFW_SKIP;
    }
    if (slice_rc != RB_FWHDR_OK) {
        *why = RB_DMUBFW_R_SLICE_BASE + (uint32_t)slice_rc;
        return RB_DMUBFW_SKIP;
    }
    *why = RB_DMUBFW_R_SWAPPED;
    return RB_DMUBFW_SWAP;
}

#endif /* RB_DMUBFW_H */
