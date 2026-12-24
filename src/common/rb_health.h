/* rb_health.h - 3bnd-ed: when a HELD boot sentinel may clear.
 *
 * The sentinel's hold (3ret-e) keeps the latch set for a whole boot whenever an
 * experiment that can crawl is armed: -rbgpudaldmub, -rbgpudmubfw, -rbgpudalfb.
 * Only a boot that reaches the desktop and then clears by hand is ever followed
 * by an armed boot. Left alone, the hold made every boot of the board's working
 * set stock, because nothing cleared it. That is the trap this header removes.
 *
 * The criterion (picked, and justified in journal 3bnd-ed):
 *   1. The accelerator attached, and the boot then ran RB_HEALTH_AFTER_MS more.
 *      Attach alone is what 3rgr showed to be not survival (the machine died
 *      0.3 s after it); three minutes is long enough for a crawl to show.
 *   2. The panel is still SCANNING: OTG0's frame counter moved by at least
 *      RB_HEALTH_MIN_FRAMES over the last RB_HEALTH_POLL_MS. 300 frames in 30 s
 *      is a 10 Hz floor, which no working panel goes below. A hung display
 *      scans nothing, so its counter stands still. The counter is read at each
 *      poll, so this is a delta on a monotonic value (rule 31), not a level.
 * What it does NOT prove: that composition is fast. A desktop that scans and
 * repaints slowly passes. That residual is the one 3ret-e was written against,
 * and it is accepted here, with the manual release left in place.
 *
 * Failure direction: a boot that never attaches, never reaches the window, or
 * whose counter cannot be read never passes, so its latch stays set and the NEXT
 * boot comes up stock. A boot that hangs inside the window does the same.
 *
 * Pure and freestanding: shared by the plugin and tools/hosttest/board_test.c. */
#ifndef RB_HEALTH_H
#define RB_HEALTH_H

#include <stdint.h>

#define RB_HEALTH_POLL_MS    30000u   /* the poll interval                    */
#define RB_HEALTH_AFTER_MS  180000u   /* alive this long after the attach     */
#define RB_HEALTH_MIN_FRAMES   300u   /* OTG0 frames per poll interval (10 Hz) */
#define RB_HEALTH_UNREAD   0xffffffffu
/* OTG0_OTG_STATUS_FRAME_COUNT, as a DWORD index (rb_poke_tbl.h names it 0x0500c). */
#define RB_HEALTH_OTG0_FC_DW 0x0500cu

/* 1 if this poll passes.
 *   elapsed_ms  - ms since the accelerator attached (0 before it)
 *   cur, prev   - OTG0 frame counter now, and at the previous passing-or-not
 *                 readable poll; RB_HEALTH_UNREAD if it could not be read
 *   have_prev   - 1 once a readable prev exists
 * The delta is masked to 16 bits: the counter width is not pinned down, and a
 * 16-bit mask keeps a 300-frame window correct under either width. */
static inline int rb_health_pass(uint32_t elapsed_ms, uint32_t cur,
                                 uint32_t prev, int have_prev)
{
    if (elapsed_ms < RB_HEALTH_AFTER_MS) {
        return 0;
    }
    if (!have_prev || cur == RB_HEALTH_UNREAD || prev == RB_HEALTH_UNREAD) {
        return 0;
    }
    return ((cur - prev) & 0xffffu) >= RB_HEALTH_MIN_FRAMES;
}

/* 3bnd-ho: an orderly restart or shut down also ends a boot well. A panic or a
 * forced power off sends no notice, so those still leave the latch set.
 * Asked for, not timed: the accelerator attached and OTG0 has scanned since
 * the baseline read (taken at the attach, or at the first readable poll).
 * This shows the display was refreshing, not that the picture was right. */
static inline int rb_health_shutdown_ok(int attached, uint32_t base, uint32_t cur)
{
    if (!attached || base == RB_HEALTH_UNREAD || cur == RB_HEALTH_UNREAD) {
        return 0;
    }
    return ((cur - base) & 0xffffu) >= RB_HEALTH_MIN_FRAMES;
}

#endif /* RB_HEALTH_H */
