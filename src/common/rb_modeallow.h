/* SPDX-License-Identifier: MIT */
/* rb_modeallow.h - 3bi: -rbgpumodeallow, the mode-validation refusal override.
 *
 * Pure logic, shared by the plugin and hosttest (tools/hosttest/modeallow_test.c).
 *
 * The route is AMDRadeonX6000_AmdAgdcServices::notifyModeValidation(u32 idx,
 * AmdDetailedTimingInformation*, AmdFbDisplayPath*). Its only caller is
 * AmdRadeonFramebuffer::validateDetailedTiming (build/re/fb.dis, call at
 * 0xbf9c449). The refusal code 0xe00002e6 is returned on the jump-table case
 * for policy reply 1 (0xbf55e5f). That path writes nothing back to the timing
 * struct, so the caller's struct is the one it built. Returning 0 there makes
 * validateDetailedTiming go on to its own checks (getDisplayInfoForTiming and
 * the rest). Any other value passes unchanged.
 *
 * The hook only stages. It never allocates, logs or publishes.
 */
#ifndef RB_MODEALLOW_H
#define RB_MODEALLOW_H

#include <stdint.h>

#define RB_MODEALLOW_REFUSED    0xe00002e6u   /* kIOReturnUnsupportedMode */
#define RB_MODEALLOW_TALLY      8u            /* distinct return values kept */

typedef struct {
    uint32_t calls;                 /* offers, saturating */
    uint32_t refused;               /* the original returned REFUSED */
    uint32_t changed;               /* the returned value differs from the original */
    uint32_t last_ret;              /* the original's value on the newest call */
    uint32_t t_n;                   /* distinct return values kept, <= TALLY */
    uint32_t t_ret[RB_MODEALLOW_TALLY];
    uint32_t t_cnt[RB_MODEALLOW_TALLY];
    uint32_t t_other;               /* calls whose value found no free tally slot */
} rb_modeallow_t;

/* The value the hook returns. armed 0 passes the original through. */
static inline uint32_t rb_modeallow_result(int armed, uint32_t orig)
{
    if (armed && orig == RB_MODEALLOW_REFUSED)
        return 0u;
    return orig;
}

/* Count one call. orig is the original's return, out what the hook returned. */
static inline void rb_modeallow_note(rb_modeallow_t *st, uint32_t orig, uint32_t out)
{
    uint32_t i;
    if (st == 0)
        return;
    if (st->calls != 0xffffffffu)
        st->calls++;
    st->last_ret = orig;
    if (orig == RB_MODEALLOW_REFUSED && st->refused != 0xffffffffu)
        st->refused++;
    if (out != orig && st->changed != 0xffffffffu)
        st->changed++;
    for (i = 0u; i < st->t_n; i++) {
        if (st->t_ret[i] == orig) {
            if (st->t_cnt[i] != 0xffffffffu)
                st->t_cnt[i]++;
            return;
        }
    }
    if (st->t_n < RB_MODEALLOW_TALLY) {
        st->t_ret[st->t_n] = orig;
        st->t_cnt[st->t_n] = 1u;
        st->t_n++;
        return;
    }
    if (st->t_other != 0xffffffffu)
        st->t_other++;
}

#endif /* RB_MODEALLOW_H */
