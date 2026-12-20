/* rb_boardid.h - 3bnd-ee: the board identity, decided at the first moment a
 * board token is consulted.
 *
 * WHY. The plugin's first board consult is pluginStart -> RGPU::init() (the
 * `-rbgpudal` read in kern_start.cpp), which runs at kext start, before the
 * IOPCIDevice nodes exist. The old answer walked the IORegistry there, found no
 * GPU, and cached the 0 for the whole boot (3bnd-ed: board_ok=0 board_gpus=0 on
 * boot 755, while the GPU node carried 1002:1681 / 1043:14c3 once booted).
 *
 * TWO SOURCES, ONE RULE, IN BOTH KEXTS (rule 38).
 *   1. The IORegistry (IOPCIDevice nodes). Used whenever it already holds a
 *      1002:1681 function. This is the measured path and the one the
 *      framebuffer has always used.
 *   2. PCI configuration space through the legacy 0xCF8/0xCFC ports, a bounded
 *      scan of every bus, device and function. It needs no IOKit publication,
 *      so it answers at kext start. It runs only when the registry has no
 *      1002:1681 yet. Config space exists from power-on, and firmware sets the
 *      subsystem words, so the answer does not depend on when IOKit publishes.
 *
 * NO WAIT. Nothing here sleeps or blocks. The scan is a fixed loop of at most
 * 256 * 32 * 8 config reads. Waiting on IOKit (waitForMatchingService) was the
 * other option; it was not taken because pluginStart runs inside
 * lilu.requestAccess(), so a wait there would hold a lock across kext start.
 *
 * NEGATIVES ARE NOT CACHED UNLESS A 1002:1681 WAS SEEN. A scan that finds no GPU
 * gives "no board" for that consult only, and the next consult scans again.
 * Caching it would reproduce the 3bnd-ed bug. A GPU that is seen with the wrong
 * subsystem is a real negative and is cached.
 *
 * PURE. No kernel calls, no allocation. The kexts supply the registry walk and
 * the port read (rb_cfg_read_fn); hosttest supplies a simulated config space.
 *
 * BREAK-IT GUARDS (rule 48), one per guard, labels cited in boardid_test.c:
 *   B1  the config address is bus<<16 | dev<<11 | fn<<8 | (off & 0xFC), bit 31 set.
 *   B2  a vendor word of 0xFFFF or 0 is an absent function, never a GPU.
 *   B3  only 1002:1681 counts, and it must be the vendor AND device words.
 *   B4  a GPU is matched with rb_board_match (subsystem included).
 *   B5  the scan reads functions 1..7 only when the function-0 header says
 *       multi-function (bit 23 of 0x0C).
 *   B6  the registry verdict wins when it saw a GPU; the config path is used
 *       only when the registry saw none.
 *   B7  no GPU seen by either source: not cacheable (no negative without a GPU).
 *   B8  a GPU seen with the wrong subsystem IS cacheable (a real negative).
 */
#ifndef RB_BOARDID_H
#define RB_BOARDID_H

#include <stdint.h>

#include "rb_defaults.h"

#define RB_BOARDID_ABSENT 0xFFFFFFFFu     /* a config read with no function behind it */

#define RB_BOARD_HOW_NONE     0u          /* no 1002:1681 seen by either source */
#define RB_BOARD_HOW_REGISTRY 1u          /* the IORegistry answered            */
#define RB_BOARD_HOW_CFG      2u          /* PCI config space answered          */

/* What one source saw: how many 1002:1681 functions, and whether any of them
 * carries the board's subsystem. */
typedef struct {
    uint32_t seen;
    int      match;
} rb_board_scan_t;

/* Feed one function's identity words (the low 16 bits of each are used). */
static inline void rb_board_scan_feed(rb_board_scan_t *s, uint32_t ven, uint32_t dev,
                                      uint32_t sven, uint32_t sdev)     /* B3, B4 */
{
    ven  &= 0xFFFFu;
    dev  &= 0xFFFFu;
    sven &= 0xFFFFu;
    sdev &= 0xFFFFu;
    if (ven == RB_BOARD_VENDOR && dev == RB_BOARD_DEVICE) {
        s->seen++;
        if (rb_board_match(ven, dev, sven, sdev)) {
            s->match = 1;
        }
    }
}

