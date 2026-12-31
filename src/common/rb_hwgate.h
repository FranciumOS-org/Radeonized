/*
 * rb_hwgate.h - how long the accelerator is held back for HWLibs (3fxc, 3bnd-ik).
 *
 * The gate waits for an event, HWLibs patched. Giving up releases the
 * accelerator into the race it was held back from, so it does that only long
 * after any boot seen: 20 s was too short on #20, where HWLibs arrived later.
 */
#ifndef RB_HWGATE_H
#define RB_HWGATE_H

#include <stdint.h>

#define RB_HWGATE_FAST_MS  20000u   /* quick polling, and the trail marks */
#define RB_HWGATE_MAX_MS  120000u   /* under the sentinel's 180 s */
#define RB_HWGATE_STEP_MS     25u
#define RB_HWGATE_SLOW_MS    250u

/* The next poll interval after waiting this long; 0 = give up. */
static inline uint32_t rb_hwgate_step(uint32_t waited_ms)
{
    if (waited_ms >= RB_HWGATE_MAX_MS) { return 0u; }
    return waited_ms < RB_HWGATE_FAST_MS ? RB_HWGATE_STEP_MS : RB_HWGATE_SLOW_MS;
}

#endif /* RB_HWGATE_H */
