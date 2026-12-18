/* 3bnd-o: -rbgpudmubwin (src/common/rb_dmubwsub.h).
 *
 * The five target offsets are checked against dcn_3_1_2_offset.h entry by entry
 * (rule 26). The decision is checked case by case, the VRAM read against a fake
 * MM_INDEX chip that records every register write. Each guard has a break-it
 * copy run by hand (rule 48); see the journal entry 3bnd-o.
 *
 * Build for a break-it: copy src/common to a scratch dir, break one guard in the
 * copy's rb_dmubwsub.h, and compile a copy of this file that includes it
 * (-DDMUBWSUB_STANDALONE builds a main).
 */
#include <stdio.h>
#include <stdint.h>

#include "dcn_3_1_2_offset.h"
#include "../../src/common/rb_dmubwsub.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dmubwsub: %s\n", what); fails++; }
}

int dmubwsub_tests(void);

/* ---- the fake MM_INDEX chip -------------------------------------------- */
struct vfake {
    uint32_t idx, hi;          /* MM_INDEX / MM_INDEX_HI storage        */
    uint32_t other_writes;     /* any write that is not INDEX or INDEX_HI */
    uint32_t idx_reads;        /* reads of MM_INDEX, for the flip case   */
    int      flip;             /* 1: MM_INDEX reads change after the 1st */
    uint32_t mmio_len;         /* bytes, as rb_hw.mmio_len               */
};

/* The value VRAM holds at byte address p. Any function of p will do, as long as
 * it is not constant across the 16-dword span. */
static uint32_t vram_at(uint64_t p) {
    return 0x5a000000u ^ (uint32_t)(p >> 2) ^ 0x00c3u;
}

static uint32_t fake_rreg(void *ctx, uint32_t off) {
    struct vfake *f = (struct vfake *)ctx;
    uint32_t dw = off / 4u;
    if (dw == RB_mmMM_INDEX) {
        f->idx_reads++;
        return (f->flip && f->idx_reads > 1u) ? (f->idx ^ 1u) : f->idx;
    }
    if (dw == RB_mmMM_INDEX_HI) return f->hi;
    if (dw == RB_mmMM_DATA) {
        uint64_t p = ((uint64_t)f->hi << 31) | (uint64_t)(f->idx & 0x7fffffffu);
        return vram_at(p);
    }
    return 0u;
}

static void fake_wreg(void *ctx, uint32_t off, uint32_t v) {
    struct vfake *f = (struct vfake *)ctx;
    uint32_t dw = off / 4u;
    if (dw == RB_mmMM_INDEX)          f->idx = v;
    else if (dw == RB_mmMM_INDEX_HI)  f->hi = v;
    else                              f->other_writes++;
}

static struct rb_hw fake_hw(struct vfake *f) {
    struct rb_hw hw = {0};
    hw.ctx = f;
    hw.mmio_len = f->mmio_len;
    hw.rreg = fake_rreg;
    hw.wreg = fake_wreg;
    return hw;
}

/* ---- the table, against the upstream header ---------------------------- */
static const uint32_t want_abs[RB_DMUBWSUB_N] = {
    RB_DMUBWIN_SEG2 + regDMCUB_REGION3_CW3_OFFSET_HIGH,
    RB_DMUBWIN_SEG2 + regDMCUB_REGION3_CW4_OFFSET_HIGH,
    RB_DMUBWIN_SEG2 + regDMCUB_REGION3_CW5_OFFSET_HIGH,
    RB_DMUBWIN_SEG2 + regDMCUB_REGION3_CW6_OFFSET_HIGH,
    RB_DMUBWIN_SEG2 + regDMCUB_REGION5_OFFSET_HIGH,
};