/* B1: the legacy configuration address for a dword at `off`. */
static inline uint32_t rb_pci_cfg_addr(uint32_t bus, uint32_t dev, uint32_t fn,
                                       uint32_t off)
{
    return 0x80000000u | ((bus & 0xFFu) << 16) | ((dev & 0x1Fu) << 11) |
           ((fn & 0x7u) << 8) | (off & 0xFCu);
}

/* Reads the dword at a configuration address. Returns RB_BOARDID_ABSENT when
 * there is no function (or the read could not be trusted). */
typedef uint32_t (*rb_cfg_read_fn)(void *ctx, uint32_t addr);

/* B2: a vendor word of 0 or 0xFFFF is no function. */
static inline int rb_board_vendor_absent(uint32_t id)
{
    const uint32_t v = id & 0xFFFFu;
    return v == 0u || v == 0xFFFFu;
}

/* The bounded configuration-space scan: buses 0..255, devices 0..31, and
 * functions 0..7 where the function-0 header is multi-function (B5). Reads the
 * subsystem word of each 1002:1681 it finds. At most 256*32 + 8*(present
 * devices) reads; no waits. */
static inline rb_board_scan_t rb_board_scan_cfg(rb_cfg_read_fn rd, void *ctx)
{
    rb_board_scan_t s;
    uint32_t bus, dev, fn, id, hdr, sub, nfn;

    s.seen  = 0;
    s.match = 0;
    for (bus = 0; bus < 256u; bus++) {
        for (dev = 0; dev < 32u; dev++) {
            id = rd(ctx, rb_pci_cfg_addr(bus, dev, 0, 0x00u));
            if (rb_board_vendor_absent(id)) {
                continue;
            }
            hdr = rd(ctx, rb_pci_cfg_addr(bus, dev, 0, 0x0Cu));
            nfn = ((hdr >> 23) & 1u) ? 8u : 1u;                  /* B5 */
            for (fn = 0; fn < nfn; fn++) {
                uint32_t fid = id;
                if (fn != 0) {
                    fid = rd(ctx, rb_pci_cfg_addr(bus, dev, fn, 0x00u));
                    if (rb_board_vendor_absent(fid)) {
                        continue;
                    }
                }
                if ((fid & 0xFFFFu) == RB_BOARD_VENDOR &&
                    ((fid >> 16) & 0xFFFFu) == RB_BOARD_DEVICE) {
                    sub = rd(ctx, rb_pci_cfg_addr(bus, dev, fn, 0x2Cu));
                    if (sub == RB_BOARDID_ABSENT) {
                        sub = 0;      /* seen, subsystem unreadable: no match */
                    }
                    rb_board_scan_feed(&s, fid, fid >> 16, sub, sub >> 16);
                }
            }
        }
    }
    return s;
}

/* The verdict for this boot. */
typedef struct {
    int      ok;          /* 1 = this board                                    */
    int      cacheable;   /* 1 = a GPU was seen, so the answer may be kept     */
    uint32_t how;         /* RB_BOARD_HOW_*                                    */
    uint32_t gpus;        /* 1002:1681 functions the deciding source saw       */
} rb_board_verdict_t;

/* B6, B7, B8: the one decision both kexts make, from the same two scans.
 * `cfg` is ignored when `reg` saw a GPU (the caller need not scan then). */
static inline rb_board_verdict_t rb_board_decide(rb_board_scan_t reg,
                                                 rb_board_scan_t cfg)
{
    rb_board_verdict_t v;

    if (reg.seen) {                                                  /* B6 */
        v.ok        = reg.match ? 1 : 0;
        v.cacheable = 1;                                             /* B8 */
        v.how       = RB_BOARD_HOW_REGISTRY;
        v.gpus      = reg.seen;
    } else if (cfg.seen) {
        v.ok        = cfg.match ? 1 : 0;
        v.cacheable = 1;                                             /* B8 */
        v.how       = RB_BOARD_HOW_CFG;
        v.gpus      = cfg.seen;
    } else {
        v.ok        = 0;
        v.cacheable = 0;                                             /* B7 */
        v.how       = RB_BOARD_HOW_NONE;
        v.gpus      = 0;
    }
    return v;
}

#endif /* RB_BOARDID_H */
