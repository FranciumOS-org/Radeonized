/* SPDX-License-Identifier: MIT */
#ifndef RB_DCN_ADDR_H
#define RB_DCN_ADDR_H

/* 3dcn-e: what to do with a register access Apple's dcn302 DAL makes on this
 * dcn312 chip - REDIRECT it, BLOCK it, or let it through.
 *
 * ABSOLUTE BAR5 DWORD ADDRESSES (3dcn-e correction). Disassembly of
 * AMDRadeonX6000Framebuffer (25G342) and hardware captures (3dpg, boot 163901)
 * established that AmdRegisterAccess::{hwReadReg32,readValidateReg32,writeReg32}
 * and AmdDalHelper::dalAtom{Read,Write}Register32 all pass absolute BAR5 dword
 * addresses (base[BASE_IDX] + offset) across all five DMU segments, NOT raw
 * BASE_IDX 2 offsets. `2pn`'s four early accesses (`0xd31, 0xde3, 0xde7, 0xde8`)
 * were actually BASE_IDX 1 / GC-band accesses, whereas DCN accesses observed in
 * boot 163901 are `0x3561` (`0x34c0 + 0xa1`), `0x3563`, `0x3572`, `0x501c`,
 * `0x5448..0x5453`, and `0x5dee`. So both `rb_dcn_remap.h` (298 entries) and
 * `rb_dcn_absdeny.h` (245 dangerous offsets) are keyed on absolute BAR5 dwords.
 *
 * Three outcomes:
 *   1. moved and destination exists in dcn312    -> REDIRECT (298)
 *   2. no destination and different register sits here -> BLOCK (73 of 245)
 *   3. otherwise                                 -> PASS
 *
 * Note `rb_dcn_deny.h` (`rb_dcn_is_denied`) stays untouched in relative BASE_IDX 2
 * units for `RBAMDFramebuffer` helpers (`HUBP`, `DMUB`, `Backlight`) and their
 * hosttests.
 */

#include <stdint.h>

#include "rb_dcn_remap.h"
#include "rb_dcn_absdeny.h"

#if !defined(RB_DCN_REMAP_ABSOLUTE) || !RB_DCN_REMAP_ABSOLUTE
#error "rb_dcn_addr.h requires absolute BAR5 dword remap table (RB_DCN_REMAP_ABSOLUTE == 1)"
#endif

#define RB_DCN_ACT_PASS     0u  /* same register here; let it through      */
#define RB_DCN_ACT_REDIRECT 1u  /* moved; *out holds the 3.1.2 offset      */
#define RB_DCN_ACT_BLOCK    2u  /* no destination and the offset is unsafe */
#define RB_DCN_ACT_UNTRANSLATABLE 3u /* units undeclared, or a misaligned byte
                                      * address - the question cannot be asked */

/* Absolute BAR5 dword addressing covers all DMU segments (0..4). */
#define RB_DCN_ADDR_BASE_IDX 2u

/* The 3.1.2 offset for a 3.0.2 one, or the input unchanged if it did not
 * move. `moved` distinguishes the two, so a caller cannot read "not in the
 * table" as "maps to itself" (rule 14). */
static inline uint32_t rb_dcn_off_312(uint32_t off302, int *moved)
{
    uint32_t lo = 0, hi = (uint32_t)RB_DCN_REMAP_COUNT;

    while (lo < hi) {
        const uint32_t mid = lo + ((hi - lo) / 2u);
        const uint32_t key = rb_dcn_remap_tbl[mid].from;
        if (key == off302) {
            if (moved) { *moved = 1; }
            return rb_dcn_remap_tbl[mid].to;
        }
        if (key < off302) { lo = mid + 1u; } else { hi = mid; }
    }
    if (moved) { *moved = 0; }
    return off302;
}

/* 1 if `off` (absolute BAR5 dword) is in rb_dcn_absdeny.h: nothing of that
 * name exists at `off` in 3.1.2, and a different register sits there. */
static inline int rb_dcn_off_dangerous(uint32_t off)
{
    return rb_dcn_abs_is_denied(off);
}

/* The decision for one access. `out`, when given, receives the offset to use
 * and is written on EVERY outcome including BLOCK - where it is the unchanged
 * input, so a trace can report what was refused rather than only that
 * something was (rule 14). */
