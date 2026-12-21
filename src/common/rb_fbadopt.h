/* 3bnd-dd: found_framebuffer timing recorder (src/common/rb_fbadopt.h).
 *
 * The 2ct hook on IOAccelDisplayMachine::found_framebuffer records the first
 * RB_FBADOPT_CAP calls: the uptime in ms, the machine's pipe count before the
 * call, whether the call was forwarded to Apple, and Apple's return. One uint64
 * per call, staged as diag keys fbadopt_1..fbadopt_4. Recording only: the hook
 * forwards exactly what it forwarded before.
 *
 * Layout: bit 0 passed (1 = forwarded to Apple), bit 1 Apple returned true,
 *         bits 4..7 pipe count before the call (clamped to 15),
 *         bits 16..47 uptime in ms.
 */
#ifndef RB_FBADOPT_H
#define RB_FBADOPT_H

#include <stdint.h>

#define RB_FBADOPT_CAP     4u
#define RB_FBADOPT_CNT_MAX 15u

static inline int rb_fbadopt_wants(uint32_t slot) {
    return slot < RB_FBADOPT_CAP;
}

static inline uint64_t rb_fbadopt_pack(uint32_t ms, uint32_t cnt_before,
                                       int passed, int ret) {
    uint64_t v = 0;
    if (passed) v |= 1ull;
    if (ret)    v |= 2ull;
    uint32_t c = cnt_before > RB_FBADOPT_CNT_MAX ? RB_FBADOPT_CNT_MAX : cnt_before;
    v |= (uint64_t)c << 4;
    v |= (uint64_t)ms << 16;
    return v;
}

static inline uint32_t rb_fbadopt_ms(uint64_t v) {
    return (uint32_t)(v >> 16);
}

static inline uint32_t rb_fbadopt_cnt(uint64_t v) {
    return (uint32_t)((v >> 4) & 0xfu);
}

static inline int rb_fbadopt_passed(uint64_t v) {
    return (int)(v & 1u);
}

static inline int rb_fbadopt_ret(uint64_t v) {
    return (int)((v >> 1) & 1u);
}

/* 3bnd-ff: early framebuffer adoption probe (IOGraphicsAccelerator2::requestProbe(1)).
 *
 * IOFramebuffer::probeAccelerator() (25G342 IOGraphicsFamily 0x14cf54e2) sets bit 2
 * of IOFBController+0x1b3 BEFORE checking for an IOAccelerator on IGPU. When
 * ATY,Belknap@0..4 publish before AMDNavi21GraphicsAccelerator (boot 774: 12473 vs
 * 12741 ms), AppleGPUWrangler's message(0xe0016002) runs probeAccelerator() early,
 * finds no accelerator, and leaves bit 2 stuck on AmdRadeonControllerNavi21's shared
 * IOFBController. WindowServer then opens FB 1..5 of 6 with framebufferCount == 0
 * (0x2002 / "Unable to find display pipe for IOFB service"); RBAMDFramebuffer (FB 6,
 * separate IOFBController) finally calls requestProbe(1) 28 ms too late.
 *
 * Decision logic only: waits until BOTH RBAMDFramebuffer (preserving panel index 0)
 * and at least one external AMDRadeonX6000_AmdRadeonFramebuffer exist on IGPU, then
 * requests accelerator->requestProbe(1) until displayMachine->getFramebufferCount()
 * reaches RB_FBADOPT_PROBE_GOAL (2) or RB_FBADOPT_PROBE_MAX attempts run.
 */
#define RB_FBADOPT_PROBE_GOAL 2u
#define RB_FBADOPT_PROBE_MAX  12u

