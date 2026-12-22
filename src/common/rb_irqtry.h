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
#define RB_IRQTRY_MAX_RINGS     8u
/* Kext text and vtables start at 0xffffff7f80..., below the heap (rule 19).  A
 * heap floor here refused every ring on the first run. */
#define RB_IRQTRY_FLOOR         0xffffff7f80000000ull

#define RB_IRQTRY_OK            0u
#define RB_IRQTRY_BAD_CHANNEL   1u
#define RB_IRQTRY_NO_SOURCE     2u
#define RB_IRQTRY_BAD_VTABLE    3u
#define RB_IRQTRY_UNKNOWN_FN    4u

/* The slot is called only when it holds one of the two functions the caller
 * solved by name (base class and compute override), so a wrong object or a
 * moved slot refuses instead of jumping.  `floor` is the lowest address a
 * pointer may have. */
static inline uint32_t rb_irqtry_pick(const void *ch, int on, uintptr_t floor,
                                      uintptr_t fn_base, uintptr_t fn_cp,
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
    const uintptr_t fn = *(const uintptr_t *)(const void *)(vt +
        (on ? RB_IRQTRY_SLOT_ENABLE : RB_IRQTRY_SLOT_DISABLE));
    if (fn == 0u || (fn != fn_base && fn != fn_cp)) {
        return RB_IRQTRY_UNKNOWN_FN;
    }
    *fn_out = fn;
    return RB_IRQTRY_OK;
}

#endif
