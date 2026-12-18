/* rb_dmubfw.h - what the _IpiSetFwEntry hook does for the DMCUB image (3bnd-h, 3bnd-j).
 *
 * THE TABLE, READ FROM Apple's HWLibs (3bnd-j, 2026-12-17). Two steps, both in
 * AMDRadeonX6800HWLibs:
 *   (1) _IpiSetFwEntry stores the 0x28-byte entry as given, under its set-entry
 *       id (entry[0], accepted when <= 44). The record array is 45 slots from
 *       obj+0xa8, stride 0x28, and the count is the dword at obj+0x7b0 - the
 *       slot after the 45th, so count must stay below 45 (the setter itself
 *       does not check; the builder refuses count > 45).
 *   (2) The builder that feeds the loader (_ipi_psp_hw_init, the loop at
 *       0x1259a594) translates EACH record's id through _ipiPspCgsFwToPspFw
 *       (table at 0x12765bec, 45 dwords, index = set-entry id; returns 0x37 for
 *       id > 44). A translated 0x37 is dropped; anything else is what the PSP
 *       is sent. So:
 *         set-entry 31..35 -> PSP 30..34   (35 -> 34 = SE3 Tap Delays)
 *         set-entry 37     -> PSP 35       (DMUB)
 *       and _psp_cmd_km_fw_id_map sends PSP 35 as type 51 (DMUB), PSP 34 as
 *       type 66 (SE3 Tap). Boot 678 put the DMCUB image at set-entry 35, which
 *       the loader sent as PSP 34: "SE3 Tap Delays failed to load" is that.
 *
 * SO THE IMAGE IS CARRIED UNDER SET-ENTRY 37, NOT 35. Set-entry 35 stays a
 * TAP-SKIP, exactly as 2al had it. Under -rbgpudmubfw, when Apple's id-35 entry
 * arrives, the hook calls the original ONCE more with a LOCAL COPY of that entry
 * rewritten to id 37 and the DMCUB slice. Apple's entry is never written, and
 * Apple's caller sees the same return it always did for id 35.
 *
 * THE RULE THIS FILE ENCODES. Every way out that is not a successful add returns
 * SKIP and adds nothing. Reasons are CODES, never bools, and 0 is never a refusal
 * (rule 14). If Apple ever passes set-entry 37 itself, no second one is added.
 *
 * Pure logic, freestanding, no logging: the kext owns the log, the diag publish
 * and the call to the original; the hosttest owns the decision and the record. */
#ifndef RB_DMUBFW_H
#define RB_DMUBFW_H

#include <stdint.h>
#include "rb_fwhdr.h"

/* The set-entry id Apple sends for the DMUB image. ALWAYS TAP-SKIPPED: left
 * alone, it becomes PSP id 34 (SE3 Tap Delays). */
#define RB_DMUBFW_ID            35u

/* The set-entry id that the table maps to PSP id 35 (DMUB, type 51). */
#define RB_DMUBFW_ADD_ID       37u

/* _IpiSetFwEntry's record array: 45 slots, stride 0x28, count at 0x7b0. */
#define RB_DMUBFW_IPI_COUNT_OFF 0x7b0u
#define RB_DMUBFW_IPI_CAPACITY  45u
#define RB_DMUBFW_REC_DWORDS    10u     /* 0x28 bytes: what the setter copies by value */

#define RB_DMUBFW_SKIP           0   /* add nothing; the caller leaves 2al's TAP-SKIP in place */
#define RB_DMUBFW_ADD            1   /* call the original once with the id-37 copy */

/* Reasons. 0 is deliberately NOT a reason: it is the value published for an
 * add, and it is never a refusal. RB_DMUBFW_R_NONE is what the diag publishes
 * before the hook has seen id 35 at all, so "not reached" is its own value. */
