/* rb_dmubwsub.h - 3bnd-o: -rbgpudmubwin, the DMCUB window high-word fix.
 *
 * Pure freestanding C shared by the kext and tools/hosttest (the hosttest
 * decides what the kext decides). Opt-in, and effective ONLY with
 * -rbgpudaldmub: the kext never calls these with the token unset.
 *
 * What it decides. Boot 681 (3bnd-n window snapshot): Apple's DAL wrote
 * REGION3 CW3/CW4/CW5/CW6 OFFSET_HIGH and REGION5 OFFSET_HIGH = 0x00000001,
 * with low words 0x004a0000 / 0x004aae00 / 0x004aee00 / 0x004aee00 /
 * 0x004bee00. FB_LOCATION_BASE reads 0xF400 (MC VRAM base 0xF4_00000000).
 * Linux v6.6 dmub_dcn31_setup_windows writes these windows as raw MC gpu_addr.
 * If the low words are VRAM offsets, the high word should be 0xF4. That "if"
 * is an inference, not a measurement. This header substitutes 0x000000F4 for
 * exactly that write, and nothing else.
 *
 * Refusals are codes, never bools (rule 14). Every guard has a break-it case
 * in tools/hosttest/dmubwsub_test.c (rule 48).
 */
#ifndef RB_DMUBWSUB_H
#define RB_DMUBWSUB_H

#include "rb_dmubrgn.h"
#include <stdint.h>
#include "rb_probe.h"   /* struct rb_hw: the VRAM read goes through its accessors */
#include "rb_regs.h"    /* RB_mmMM_INDEX, RB_mmMM_INDEX_HI, RB_mmMM_DATA */
#include "rb_dmubwin.h" /* RB_DMUBWIN_SEG2 (DMCUB_* abs dword base 0x34c0) */

#define RB_DMUBWSUB_N           5u
#define RB_DMUBWSUB_UNREAD      0xffffffffu  /* never read / never decided */
#define RB_DMUBWSUB_VAL_WANT    0x00000001u  /* the value Apple's DAL wrote  */
#define RB_DMUBWSUB_HIGH_WANT   0x000000F4u  /* the value we substitute      */
#define RB_DMUBWSUB_FB_WANT     0x0000F400u  /* GCMC_VM_FB_LOCATION_BASE, 16 MB units */

/* GC seg0 = 0x1260 (CLAUDE.md), dword 0x16fc = GCMC_VM_FB_LOCATION_BASE. */
#define RB_DMUBWSUB_GC_SEG0     0x1260u
#define RB_DMUBWSUB_FB_DW       0x16fcu

/* The read-only VRAM check: 64 bytes at the inbox (16 dwords), 0x4aae00 stock. */
#define RB_DMUBWSUB_VRAM_POS    (rb_dmubrgn_base + RB_DMUBRGN_RING_OFF)
#define RB_DMUBWSUB_VRAM_DW     16u

/* Decision codes (rb_dmubwsub_decide). OK_SUB is the only one that changes a
 * write. Every other path returns the value unchanged and says why. */
#define RB_DMUBWSUB_OK_SUB       1u  /* substituted 0x000000F4                 */
#define RB_DMUBWSUB_NOT_TARGET   2u  /* not one of the five OFFSET_HIGH words  */
#define RB_DMUBWSUB_OFF          3u  /* token not armed                        */
#define RB_DMUBWSUB_VAL_OTHER    4u  /* value is not exactly 0x1               */
#define RB_DMUBWSUB_FB_UNREAD    5u  /* FB_LOCATION_BASE could not be read     */
#define RB_DMUBWSUB_FB_MISMATCH  6u  /* FB_LOCATION_BASE is not 0xF400         */

/* VRAM read codes (rb_dmubwsub_vram_read). */
#define RB_DMUBWSUB_VR_OK        0u
#define RB_DMUBWSUB_VR_NOHW      1u  /* no accessors, or no context            */
#define RB_DMUBWSUB_VR_BADSIZE   2u  /* ndw is 0 or above RB_DMUBWSUB_VRAM_DW  */
#define RB_DMUBWSUB_VR_NOWIN     3u  /* MM_INDEX/MM_DATA outside the BAR5 window */
#define RB_DMUBWSUB_VR_RESTORE   4u  /* MM_INDEX pair did not restore          */

/* Packed blob layout: [0] fb_base, then per target i at 1 + 4*i:
 * code, applied count, value the DAL asked for, readback after the write. */
#define RB_DMUBWSUB_WORDS       (1u + 4u * RB_DMUBWSUB_N)

/* abs dword of target i. Order: CW3 hi, CW4 hi, CW5 hi, CW6 hi, REGION5 hi.
 * Offsets are regDMCUB_*_OFFSET_HIGH from dcn_3_1_2_offset.h, checked in the
 * hosttest entry by entry (rule 26). */
