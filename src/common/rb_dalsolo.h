/* rb_dalsolo.h - 3bnd-cw: the decision logic for `-rbgpudalsolo`.
 *
 * Background (journal 3bnd-cw). Apple's AMDRadeonX6000_AmdRadeonFramebuffer::
 * initializeFixedDisplayBinding (25G342, VM 0xbf691e6) runs its body only when
 * the framebuffer's DEPENDENT index byte (fb+0x1e0, published as the
 * IOFBDependentIndex property) is 0. On this GPU that is ATY,Belknap@0, which
 * is IOAccelIndex 1 (pipe 1). The body binds Belknap@0's display records to
 * the USB-C link, and so Belknap@0 also shows the MSI monitor. The bind in
 * rb_dalbind.h binds Belknap@1 (dependent index 1) to the same link.
 *
 * -rbgpudalsolo skips the ORIGINAL body for dependent index 0 only. The
 * disassembly of the body (25G342) shows:
 *   - every exit, including the one after a failed vt[0x880] query, falls
 *     through to `xorl %eax,%eax; retq`, so the function always returns 0;
 *   - the only memory it writes is the binding itself: display objects A
 *     (+0x81d0) and B (+0x81c8) get +0x719 conn, +0xd0 count 1, +0xec link,
 *     and fb+0x89a4 |= 0x20 (the done flag).
 * The index 1..4 framebuffers already take the same guard-skipped path
 * (return 0, no writes), so a skipped index 0 is in the state the others are
 * in today. The skipped body also made a vt[0x880] query and a
 * setStreamState(link 2, 0, 0) call; the bind for index 1 makes the same
 * setStreamState call on the same link, and the vt[0x880] query's side effects
 * (if any) are NOT known. Both are disclosed in the journal.
 *
 * Gates, in order: the hook must read the object (selfOk), the index must be
 * 0 (otherwise the original runs untouched), -rbgpudalsolo must be armed, the
 * bind (-rbgpudalbind) must be armed (otherwise nothing binds the monitor at
 * all), the OS row must claim the bind bytes, and the function's own bytes must
 * hash to the 25G342 value. Every refusal is a code (rule 14), published as
 * `solo_why`. Freestanding: the kext and the hosttest share this file.
 */
#ifndef RB_DALSOLO_H
#define RB_DALSOLO_H

#include <stdint.h>

#define RB_DALSOLO_IDX0          0u
/* What the skipped hook returns. The original always returns 0 (see above). */
#define RB_DALSOLO_SKIP_RET      0u

/* Codes. OK means the original body was skipped. NOT_IDX0 is not a refusal:
 * the original runs exactly as it does without the arg. */
#define RB_DALSOLO_OK            0u
#define RB_DALSOLO_W_SELF        1u   /* framebuffer pointer unusable        */
#define RB_DALSOLO_W_NOT_IDX0    2u   /* index is not 0: nothing to skip     */
#define RB_DALSOLO_W_NOT_ARMED   3u   /* -rbgpudalsolo absent                */
#define RB_DALSOLO_W_NO_BIND     4u   /* -rbgpudalbind absent                */
#define RB_DALSOLO_W_OS          5u   /* rb_osver row does not claim the bind */
#define RB_DALSOLO_W_FNHASH      6u   /* function bytes are not 25G342       */

/* Stage 1, before the original is called. Every argument is a fact the caller
 * has already read. The index is only meaningful when selfOk is 1. */
static inline uint32_t rb_dalsolo_pre(int selfOk, uint32_t idx, int armed,
                                      int bindArmed, int osOk, int fnOk)
{
    if (!selfOk)                      return RB_DALSOLO_W_SELF;
    if (idx != RB_DALSOLO_IDX0)       return RB_DALSOLO_W_NOT_IDX0;
    if (!armed)                       return RB_DALSOLO_W_NOT_ARMED;
    if (!bindArmed)                   return RB_DALSOLO_W_NO_BIND;
    if (!osOk)                        return RB_DALSOLO_W_OS;
    if (!fnOk)                        return RB_DALSOLO_W_FNHASH;
    return RB_DALSOLO_OK;
}

/* Whether the original body is skipped: true only for the OK code. */
static inline int rb_dalsolo_skips(uint32_t code)
{
    return code == RB_DALSOLO_OK;
}

#endif /* RB_DALSOLO_H */