int dmubwsub_tests(void) {
    uint32_t i, out = 0, w[RB_DMUBWSUB_WORDS];
    rb_dmubwsub_t st;
    fails = 0;

    /* table */
    for (i = 0; i < RB_DMUBWSUB_N; i++)
        ck(rb_dmubwsub_abs(i) == want_abs[i], "target abs dword matches the upstream header");
    ck(rb_dmubwsub_abs(0) == 0x367cu && rb_dmubwsub_abs(4) == 0x3659u,
       "CW3 hi is 0x367c and REGION5 hi is 0x3659");
    ck(rb_dmubwsub_index(RB_DMUBWIN_SEG2 + regDMCUB_REGION3_CW3_OFFSET) < 0,
       "CW3 LOW word is not a target");
    ck(rb_dmubwsub_index(RB_DMUBWIN_SEG2 + regDMCUB_REGION5_OFFSET) < 0,
       "REGION5 LOW word is not a target");
    ck(rb_dmubwsub_index(RB_DMUBWIN_SEG2 + regDMCUB_REGION3_CW2_OFFSET_HIGH) < 0,
       "CW2 HIGH word is not a target");
    ck(rb_dmubwsub_index(RB_DMUBWIN_SEG2 + regDMCUB_REGION3_CW0_OFFSET_HIGH) < 0,
       "CW0 HIGH word is not a target (PSP-set)");
    ck(rb_dmubwsub_index(0x3638u) < 0, "window base is not a target");

    /* decision: the substitution, for each of the five */
    for (i = 0; i < RB_DMUBWSUB_N; i++) {
        uint32_t c = rb_dmubwsub_decide(want_abs[i], 1u, 1, 1, 0xF400u, &out);
        ck(c == RB_DMUBWSUB_OK_SUB, "target with value 1 and FB 0xF400 substitutes");
        ck(out == 0xF4u, "substituted value is exactly 0x000000F4");
    }
    /* other values pass unchanged, each with its code */
    {
        static const uint32_t bad[] = { 0u, 2u, 0xF4u, 0x11u, 0xffffffffu };
        for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
            uint32_t c = rb_dmubwsub_decide(want_abs[0], bad[i], 1, 1, 0xF400u, &out);
            ck(c == RB_DMUBWSUB_VAL_OTHER, "value other than 1 is refused");
            ck(out == bad[i], "value other than 1 passes unchanged");
        }
    }
    /* FB base: unread, and wrong */
    {
        uint32_t c = rb_dmubwsub_decide(want_abs[0], 1u, 1, 0, 0xF400u, &out);
        ck(c == RB_DMUBWSUB_FB_UNREAD, "unreadable FB base refuses even if the last value looked right");
        ck(out == 1u, "unreadable FB base passes the value unchanged");
        c = rb_dmubwsub_decide(want_abs[0], 1u, 1, 1, RB_DMUBWSUB_UNREAD, &out);
        ck(c == RB_DMUBWSUB_FB_MISMATCH, "FB base 0xffffffff is a mismatch, not a pass");
        c = rb_dmubwsub_decide(want_abs[0], 1u, 1, 1, 0xF401u, &out);
        ck(c == RB_DMUBWSUB_FB_MISMATCH, "FB base 0xF401 is a mismatch");
        ck(out == 1u, "FB mismatch passes the value unchanged");
        c = rb_dmubwsub_decide(want_abs[0], 1u, 1, 1, 0u, &out);
        ck(c == RB_DMUBWSUB_FB_MISMATCH, "FB base 0 is a mismatch");
    }
    /* not a target: passes, whatever the value and FB base */
    {
        uint32_t c = rb_dmubwsub_decide(RB_DMUBWIN_SEG2 + regDMCUB_REGION3_CW3_OFFSET,
                                        1u, 1, 1, 0xF400u, &out);
        ck(c == RB_DMUBWSUB_NOT_TARGET, "CW3 low word (value 1) is not substituted");
        ck(out == 1u, "CW3 low word passes unchanged");
        c = rb_dmubwsub_decide(0x3638u, 1u, 1, 1, 0xF400u, &out);
        ck(c == RB_DMUBWSUB_NOT_TARGET, "window base is not substituted");
    }
    /* token off: nothing changes, whatever else is true */
    {
        uint32_t c = rb_dmubwsub_decide(want_abs[0], 1u, 0, 1, 0xF400u, &out);
        ck(c == RB_DMUBWSUB_OFF, "token not armed: OFF");
        ck(out == 1u, "token not armed: value unchanged");
    }

    /* state, the pack layout and the readback verdict */
    rb_dmubwsub_init(&st);
    ck(st.fb_base == RB_DMUBWSUB_UNREAD && st.code[0] == RB_DMUBWSUB_UNREAD &&
       st.back[4] == RB_DMUBWSUB_UNREAD, "init: nothing is recorded as zero");
    rb_dmubwsub_note(&st, 0, RB_DMUBWSUB_OK_SUB, 1u);
    rb_dmubwsub_note(&st, 0, RB_DMUBWSUB_OK_SUB, 1u);
    rb_dmubwsub_note(&st, 3, RB_DMUBWSUB_FB_MISMATCH, 1u);
    rb_dmubwsub_note_back(&st, 0, 0xF4u);
    st.fb_base = 0xF400u;
    ck(st.applied[0] == 2u && st.seen[0] == 2u, "two OK_SUB at target 0: applied 2 seen 2");
    ck(st.applied[3] == 0u && st.code[3] == RB_DMUBWSUB_FB_MISMATCH,
       "a refusal is counted as seen and not applied");
    ck(rb_dmubwsub_applied_total(&st) == 2u, "applied total is the sum over targets");
    ck(rb_dmubwsub_back_ok(st.back[0]) == 1, "readback 0xF4 verifies the substitution");
    ck(rb_dmubwsub_back_ok(1u) == 0 && rb_dmubwsub_back_ok(RB_DMUBWSUB_UNREAD) == 0,
       "readback 1 and UNREAD do not verify");
    rb_dmubwsub_pack(&st, w);
    ck(RB_DMUBWSUB_WORDS == 21u, "blob is 21 words");
    ck(w[0] == 0xF400u, "blob word 0 is the FB base read");
    ck(w[1] == RB_DMUBWSUB_OK_SUB && w[2] == 2u && w[3] == 1u && w[4] == 0xF4u,
       "blob row 0: code, applied, orig, back");
    ck(w[13] == RB_DMUBWSUB_FB_MISMATCH && w[14] == 0u, "blob row 3: code then applied");

    /* VRAM read: 16 dwords at 0x4aae00, MM_INDEX restored, only index writes */
    {
        struct vfake f = {0};
        struct rb_hw hw;
        uint32_t dst[RB_DMUBWSUB_VRAM_DW], rc;
        f.idx = 0x12345678u; f.hi = 3u; f.mmio_len = 0x10000u;
        hw = fake_hw(&f);
        rc = rb_dmubwsub_vram_read(&hw, RB_DMUBWSUB_VRAM_POS, dst, RB_DMUBWSUB_VRAM_DW);
        ck(rc == RB_DMUBWSUB_VR_OK, "VRAM read at 0x4aae00 returns OK");
        for (i = 0; i < RB_DMUBWSUB_VRAM_DW; i++)
            if (dst[i] != vram_at(RB_DMUBWSUB_VRAM_POS + 4ull * i)) break;
        ck(i == RB_DMUBWSUB_VRAM_DW, "all 16 dwords equal VRAM at the address (no skew)");
        ck(f.idx == 0x12345678u && f.hi == 3u, "MM_INDEX and MM_INDEX_HI restored to their saved values");
        ck(f.other_writes == 0u, "only MM_INDEX and MM_INDEX_HI were written");
    }
    /* a read that crosses bit 31 moves MM_INDEX_HI and restores it */
    {
        struct vfake f = {0};
        struct rb_hw hw;
        uint32_t dst[4], rc;
        f.idx = 0xabcdu; f.hi = 0u; f.mmio_len = 0x10000u;
        hw = fake_hw(&f);
        rc = rb_dmubwsub_vram_read(&hw, 0x7ffffff8ull, dst, 4u);
        ck(rc == RB_DMUBWSUB_VR_OK, "read across bit 31 returns OK");
        ck(dst[2] == vram_at(0x80000000ull) && dst[0] == vram_at(0x7ffffff8ull),
           "read across bit 31 uses MM_INDEX_HI for the high bit");
        ck(f.hi == 0u && f.idx == 0xabcdu, "read across bit 31 restores both index registers");
    }
    /* size refusals, with no register traffic */
    {
        struct vfake f = {0};
        struct rb_hw hw;
        uint32_t dst[17], rc;
        f.mmio_len = 0x10000u; hw = fake_hw(&f);
        rc = rb_dmubwsub_vram_read(&hw, RB_DMUBWSUB_VRAM_POS, dst, 0u);
        ck(rc == RB_DMUBWSUB_VR_BADSIZE, "ndw 0 is refused");
        rc = rb_dmubwsub_vram_read(&hw, RB_DMUBWSUB_VRAM_POS, dst, 17u);
        ck(rc == RB_DMUBWSUB_VR_BADSIZE, "ndw 17 is refused");
        ck(f.other_writes == 0u && f.idx == 0u && f.hi == 0u, "a refused read touches no register");
    }
    /* outside the register window */
    {
        struct vfake f = {0};
        struct rb_hw hw;
        uint32_t dst[1], rc;
        f.mmio_len = 4u; hw = fake_hw(&f);
        rc = rb_dmubwsub_vram_read(&hw, RB_DMUBWSUB_VRAM_POS, dst, 1u);
        ck(rc == RB_DMUBWSUB_VR_NOWIN, "MM_INDEX outside the window is refused");
    }
    /* an unstable MM_INDEX readback is reported, not hidden */
    {
        struct vfake f = {0};
        struct rb_hw hw;
        uint32_t dst[2], rc;
        f.idx = 0x55u; f.hi = 0u; f.mmio_len = 0x10000u; f.flip = 1;
        hw = fake_hw(&f);
        rc = rb_dmubwsub_vram_read(&hw, RB_DMUBWSUB_VRAM_POS, dst, 2u);
        ck(rc == RB_DMUBWSUB_VR_RESTORE, "a restore that does not read back is reported");
    }
    /* no accessors */
    {
        uint32_t dst[1];
        ck(rb_dmubwsub_vram_read(NULL, RB_DMUBWSUB_VRAM_POS, dst, 1u) == RB_DMUBWSUB_VR_NOHW,
           "no hw is refused");
    }

    /* runtime dials */
    ck(rb_dmubwsub_dial_high(0, 1, 0x4u) == RB_DMUBWSUB_DIAL_OFF, "high dial: token off refuses");
    ck(rb_dmubwsub_dial_high(1, 0, 0x4u) == RB_DMUBWSUB_DIAL_NOLIVE, "high dial: no DAL self refuses");
    ck(rb_dmubwsub_dial_high(1, 1, 0x100u) == RB_DMUBWSUB_DIAL_HIGH_BAD, "high dial: 0x100 refused");
    ck(rb_dmubwsub_dial_high(1, 1, 0xf4u) == RB_DMUBWSUB_DIAL_OK, "high dial: 0xF4 accepted");
    ck(rb_dmubwsub_dial_low(1, 1, 5u) == RB_DMUBWSUB_DIAL_IDX_BAD, "low dial: index 5 refused");
    ck(rb_dmubwsub_dial_low(1, 1, 4u) == RB_DMUBWSUB_DIAL_OK, "low dial: index 4 accepted");
    ck(rb_dmubwsub_dial_low(1, 0, 0u) == RB_DMUBWSUB_DIAL_NOLIVE, "low dial: no DAL self refuses");
    ck(rb_dmubwsub_dial_low(0, 1, 0u) == RB_DMUBWSUB_DIAL_OFF, "low dial: token off refuses");
    ck(rb_dmubwsub_dial_vram(1, 0x4aae00ull) == RB_DMUBWSUB_DIAL_OK, "vram dial: aligned offset accepted");
    ck(rb_dmubwsub_dial_vram(1, 0x4aae02ull) == RB_DMUBWSUB_DIAL_POS_BAD, "vram dial: unaligned refused");
    ck(rb_dmubwsub_dial_vram(1, 0x100000000ull) == RB_DMUBWSUB_DIAL_POS_BAD, "vram dial: above 4 GB refused");
    ck(rb_dmubwsub_dial_vram(0, 0x4aae00ull) == RB_DMUBWSUB_DIAL_OFF, "vram dial: token off refuses");

    printf("dmubwsub: %s (%d fail)\n", fails ? "FAILED" : "ok", fails);
    return fails;
}

#ifdef DMUBWSUB_STANDALONE
int main(void) { return dmubwsub_tests() ? 1 : 0; }
#endif
