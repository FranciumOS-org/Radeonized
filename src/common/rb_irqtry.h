/* SPDX-License-Identifier: MIT */
/* 3bnd-fp: whether a scheduler ring's channel may be asked to turn its
 * timestamp (end-of-pipe) interrupt on or off.  No ring had it registered
 * (tools/irqstate.d), so completions waited for the retire tick. */
#ifndef RB_IRQTRY_H
#define RB_IRQTRY_H

#include <stdint.h>

#define RB_IRQTRY_SLOT_ENABLE   0x220u
#define RB_IRQTRY_SLOT_DISABLE  0x228u
#define RB_IRQTRY_OFF_REG       0x88u   /* u8: registered */
#define RB_IRQTRY_OFF_SOURCE    0xa8u   /* u32: IRQ source, 0 = none */
#define RB_IRQTRY_MAX_RINGS     32u  /* this chip has 24; SDMA sits past 8 */
/* Kext text and vtables start at 0xffffff7f80..., below the heap (rule 19).  A
 * heap floor here refused every ring on the first run. */
#define RB_IRQTRY_FLOOR         0xffffff7f80000000ull

#define RB_IRQTRY_OK            0u
#define RB_IRQTRY_BAD_CHANNEL   1u
#define RB_IRQTRY_NO_SOURCE     2u
#define RB_IRQTRY_BAD_VTABLE    3u
#define RB_IRQTRY_UNKNOWN_FN    4u

/* `fns[on][0]` and `[on][1]` are the base class and compute override the caller
 * solved by name.  A channel is callable only when BOTH its slots hold one of
 * them: a wrong object or a moved slot refuses instead of jumping, and a video
 * ring (its own disable) is left alone in both directions.  `floor` is the
 * lowest address a pointer may have. */
static inline uint32_t rb_irqtry_pick(const void *ch, int on, uintptr_t floor,
                                      const uintptr_t fns[2][2],
                                      uintptr_t *fn_out)
{
    const uint8_t *c = (const uint8_t *)ch;
    *fn_out = 0;
    if (!c || (uintptr_t)c < floor) { return RB_IRQTRY_BAD_CHANNEL; }
    if (*(const uint32_t *)(const void *)(c + RB_IRQTRY_OFF_SOURCE) == 0u) {
        return RB_IRQTRY_NO_SOURCE;
    }
    const uint8_t *vt = *(const uint8_t *const *)(const void *)c;
    if (!vt || (uintptr_t)vt < floor) { return RB_IRQTRY_BAD_VTABLE; }
    const uintptr_t slot[2] = {
        *(const uintptr_t *)(const void *)(vt + RB_IRQTRY_SLOT_DISABLE),
        *(const uintptr_t *)(const void *)(vt + RB_IRQTRY_SLOT_ENABLE),
    };
    for (int k = 0; k < 2; k++) {
        if (slot[k] == 0u || (slot[k] != fns[k][0] && slot[k] != fns[k][1])) {
            return RB_IRQTRY_UNKNOWN_FN;
        }
    }
    *fn_out = slot[on ? 1 : 0];
    return RB_IRQTRY_OK;
}

/* 3bnd-fq: screen 0 is our panel driver, which delivers vblank only, so the
 * accelerator's ring interrupts were refused.  AMD's framebuffer has all of
 * them; a registration made by the thread running the dial goes there, and the
 * handles it returns are remembered so later calls on them follow. */
#define RB_IRQ_FB_REGISTER      0xad0u  /* IOFramebuffer vtable offsets, taken */
#define RB_IRQ_FB_UNREGISTER    0xad8u  /* from the accelerator's own calls */
#define RB_IRQ_FB_SETSTATE      0xae0u
#define RB_IRQ_ACCEL_GATE       0x1a38u /* locked around setInterruptState */
#define RB_IRQ_GATE_LOCK        0x3e0u
#define RB_IRQ_GATE_UNLOCK      0x3e8u
#define RB_IRQ_FBINDEX          0x1e0u  /* u8 in AmdRadeonFramebuffer */
#define RB_IRQ_TYPE_VBL         0x76626c20u
/* A compute ring registers 4 sources (0xff000152..155), so 8 of them, the
 * graphics ring and 8 SDMA rings are 41 handles; 32 slots filled at ring 10. */
#define RB_IRQ_MAX_REFS         128u

static inline int rb_irq_redirects(const void *armed, const void *cur,
                                   uint32_t type)
{
    return armed != 0 && armed == cur && type != RB_IRQ_TYPE_VBL;
}

/* Index of ref in the table, or -1.  A null ref is never held. */
static inline int rb_irq_ref_find(void *const refs[RB_IRQ_MAX_REFS],
                                  const void *ref)
{
    for (int i = 0; ref && i < (int)RB_IRQ_MAX_REFS; i++) {
        if (refs[i] == ref) { return i; }
    }
    return -1;
}

static inline int rb_irq_ref_add(void *refs[RB_IRQ_MAX_REFS], void *ref)
{
    if (!ref) { return 0; }
    for (int i = 0; i < (int)RB_IRQ_MAX_REFS; i++) {
        if (!refs[i]) { refs[i] = ref; return 1; }
    }
    return 0;
}

#endif
