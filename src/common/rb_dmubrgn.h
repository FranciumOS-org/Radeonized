/* rb_dmubrgn.h - 3bnd-fx: -rbgpudmubmove, Apple's DMCUB region out of the boot
 * picture.
 *
 * Apple's AmdDeviceMemoryManagerNavi2::intializeReservedVram maps selector 0xe
 * (the DMCUB region: VBIOS copy, inbox, outbox, trace) at VRAM offset 4 MB, size
 * 1 MB. The GOP console picture is VRAM 0 .. 0x7E9000 (1920x1080, pitch 7680),
 * so the DAL's writes there show as noise and black lines at screen rows
 * 632-650 from DAL start until the desktop replaces the console.
 *
 * Two halves, both event-driven (no delay):
 *   - the offset immediate in intializeReservedVram goes from 4 MB to 9 MB;
 *   - Apple's permanent NDRV reservation grows from 5 MB to 10 MB (the second,
 *     temporary one starts above it), so the allocator never hands out 9 MB.
 *
 * Pure C, shared by the plugin and tools/hosttest. */
#ifndef RB_DMUBRGN_H
#define RB_DMUBRGN_H

#include <stdint.h>

#define RB_DMUBRGN_STOCK       0x00400000u
#define RB_DMUBRGN_MOVED       0x00900000u
#define RB_DMUBRGN_SIZE        0x00100000u
#define RB_DMUBRGN_RING_OFF    0x000aae00u  /* CW4 = INBOX1, inside the region */
#define RB_DMUBRGN_NDRV1       0x00500000ull
#define RB_DMUBRGN_NDRV1_WIDE  0x00a00000ull
#define RB_DMUBRGN_NDRV2       0x0a000000ull

/* intializeReservedVram + 0x73:
 *   movl $0x400000,%edx ; movl $0x100000,%ecx ; movq %r14,%rdi ; movl $0xe,%esi */
#define RB_DMUBRGN_SITE        0x73u
#define RB_DMUBRGN_SITE_LEN    18u
#define RB_DMUBRGN_IMM         (RB_DMUBRGN_SITE + 1u)  /* 4 bytes, the offset */

enum {
    RB_DMUBRGN_OK    = 1,
    RB_DMUBRGN_OFF   = 2,  /* not armed */
    RB_DMUBRGN_NOSYM = 3,  /* symbol not found or outside the kext */
    RB_DMUBRGN_BYTES = 4,  /* the site is not the measured instruction run */
    RB_DMUBRGN_WRITE = 5,  /* kernel write refused or readback differs */
};

/* The region's VRAM offset this boot. RB_DMUBRGN_MOVED only after the patch has
 * been written and read back. One translation unit per binary uses this. */
static uint64_t rb_dmubrgn_base = RB_DMUBRGN_STOCK;

/* `fn` is intializeReservedVram, `avail` the readable bytes from it. */
static inline uint32_t rb_dmubrgn_check(const uint8_t *fn, uint64_t avail, int armed)
{
    static const uint8_t want[RB_DMUBRGN_SITE_LEN] = {
        0xba, 0x00, 0x00, 0x40, 0x00, 0xb9, 0x00, 0x00, 0x10, 0x00,
        0x4c, 0x89, 0xf7, 0xbe, 0x0e, 0x00, 0x00, 0x00,
    };
    unsigned i;

    if (!armed)
        return RB_DMUBRGN_OFF;
    if (!fn || avail < RB_DMUBRGN_SITE + RB_DMUBRGN_SITE_LEN)
        return RB_DMUBRGN_NOSYM;
    for (i = 0; i < RB_DMUBRGN_SITE_LEN; i++)
        if (fn[RB_DMUBRGN_SITE + i] != want[i])
            return RB_DMUBRGN_BYTES;
    return RB_DMUBRGN_OK;
}

/* reserveNDRVSpace's two reservations (originator 0). Returns 1 when the first
 * was widened, 2 when the second was moved up, 0 when untouched. Keyed on the
 * feature being armed, not on the patch having landed: the accelerator may
 * reserve before or after the framebuffer loads, and a 10 MB reservation with
 * the region unmoved costs only the memory.
 * 3bnd-gr: `perm_end` is how far the permanent reservation must reach (the DMCUB
 * region, the cursor buffers, or both); 0 or <= 5 MB leaves Apple's alone. */
static inline int rb_dmubrgn_resv(uint64_t perm_end, int originator, uint64_t vram_base,
                                  uint64_t *off, uint64_t *size)
{
    if (perm_end <= RB_DMUBRGN_NDRV1 || originator != 0 || !off || !size || !vram_base)
        return 0;
    if (*off == vram_base && *size == RB_DMUBRGN_NDRV1) {
        *size = perm_end;
        return 1;
    }
    if (*off == vram_base + RB_DMUBRGN_NDRV1 && *size == RB_DMUBRGN_NDRV2) {
        *off = vram_base + perm_end;
        return 2;
    }
    return 0;
}

#endif /* RB_DMUBRGN_H */
