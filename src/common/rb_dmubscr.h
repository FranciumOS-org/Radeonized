/* rb_dmubscr.h - a read-only survey of DMCUB_SCRATCH0..15 (the pre-OS
 * firmware's own scratch words), and the one judgement made on them.
 *
 * READ-ONLY. No setter, no write, no GPINT, no command. The kext reads each
 * word once per sample from the same segment-2 base that DMCUB_SCRATCH7 has
 * been read from since 275 (rb_dmub.h), and publishes it raw.
 *
 * WHY. 660m-Metal (a GPL-2.0 sibling project that has the USB-C external
 * display working on this silicon) sets DMCUB_SCRATCH14 bit 10
 * (sel_mux_phy_c_d_phy_f_g) and bit 6 (z10_disable) in the boot options
 * before it releases DMCUB reset. This tree never reads SCRATCH14, so it does
 * not know what the running firmware holds there. This file lets one boot say.
 *
 * WHAT IS NOT HERE. No bit decoding. dmub_cmd.h, which defines
 * `union dmub_fw_boot_options`, is not in third_party/linux-ref or
 * docs/linux-ref in this tree, so no bit position is established and none is
 * published. Raw words only (rule 26: never decode from memory).
 *
 * RULE 14 AND RULE 19. An unreadable aperture reads 0xFFFFFFFF and a cleared
 * one reads 0; neither is data. rb_dmubscr_ok() refuses both, and
 * rb_dmubscr_publish_ok() refuses everything when the sample did not run at
 * all, so "not sampled" and "dead" are never the same published 0.
 */

#ifndef RB_DMUBSCR_H
#define RB_DMUBSCR_H

#include <stdint.h>
#include "rb_dmub.h"

/* SCRATCH0..15. There is no SCRATCH16 in any header in third_party/linux-ref
 * (script-checked). */
#define RB_DMUBSCR_COUNT   16u

/* The word the GPINT probe read as SCRATCH7 on boots 276 and 433:
 * 4.0.15.47 read as the four bytes of the version, and this file's own
 * positive control. Not an interpretation of the word. */
#define RB_DMUBSCR_KNOWN_S7  0x04001547u
#define RB_DMUBSCR_ALL_ONES  0xFFFFFFFFu

/* Is i a SCRATCH index this survey may read? */
static inline int rb_dmubscr_index_ok(unsigned i)
{
    return i < RB_DMUBSCR_COUNT;
}

/* The dword offset of SCRATCH i, on the same base as every other RB_DMUB_DW_*.
 * Contiguous: the hosttest pins each RB_DMUB_DW_SCRATCHn to 0x01e3 + n, and
 * refuses an out-of-range index by returning 0 (never a real offset). */
static inline uint32_t rb_dmubscr_dw(unsigned i)
{
    if (!rb_dmubscr_index_ok(i)) { return 0u; }
    return RB_DMUB_DW_SCRATCH0 + i;
}

/* Is SCRATCH7 in this sample a word that means something? Accepts the known
 * word, and otherwise any word that is neither 0 nor all-ones.
 *
 * NOTE: the known-word term is REDUNDANT with the other two - 0x04001547 is
 * non-zero and not all-ones. It is kept because the spec names it; the
 * break-it sweep says whether removing it changes any answer. */
static inline int rb_dmubscr_ok(uint32_t s7)
{
    if (s7 == RB_DMUBSCR_KNOWN_S7) { return 1; }
    return s7 != 0u && s7 != RB_DMUBSCR_ALL_ONES;
}

/* The published OK bit. A sample that did not run is 0 whatever the word
 * says - a stale or zero word from a sample that never happened is not data. */
static inline int rb_dmubscr_publish_ok(int sampled, uint32_t s7)
{
    if (!sampled) { return 0; }
    return rb_dmubscr_ok(s7);
}

#endif /* RB_DMUBSCR_H */
