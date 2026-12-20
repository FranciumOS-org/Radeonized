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

#endif /* RB_FBADOPT_H */