enum rb_fbadopt_probe_why {
    RB_FBADOPT_PROBE_OK        = 0u, /* adopted >= RB_FBADOPT_PROBE_GOAL                  */
    RB_FBADOPT_PROBE_DISARMED  = 1u, /* stock, no -rbgpudisplaypipe, or no agdcext/pipetry */
    RB_FBADOPT_PROBE_NOACCEL   = 2u, /* accelerator absent or class size too small         */
    RB_FBADOPT_PROBE_BADDM     = 3u, /* displayMachine absent or class size too small      */
    RB_FBADOPT_PROBE_WAITPAN   = 4u, /* waiting for RBAMDFramebuffer (keeps panel index 0) */
    RB_FBADOPT_PROBE_WAITEXT   = 5u, /* waiting for AMDRadeonX6000_AmdRadeonFramebuffer    */
    RB_FBADOPT_PROBE_CALLED    = 6u, /* requestProbe(1) called; readback still below goal  */
    RB_FBADOPT_PROBE_EXHAUSTED = 7u  /* reached RB_FBADOPT_PROBE_MAX without reaching goal */
};

struct rb_fbadopt_probe_st {
    uint32_t armed;
    uint32_t done;
    uint32_t calls;
    uint32_t fbs;
    uint32_t last_ret;
    uint32_t why;
};

static inline int rb_fbadopt_probe_arm(int stock, int displaypipe, int agdcext) {
    if (stock != 0) return 0;
    if (displaypipe == 0) return 0;
    if (agdcext == 0) return 0;
    return 1;
}

static inline void rb_fbadopt_probe_init(struct rb_fbadopt_probe_st *s, int armed) {
    if (!s) return;
    s->armed = (armed != 0) ? 1u : 0u;
    s->done = 0u;
    s->calls = 0u;
    s->fbs = 0u;
    s->last_ret = 0u;
    s->why = s->armed ? RB_FBADOPT_PROBE_NOACCEL : RB_FBADOPT_PROBE_DISARMED;
}

/* Decide whether the caller should invoke accelerator->requestProbe(1) now.
 * Returns 1 iff the caller must call requestProbe(1) and then report the
 * readback via rb_fbadopt_probe_after(). Does not burn an attempt while
 * waiting for accel, displayMachine, panel, or external framebuffer. */
static inline int rb_fbadopt_probe_decide(struct rb_fbadopt_probe_st *s,
                                          int accel_ok, int dm_ok,
                                          uint32_t fb_count,
                                          int panel_present, int ext_present) {
    if (!s) return 0;
    if (s->armed == 0u) {
        s->why = RB_FBADOPT_PROBE_DISARMED;
        return 0;
    }
    if (s->done != 0u) return 0;
    if (accel_ok == 0) {
        s->why = RB_FBADOPT_PROBE_NOACCEL;
        return 0;
    }
    if (dm_ok == 0) {
        s->why = RB_FBADOPT_PROBE_BADDM;
        return 0;
    }
    s->fbs = fb_count;
    if (fb_count >= RB_FBADOPT_PROBE_GOAL) {
        s->done = 1u;
        s->why = RB_FBADOPT_PROBE_OK;
        return 0;
    }
    if (s->calls >= RB_FBADOPT_PROBE_MAX) {
        s->done = 1u;
        s->why = RB_FBADOPT_PROBE_EXHAUSTED;
        return 0;
    }
    if (panel_present == 0) {
        s->why = RB_FBADOPT_PROBE_WAITPAN;
        return 0;
    }
    if (ext_present == 0) {
        s->why = RB_FBADOPT_PROBE_WAITEXT;
        return 0;
    }
    return 1;
}

static inline void rb_fbadopt_probe_after(struct rb_fbadopt_probe_st *s,
                                          uint32_t kr, uint32_t fb_count_after) {
    if (!s) return;
    if (s->calls != 0xffffffffu) s->calls++;
    s->last_ret = kr;
    s->fbs = fb_count_after;
    if (fb_count_after >= RB_FBADOPT_PROBE_GOAL) {
        s->done = 1u;
        s->why = RB_FBADOPT_PROBE_OK;
    } else if (s->calls >= RB_FBADOPT_PROBE_MAX) {
        s->done = 1u;
        s->why = RB_FBADOPT_PROBE_EXHAUSTED;
    } else {
        s->why = RB_FBADOPT_PROBE_CALLED;
    }
}

#endif /* RB_FBADOPT_H */