static inline uint32_t rb_dmubwsub_abs(uint32_t i)
{
    switch (i) {
    case 0u: return RB_DMUBWIN_SEG2 + 0x1bcu;  /* REGION3_CW3_OFFSET_HIGH */
    case 1u: return RB_DMUBWIN_SEG2 + 0x1beu;  /* REGION3_CW4_OFFSET_HIGH */
    case 2u: return RB_DMUBWIN_SEG2 + 0x1c0u;  /* REGION3_CW5_OFFSET_HIGH */
    case 3u: return RB_DMUBWIN_SEG2 + 0x1c2u;  /* REGION3_CW6_OFFSET_HIGH */
    case 4u: return RB_DMUBWIN_SEG2 + 0x199u;  /* REGION5_OFFSET_HIGH     */
    default: return 0xffffffffu;
    }
}

/* Target index of an abs dword, or -1 when it is not one of the five. */
static inline int rb_dmubwsub_index(uint32_t abs_dw)
{
    uint32_t i;
    for (i = 0; i < RB_DMUBWSUB_N; i++) {
        if (abs_dw == rb_dmubwsub_abs(i))
            return (int)i;
    }
    return -1;
}

/* The decision. *out is ALWAYS written: the value to put on the wire, which is
 * the input unless the code is OK_SUB. Guards in the order they are applied. */
static inline uint32_t rb_dmubwsub_decide(uint32_t abs_dw, uint32_t val,
                                          int armed, int fb_read,
                                          uint32_t fb_base, uint32_t *out)
{
    if (out)
        *out = val;
    if (!armed)
        return RB_DMUBWSUB_OFF;
    if (rb_dmubwsub_index(abs_dw) < 0)
        return RB_DMUBWSUB_NOT_TARGET;
    if (val != RB_DMUBWSUB_VAL_WANT)
        return RB_DMUBWSUB_VAL_OTHER;
    if (!fb_read)
        return RB_DMUBWSUB_FB_UNREAD;
    if (fb_base != RB_DMUBWSUB_FB_WANT)
        return RB_DMUBWSUB_FB_MISMATCH;
    if (out)
        *out = RB_DMUBWSUB_HIGH_WANT;
    return RB_DMUBWSUB_OK_SUB;
}

/* Per-register state. Zero-initialise with rb_dmubwsub_init (the kext calls it
 * at arm time): a zero that means "never" is refused, rule 14. */
typedef struct {
    uint32_t fb_base;                   /* last FB_LOCATION_BASE read          */
    uint32_t code[RB_DMUBWSUB_N];       /* last decision code                  */
    uint32_t applied[RB_DMUBWSUB_N];    /* substitutions made                  */
    uint32_t orig[RB_DMUBWSUB_N];       /* last value the DAL asked for        */
    uint32_t back[RB_DMUBWSUB_N];       /* readback after the substituted write */
    uint32_t seen[RB_DMUBWSUB_N];       /* decisions taken for this register   */
} rb_dmubwsub_t;

static inline void rb_dmubwsub_init(rb_dmubwsub_t *s)
{
    uint32_t i;
    s->fb_base = RB_DMUBWSUB_UNREAD;
    for (i = 0; i < RB_DMUBWSUB_N; i++) {
        s->code[i]    = RB_DMUBWSUB_UNREAD;
        s->applied[i] = 0u;
        s->orig[i]    = RB_DMUBWSUB_UNREAD;
        s->back[i]    = RB_DMUBWSUB_UNREAD;
        s->seen[i]    = 0u;
    }
}

/* Record one decision for target i. applied counts OK_SUB only. */
static inline void rb_dmubwsub_note(rb_dmubwsub_t *s, uint32_t i,
                                    uint32_t code, uint32_t orig)
{
    if (i >= RB_DMUBWSUB_N)
        return;
    s->seen[i]++;
    s->code[i] = code;
    s->orig[i] = orig;
    if (code == RB_DMUBWSUB_OK_SUB)
        s->applied[i]++;
}

/* Readback after a substituted write, or UNREAD when there was none. */
static inline void rb_dmubwsub_note_back(rb_dmubwsub_t *s, uint32_t i, uint32_t back)
{
    if (i < RB_DMUBWSUB_N)
        s->back[i] = back;
}

/* 1 when a readback shows the substituted value landed. */
static inline int rb_dmubwsub_back_ok(uint32_t back)
{
    return back == RB_DMUBWSUB_HIGH_WANT ? 1 : 0;
}

static inline uint32_t rb_dmubwsub_applied_total(const rb_dmubwsub_t *s)
{
    uint32_t i, t = 0u;
    for (i = 0; i < RB_DMUBWSUB_N; i++)
        t += s->applied[i];
    return t;
}

static inline void rb_dmubwsub_pack(const rb_dmubwsub_t *s, uint32_t *out)
{
    uint32_t i;
    out[0] = s->fb_base;
    for (i = 0; i < RB_DMUBWSUB_N; i++) {
        out[1u + 4u * i]      = s->code[i];
        out[1u + 4u * i + 1u] = s->applied[i];
        out[1u + 4u * i + 2u] = s->orig[i];
        out[1u + 4u * i + 3u] = s->back[i];
    }
}