static inline uint32_t rb_dcn_dal_action(uint32_t off302, uint32_t *out)
{
    int moved = 0;
    const uint32_t to = rb_dcn_off_312(off302, &moved);

    if (moved) {
        if (out) { *out = to; }
        return RB_DCN_ACT_REDIRECT;
    }
    if (out) { *out = off302; }
    return rb_dcn_off_dangerous(off302) ? RB_DCN_ACT_BLOCK : RB_DCN_ACT_PASS;
}

/* The units the hook's register argument is declared to be in. 2pn measured
 * `hwReadReg32` as dword; `writeReg32` is a different function and is still
 * declared rather than assumed, so both encodings exist here. */
#define RB_DCN_ENC_NONE  0u
#define RB_DCN_ENC_DWORD 1u
#define RB_DCN_ENC_BYTE  2u

/* The decision for one access expressed in the hook's own units, with `*out`
 * in those same units.
 *
 * A BYTE address that is not 4-aligned is REFUSED rather than translated,
 * because the obvious code - `arg >> 2` to look up and `to << 2` to rebuild -
 * discards the low two bits and hands back a DIFFERENT address than it was
 * given. That is not a redirect, it is a silent realignment, and a caller
 * reading only the action would never see it. It also means the declared units
 * are wrong, since a register address is 4-aligned by construction, so the
 * refusal is the more informative answer. Undeclared units refuse the same
 * way: rule 14, a refusal is a code.
 *
 * `*out` is written on EVERY outcome including the refusals, where it is the
 * unchanged input. */
static inline uint32_t rb_dcn_dal_action_enc(uint32_t arg, uint32_t enc,
                                             uint32_t *out)
{
    uint32_t dw, to, act;

    if (out) { *out = arg; }

    if (enc == RB_DCN_ENC_BYTE) {
        if (arg & 3u) { return RB_DCN_ACT_UNTRANSLATABLE; }
        dw = arg >> 2;
    } else if (enc == RB_DCN_ENC_DWORD) {
        dw = arg;
    } else {
        return RB_DCN_ACT_UNTRANSLATABLE;
    }

    to = dw;
    act = rb_dcn_dal_action(dw, &to);
    if (out) { *out = (enc == RB_DCN_ENC_BYTE) ? (to << 2) : to; }
    return act;
}

/* 1 if `tbl` is sorted by `from` with no duplicates, i.e. if a binary search
 * is valid on it.
 *
 * IT TAKES THE TABLE RATHER THAN READING THE GLOBAL ONE, and that is the
 * whole point of the signature. The first draft checked `rb_dcn_remap_tbl`
 * directly, and the rule-48 sweep caught it: breaking the comparison FIRED
 * NOTHING, because the only table it could ever see is the real one, the real
 * one is sorted, and so it returned 1 either way. The check had no coverage -
 * the same "the term carries no information" defect this project has now
 * written into its own guards four times. With the table as a parameter the
 * hosttest can feed it an unsorted fixture and a duplicated one, and breaking
 * the comparison fails a test. */
static inline int rb_dcn_addr_sorted(const struct rb_dcn_remap *tbl,
                                     uint32_t count)
{
    uint32_t i;

    if (!tbl || count == 0u) { return 0; }
    for (i = 1u; i < count; i++) {
        if (tbl[i].from <= tbl[i - 1u].from) {
            return 0;
        }
    }
    return 1;
}

/* The same question asked of the table that actually got compiled in. */
static inline int rb_dcn_addr_table_ok(void)
{
    return rb_dcn_addr_sorted(rb_dcn_remap_tbl, (uint32_t)RB_DCN_REMAP_COUNT);
}

/* 1 if an absolute denylist array is sorted strictly ascending with no duplicates. */
static inline int rb_dcn_absdeny_sorted(const uint32_t *tbl, uint32_t count)
{
    uint32_t i;

    if (!tbl || count == 0u) { return 0; }
    for (i = 1u; i < count; i++) {
        if (tbl[i] <= tbl[i - 1u]) {
            return 0;
        }
    }
    return 1;
}

static inline int rb_dcn_absdeny_ok(void)
{
    return rb_dcn_absdeny_sorted(rb_dcn_absdeny, (uint32_t)RB_DCN_ABSDENY_COUNT);
}

#endif /* RB_DCN_ADDR_H */
