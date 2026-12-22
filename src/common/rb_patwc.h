/* rb_patwc.h - 3bnd-gt: write-combining on AMD hackintoshes without a config
 * edit.
 *
 * The Algrey/Zormeister "Fix PAT" CPU patch replaces the body of XNU's
 * mtrr_update_action with
 *
 *   b8 06 01 07 00   mov $0x00070106, %eax
 *   ba 06 01 07 00   mov $0x00070106, %edx     PA6 = 07 (UC-)
 *
 * and XNU uses PAT entry 6 for write-combined mappings, so all of them are
 * uncached (3bnd-gk: 220 MB/s against 40000). Changing that one byte to 01 (WC)
 * and running XNU's own pat_init() on every CPU does what `efi.sh patwc on`
 * does, at boot. The patch names no function, so it also lands in pat_init;
 * both copies are changed (3bnd-gv). Anything else in that spot - no patch, another patch, already
 * fixed - is left alone. Pure C, shared with tools/hosttest. */
#ifndef RB_PATWC_H
#define RB_PATWC_H

#include <stdint.h>

#define RB_PATWC_LEN   10u
#define RB_PATWC_BYTE  8u      /* 07 -> 01 */
#define RB_PATWC_SPAN  0x400u  /* from _mtrr_update_all_cpus; the action is at +0xb0 */
#define RB_PATWC_INIT_SPAN 0x100u  /* from _pat_init (3bnd-gv): the second copy */

enum { RB_PATWC_NONE = 0, RB_PATWC_BROKEN = 1, RB_PATWC_FIXED = 2 };

/* Exactly one occurrence of the patch, broken or already fixed, else NONE. */
static inline int rb_patwc_find(const uint8_t *p, uint32_t len, uint32_t *off)
{
    static const uint8_t k[RB_PATWC_LEN] = {
        0xb8, 0x06, 0x01, 0x07, 0x00, 0xba, 0x06, 0x01, 0x07, 0x00,
    };
    int kind = RB_PATWC_NONE;
    for (uint32_t i = 0; i + RB_PATWC_LEN <= len; i++) {
        uint32_t j = 0;
        while (j < RB_PATWC_LEN && (p[i + j] == k[j] || (j == RB_PATWC_BYTE && p[i + j] == 0x01)))
            j++;
        if (j != RB_PATWC_LEN)
            continue;
        if (kind != RB_PATWC_NONE)
            return RB_PATWC_NONE;
        kind = p[i + RB_PATWC_BYTE] == 0x07 ? RB_PATWC_BROKEN : RB_PATWC_FIXED;
        *off = i;
    }
    return kind;
}

#endif /* RB_PATWC_H */