/* Read `ndw` dwords of VRAM at `pos` through MM_INDEX / MM_INDEX_HI / MM_DATA,
 * as amdgpu_device_mm_access does and as rb_probe.c does: bit 31 of MM_INDEX
 * selects memory, MM_INDEX_HI holds pos >> 31. The ONLY writes are to
 * MM_INDEX and MM_INDEX_HI, the policy rb_probe.h states. Both are restored to
 * their saved values, and the restore is read back (rule 20). No BAR0 mapping:
 * the first 16 MB of BAR0 is never touched. */
static inline uint32_t rb_dmubwsub_vram_read(const struct rb_hw *hw, uint64_t pos,
                                             uint32_t *dst, uint32_t ndw)
{
    uint32_t saved_idx, saved_hi, hi = 0xffffffffu, i;
    if (!hw || !hw->rreg || !hw->wreg || !dst)
        return RB_DMUBWSUB_VR_NOHW;
    if (ndw == 0u || ndw > RB_DMUBWSUB_VRAM_DW)
        return RB_DMUBWSUB_VR_BADSIZE;
    if ((uint32_t)RB_mmMM_INDEX_HI * 4u >= hw->mmio_len ||
        (uint32_t)RB_mmMM_DATA * 4u >= hw->mmio_len)
        return RB_DMUBWSUB_VR_NOWIN;
    saved_idx = hw->rreg(hw->ctx, (uint32_t)RB_mmMM_INDEX * 4u);
    saved_hi  = hw->rreg(hw->ctx, (uint32_t)RB_mmMM_INDEX_HI * 4u);
    for (i = 0; i < ndw; i++) {
        uint64_t p = pos + 4ull * i;
        uint32_t tmp = (uint32_t)(p >> 31);
        hw->wreg(hw->ctx, (uint32_t)RB_mmMM_INDEX * 4u, ((uint32_t)p) | 0x80000000u);
        if (tmp != hi) {
            hw->wreg(hw->ctx, (uint32_t)RB_mmMM_INDEX_HI * 4u, tmp);
            hi = tmp;
        }
        dst[i] = hw->rreg(hw->ctx, (uint32_t)RB_mmMM_DATA * 4u);
    }
    hw->wreg(hw->ctx, (uint32_t)RB_mmMM_INDEX_HI * 4u, saved_hi);
    hw->wreg(hw->ctx, (uint32_t)RB_mmMM_INDEX * 4u, saved_idx);
    if (hw->rreg(hw->ctx, (uint32_t)RB_mmMM_INDEX * 4u) != saved_idx ||
        hw->rreg(hw->ctx, (uint32_t)RB_mmMM_INDEX_HI * 4u) != saved_hi)
        return RB_DMUBWSUB_VR_RESTORE;
    return RB_DMUBWSUB_VR_OK;
}

/* ---- runtime dials (setProperties on the peer). Nothing is written until a
 * dial is invoked. Every refusal is a code (rule 14). ---- */
#define RB_DMUBWSUB_DIAL_OK        0u
#define RB_DMUBWSUB_DIAL_OFF       1u  /* -rbgpudmubwin not in force            */
#define RB_DMUBWSUB_DIAL_NOLIVE    2u  /* no captured DAL self to write through */
#define RB_DMUBWSUB_DIAL_HIGH_BAD  3u  /* high word above 0xff                  */
#define RB_DMUBWSUB_DIAL_IDX_BAD   4u  /* target index outside 0..4             */
#define RB_DMUBWSUB_DIAL_POS_BAD   5u  /* VRAM offset unaligned or above 4 GB   */

/* High word for all five targets. */
static inline uint32_t rb_dmubwsub_dial_high(int armed, int live, uint32_t high)
{
    if (!armed)
        return RB_DMUBWSUB_DIAL_OFF;
    if (!live)
        return RB_DMUBWSUB_DIAL_NOLIVE;
    if (high > 0xffu)
        return RB_DMUBWSUB_DIAL_HIGH_BAD;
    return RB_DMUBWSUB_DIAL_OK;
}

/* Low word for one target. Any 32-bit value is a legal low word. */
static inline uint32_t rb_dmubwsub_dial_low(int armed, int live, uint32_t idx)
{
    if (!armed)
        return RB_DMUBWSUB_DIAL_OFF;
    if (idx >= RB_DMUBWSUB_N)
        return RB_DMUBWSUB_DIAL_IDX_BAD;
    if (!live)
        return RB_DMUBWSUB_DIAL_NOLIVE;
    return RB_DMUBWSUB_DIAL_OK;
}

/* A VRAM read: dword aligned and inside 32 bits (the MM_INDEX pos is 32-bit
 * plus HI, so 4 GB is what this path has been measured to cover). */
static inline uint32_t rb_dmubwsub_dial_vram(int armed, uint64_t pos)
{
    if (!armed)
        return RB_DMUBWSUB_DIAL_OFF;
    if ((pos & 3ull) != 0ull || pos > 0xfffffffcull)
        return RB_DMUBWSUB_DIAL_POS_BAD;
    return RB_DMUBWSUB_DIAL_OK;
}

#endif /* RB_DMUBWSUB_H */