#define RB_DMUBFW_R_ADDED        0u
#define RB_DMUBFW_R_NOT_ARMED    1u   /* -rbgpudmubfw not in boot-args */
#define RB_DMUBFW_R_NO_IMAGE     2u   /* the image is not embedded (RB_FW_DMCUB off, or NOFW=1) */
#define RB_DMUBFW_R_NOT_ID       3u   /* the hook asked about another id (a caller bug, not a boot state) */
#define RB_DMUBFW_R_APPLE_37     4u   /* Apple already passed set-entry 37: do not add a second one */
#define RB_DMUBFW_R_CAPACITY     5u   /* the record array already holds 45 entries */
#define RB_DMUBFW_R_DUPLICATE    6u   /* this IpiInstance already got its record */
#define RB_DMUBFW_R_NO_INSTANCE  7u   /* the setter was given a NULL instance */
#define RB_DMUBFW_R_SLICE_BASE  16u   /* 16 + rb_fwhdr code: the container refused the slice */
#define RB_DMUBFW_R_NONE        0xffffffffu

/* Everything the decision reads. The kext fills it; the hosttest builds it. */
struct rb_dmubfw_in {
    uint32_t id;            /* set-entry id that arrived (must be RB_DMUBFW_ID) */
    int      armed;         /* -rbgpudmubfw in force */
    int      have_image;    /* an embedded DMCUB image exists */
    int      slice_rc;      /* rb_fwhdr_dmcub()'s code; read only when armed and have_image */
    int      have_instance; /* the IpiInstance pointer is non-NULL */
    uint32_t count;         /* the instance's record count (dword at RB_DMUBFW_IPI_COUNT_OFF) */
    int      apple37_seen;  /* Apple has passed set-entry 37 on this boot */
    int      added_here;    /* this instance already has our id-37 record */
};

/* Decide one add. Returns RB_DMUBFW_ADD only when every guard passes, and
 * writes *why on every path. A NULL `why` is a skip, never an add. The guards
 * are ordered so the earliest refusal is the one reported. */
static inline int rb_dmubfw_decide(const struct rb_dmubfw_in *in, uint32_t *why)
{
    if (!why || !in) {
        return RB_DMUBFW_SKIP;
    }
    if (in->id != RB_DMUBFW_ID) {
        *why = RB_DMUBFW_R_NOT_ID;
        return RB_DMUBFW_SKIP;
    }
    if (!in->armed) {
        *why = RB_DMUBFW_R_NOT_ARMED;
        return RB_DMUBFW_SKIP;
    }
    if (!in->have_image) {
        *why = RB_DMUBFW_R_NO_IMAGE;
        return RB_DMUBFW_SKIP;
    }
    if (in->slice_rc != RB_FWHDR_OK) {
        *why = RB_DMUBFW_R_SLICE_BASE + (uint32_t)in->slice_rc;
        return RB_DMUBFW_SKIP;
    }
    if (!in->have_instance) {
        *why = RB_DMUBFW_R_NO_INSTANCE;
        return RB_DMUBFW_SKIP;
    }
    if (in->apple37_seen) {
        *why = RB_DMUBFW_R_APPLE_37;
        return RB_DMUBFW_SKIP;
    }
    if (in->added_here) {
        *why = RB_DMUBFW_R_DUPLICATE;
        return RB_DMUBFW_SKIP;
    }
    if (in->count >= RB_DMUBFW_IPI_CAPACITY) {
        *why = RB_DMUBFW_R_CAPACITY;
        return RB_DMUBFW_SKIP;
    }
    *why = RB_DMUBFW_R_ADDED;
    return RB_DMUBFW_ADD;
}

/* Build the record the original is called with: a copy of Apple's id-35 entry,
 * every dword carried over, then id -> 37 and the DMCUB slice at d[2..3] and
 * d[4]. `in` is never written. `img` is the slice's kernel address. */
static inline void rb_dmubfw_build_record(const uint32_t *in, uint32_t *out,
                                          uint64_t img, uint32_t size)
{
    for (uint32_t i = 0; i < RB_DMUBFW_REC_DWORDS; i++) {
        out[i] = in[i];
    }
    out[0] = RB_DMUBFW_ADD_ID;
    out[2] = (uint32_t)(img & 0xffffffffu);
    out[3] = (uint32_t)(img >> 32);
    out[4] = size;
}

#endif /* RB_DMUBFW_H */
