/* rb_digfe.h - 3bnd-ae: -rbgpudigfe DIG2 front-end bring-up. Pure logic, shared by
 * the plugin and hosttest (tools/hosttest/digfe_test.c).
 *
 * Journal 3bnd-aq: on the same DIG2 path, Linux's running values are
 *   SYMCLKC_CLOCK_ENABLE (0x162, BASE_IDX 1)  0x221 (ours during training: 0x200)
 *   DIG2_DIG_BE_CNTL     (0x5770)             0x20000400 (ours during training: 0x0)
 * Field layout from Linux v6.6 dcn_3_1_2_sh_mask.h (fetched to the scratchpad,
 * not vendored):
 *   SYMCLKC_CLOCK_ENABLE: bit 0 SYMCLKC_CLOCK_ENABLE, bit 4 SYMCLKC_FE_FORCE_EN,
 *                         bits 8..10 SYMCLKC_FE_FORCE_SRC (value 2 = 0x200).
 *                         Bit 5 (0x20) is named by no field in that header; it
 *                         is part of Linux's 0x221 and is written as Linux does.
 *   DIG2_DIG_BE_CNTL:     bits 8..14 DIG_FE_SOURCE_SELECT, one-hot per front end;
 *                         bit 10 is front end 2 = DIG2.
 *
 * What it does, and only this, at a DP2 trigger write the allowlist passes (the same
 * trigger as 3bnd-y, rb_digen.h):
 *   1. SYMCLKC_CLOCK_ENABLE: value = (cur & ~0x700) | 0x221. Clock enable on, FE
 *      source field set to DIG2. Bits outside 0x721 are never changed.
 *   2. DIG2_DIG_BE_CNTL: value = cur | 0x400. Only bit 10 is added.
 * Each is a read, then a write only if the value differs, then a read-back that
 * must match the bits in the mask.
 *
 * What it never does: write a register other than 0x162 or 0x5770 (SYMCLKA/B/D,
 * DIG0 0x5570, DIG1 0x5670, DIG2 BE_EN 0x5771, anything in the pipe or panel
 * block is refused here by name); clear a bit outside its field; act when
 * disarmed (-rbgpudigfe, which needs -rbgpudaldig2 and rbgpudalenc=) or when the
 * DAL self pointer is not a kalloc address.
 */
#ifndef RB_DIGFE_H
#define RB_DIGFE_H

#include <stdint.h>

#include "rb_dcn_addr.h"
#include "rb_digen.h"   /* the trigger predicate and gate shared with 3bnd-y */

/* Absolute dwords. */
#define RB_DIGFE_SYMCLKC_DW   0x0162u   /* SYMCLKC_CLOCK_ENABLE: 0xc0 + 0xa2 (BASE_IDX 1) */
#define RB_DIGFE_BE_CNTL_DW   0x5770u   /* DIG2_DIG_BE_CNTL:     0x34c0 + 0x22b0 */

#define RB_DIGFE_SYMCLKC_VAL   0x221u   /* Linux running value                     */
#define RB_DIGFE_SYMCLKC_SRC   0x700u   /* FE_FORCE_SRC, bits 8..10                */
#define RB_DIGFE_SYMCLKC_SRC2  0x200u   /* FE_FORCE_SRC = 2 (DIG2)                 */
#define RB_DIGFE_SYMCLKC_MASK  0x721u   /* bits this feature may set or change     */
#define RB_DIGFE_BE_FE2        0x400u   /* DIG_FE_SOURCE_SELECT bit 10 = FE 2      */
#define RB_DIGFE_BE_MASK       0x400u

/* Only the two registers above are ever written (rule 48: pinned in hosttest). */
static inline int rb_digfe_target_ok(uint32_t dw)
{
    return dw == RB_DIGFE_SYMCLKC_DW || dw == RB_DIGFE_BE_CNTL_DW;
}

/* The value to write for SYMCLKC, from the read. Clears only FE_FORCE_SRC, then
 * sets Linux's 0x221. */
static inline uint32_t rb_digfe_symclk_value(uint32_t cur)
{
    return (cur & ~RB_DIGFE_SYMCLKC_SRC) | RB_DIGFE_SYMCLKC_VAL;
}

/* The value to write for DIG2_DIG_BE_CNTL, from the read. Only adds bit 10. */
static inline uint32_t rb_digfe_be_value(uint32_t cur)
{
    return cur | RB_DIGFE_BE_FE2;
}

typedef struct {
    uint32_t checks;     /* triggers that passed the gate                          */
    uint32_t noself;     /* triggers with no usable self pointer                   */
    uint32_t last_trig;  /* last trigger dword                                     */
    uint32_t last_ms;    /* uptime ms of the last trigger                          */
    /* SYMCLKC_CLOCK_ENABLE */
    uint32_t sym_already, sym_reads_bad, sym_sets, sym_fail;
    uint32_t sym_before, sym_after;
    /* DIG2_DIG_BE_CNTL */
    uint32_t be_already, be_reads_bad, be_sets, be_fail;
    uint32_t be_before, be_after;
} rb_digfe_t;

/* Called with the read of one register at a gated trigger. Returns 1 when the
 * caller must write `want` and read back. `before` is always the read. */
static inline uint32_t rb_digfe_plan(uint32_t *already, uint32_t *reads_bad,
                                     uint32_t *before, uint32_t *after,
                                     uint32_t cur, uint32_t want)
{
    *before = cur;
    if (cur == RB_DIGEN_NO_READ) {
        (*reads_bad)++;
        *after = cur;
        return 0u;
    }
    if (want == cur) {
        (*already)++;
        *after = cur;
        return 0u;
    }
    return 1u;
}

/* Called after the write and its read-back. A read-back that does not show the
 * mask bits as written is a failure. */
static inline void rb_digfe_note_set(uint32_t *sets, uint32_t *fail, uint32_t *after,
                                     uint32_t want, uint32_t mask, uint32_t back)
{
    (*sets)++;
    *after = back;
    if (back == RB_DIGEN_NO_READ || (back & mask) != (want & mask))
        (*fail)++;
}

static inline void rb_digfe_note_noself(rb_digfe_t *st)
{
    st->noself++;
}

#endif /* RB_DIGFE_H */
