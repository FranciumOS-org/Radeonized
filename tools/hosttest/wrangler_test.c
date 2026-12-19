/* 3bnd-ck: the AppleGPUWrangler reply recorder (src/common/rb_wrangler.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * Break-it runs are recorded in journal 3bnd-ck.
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_wrangler.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL wrangler: %s\n", what); fails++; }
}

/* W1: constants match what the disassembly and the builder say (3bnd-cg, 3bnd-ci). */
static void case_constants(void) {
    ck(RB_WR_SEL_A == 0xa0000001u && RB_WR_SEL_B == 0xa0000002u, "selectors are 0xa0000001 and 0xa0000002");
    ck(RB_WR_REPLY_MAX == 0x23bcu, "reply max is 0x23bc");
    ck(RB_WR_REPLY_MAX % 4u == 0u && RB_WR_REPLY_DW == 2287u, "reply max is a whole number of dwords");
    ck(RB_WR_A_MAX == 4u, "slot A is the 4-byte 0xa0000001 buffer");
    ck(RB_WR_API == 3u, "api 3 (UserKernelTransfer)");
    ck(RB_WR_PUB_BIT == 8u, "publish bit is 8 (7 is FLIPRAW)");
    ck(RB_WR_HDR_DW == 32u && RB_WR_PAY_A == 32u && RB_WR_PAY_B == 33u, "blob header is 32 dwords, slot A payload at 32");
    ck(RB_WR_BLOB_DW == 33u + RB_WR_REPLY_DW, "blob length is header + A + B payloads");
    ck(RB_WR_W_SLOT_B == RB_WR_W_SLOT_A + RB_WR_SLOT_N, "slot B follows slot A");
    ck(RB_WR_W_SLOT_B + RB_WR_SLOT_N <= RB_WR_HDR_DW, "slots fit before the payloads");
    ck(RB_WR_F_API == RB_WR_SLOT_N - 1u, "last slot field is api");
    ck(RB_WR_ROUTE_OFF == 0u && RB_WR_ROUTE_ON != RB_WR_ROUTE_OFF, "route 0 is off, route 1 is recorder-only");
}

/* W2: armed by -rbgpudalbind only; -rbgpunowranglerlog disarms. */
static void case_wanted(void) {
    ck(rb_wr_wanted(1, 0) == 1, "dalbind on, not disarmed: armed");
    ck(rb_wr_wanted(0, 0) == 0, "dalbind off: not armed by default");
    ck(rb_wr_wanted(1, 1) == 0, "-rbgpunowranglerlog disarms even with dalbind");
    ck(rb_wr_wanted(0, 1) == 0, "disarm with dalbind off stays off");
}

/* W3: selector routing. Only the two selectors, nothing near them. */
static void case_select(void) {
    ck(rb_wr_slot_of(0xa0000001u) == 0, "0xa0000001 -> slot A");
    ck(rb_wr_slot_of(0xa0000002u) == 1, "0xa0000002 -> slot B");
    ck(rb_wr_slot_of(0xa0000000u) == -1, "0xa0000000 is not recorded");
    ck(rb_wr_slot_of(0xa0000003u) == -1, "0xa0000003 is not recorded");
    ck(rb_wr_slot_of(0x980u) == -1 && rb_wr_slot_of(0x921u) == -1 && rb_wr_slot_of(1u) == -1,
       "other AGDC attributes are not recorded");
    ck(rb_wr_slot_of(0x0a000001u) == -1, "a byte-swapped selector is not recorded");
}

/* W4: copy policy. Slot A is 4 bytes, slot B is 0x23bc, and the caller's capacity
 * always bounds the copy. */
static void case_copy(void) {
    uint32_t cut = 9u;
    uint32_t n;
    n = rb_wr_copy_len(4u, 4u, 0, &cut);
    ck(n == 4u && cut == 0u, "A: 4 bytes in a 4-byte buffer copies 4, not cut");
    n = rb_wr_copy_len(5u, 4u, 0, &cut);
    ck(n == 4u && cut == 1u, "A: 5 bytes against 4 is cut to 4 and marked");
    n = rb_wr_copy_len(0x23bcu, 0x23bcu, 1, &cut);
    ck(n == 0x23bcu && cut == 0u, "B: full 0x23bc reply copies whole, not cut");
    n = rb_wr_copy_len(0x23bdu, 0x23bdu, 1, &cut);
    ck(n == 0x23bcu && cut == 1u, "B: one byte over the max is cut to the max");
    n = rb_wr_copy_len(0x2000u, 0x100u, 1, &cut);
    ck(n == 0x100u && cut == 1u, "B: the caller's capacity bounds the copy");
    n = rb_wr_copy_len(0u, 0x23bcu, 1, &cut);
    ck(n == 0u && cut == 0u, "zero-length reply copies nothing");
    n = rb_wr_copy_len(0x10000u, 0x10000u, 1, &cut);
    ck(n == 0x23bcu && cut == 1u, "a huge reply never copies past the max");
}

/* W5: pointer guard. Kernel addresses only, and the whole copy inside the window. */
static void case_ptr(void) {
    ck(rb_wr_ptr_ok(0xffffff8012345678ULL, 0x23bcu) == 1, "kalloc reply pointer is accepted");
    ck(rb_wr_ptr_ok(0xffffff7f80100000ULL, 0x23bcu) == 1, "kext-range pointer is accepted");
    ck(rb_wr_ptr_ok(0u, 4u) == 0, "a NULL reply pointer is refused");
    ck(rb_wr_ptr_ok(0x0000000100000000ULL, 4u) == 0, "a user-range pointer is refused");
    ck(rb_wr_ptr_ok(0xffffff7f7fffffffULL, 4u) == 0, "just below the window is refused");
    ck(rb_wr_ptr_ok(0xfffffffeffffff00ULL, 0x200u) == 0, "a copy that runs past the window top is refused");
    ck(rb_wr_ptr_ok(0xfffffffeffffff00ULL, 0x100u) == 1, "a copy that ends exactly at the window top is accepted");
    ck(rb_wr_ptr_ok(0u, 0u) == 1, "a zero-length copy needs no pointer");
}

/* A canned capture into slot B: Apple wrote 0x23bc bytes, `n` of them copied (the
 * rest cut), with a known pattern. */
static void fill_b(rb_wr_state_t *st, uint32_t n) {
    uint32_t i;
    for (i = 0u; i < n; i++)
        st->bytes[1][i] = (uint8_t)(i * 7u + 3u);
    rb_wr_commit(st, 1, 0u, RB_WR_API, 0x23bcu, 0x23bcu, 0x23bcu, n,
                 n < 0x23bcu ? 1u : 0u, 0u, 0xffffff80u);
}

/* W6: the seqlock and the try-lock. */
static void case_lock(void) {
    static rb_wr_state_t st;
    int got;
    st.busy = 0u; st.seq = 0u; st.dropped = 0u; st.calls = 0u;
    got = rb_wr_begin(&st);
    ck(got == 1, "begin on an idle state acquires");
    ck((st.seq & 1u) == 1u, "seq is odd while a capture is written");
    ck(rb_wr_begin(&st) == 0, "a second begin while held is refused");
    ck(st.dropped == 1u, "a refused begin is counted as dropped");
    rb_wr_end(&st);
    ck((st.seq & 1u) == 0u && st.seq == 2u, "seq is even after end");
    ck(st.busy == 0u, "end releases the try-lock");
    ck(rb_wr_begin(&st) == 1, "after end the lock is free again");
    rb_wr_end(&st);
    rb_wr_call(&st); rb_wr_call(&st);
    ck(st.calls == 2u, "call counter counts every entry");
}

/* W7: the commit records, and the snapshot packs exactly what was committed. */
static void case_pack(void) {
    static rb_wr_state_t st;
    static uint32_t dw[RB_WR_BLOB_DW + 16];
    uint32_t n, i;
    st.busy = 0u; st.seq = 0u; st.dropped = 0u; st.calls = 5u;
    rb_wr_set_route(&st, RB_WR_ROUTE_ON);
    ck(rb_wr_begin(&st) == 1, "pack: begin");
    st.bytes[0][0] = 0x11u; st.bytes[0][1] = 0x22u; st.bytes[0][2] = 0x33u; st.bytes[0][3] = 0x44u;
    rb_wr_commit(&st, 0, 0u, RB_WR_API, 4u, 4u, 4u, 4u, 0u, 0u, 0xffffff80u);
    fill_b(&st, 0x23bcu);
    rb_wr_end(&st);

    for (i = 0u; i < RB_WR_BLOB_DW + 16u; i++) dw[i] = 0xdeadbeefu;
    n = rb_wr_snapshot(&st, dw, RB_WR_BLOB_DW + 16u);
    ck(n == RB_WR_BLOB_DW, "pack returns the blob length");
    ck(dw[RB_WR_W_MAGIC] == RB_WR_MAGIC && dw[RB_WR_W_VER] == RB_WR_VER, "pack: magic and version");
    ck(dw[RB_WR_W_SEQ] == 2u, "pack: seq is the even value read");
    ck(dw[RB_WR_W_ROUTE] == RB_WR_ROUTE_ON && dw[RB_WR_W_CALLS] == 5u, "pack: route and calls");
    ck(dw[RB_WR_W_DROPPED] == 0u, "pack: no drops");
    ck(dw[RB_WR_W_SLOT_A + RB_WR_F_HITS] == 1u && dw[RB_WR_W_SLOT_A + RB_WR_F_COPIED] == 4u,
       "pack: slot A hit and copied");
    ck(dw[RB_WR_W_SLOT_B + RB_WR_F_HITS] == 1u && dw[RB_WR_W_SLOT_B + RB_WR_F_LEN] == 0x23bcu,
       "pack: slot B hit and length");
    ck(dw[RB_WR_W_SLOT_B + RB_WR_F_OUTHI] == 0xffffff80u, "pack: slot B outhi");
    ck(dw[RB_WR_W_SLOT_B + RB_WR_F_API] == RB_WR_API, "pack: api");
    ck(dw[RB_WR_PAY_A] == 0x44332211u, "pack: slot A payload is the 4 bytes, little-endian");
    {
        int ok = 1;
        for (i = 0u; i < 0x23bcu; i++) {
            const uint8_t b = (uint8_t)(((i * 7u) + 3u) & 0xffu);
            if (((const uint8_t *)(dw + RB_WR_PAY_B))[i] != b) { ok = 0; break; }
        }
        ck(ok, "pack: slot B payload matches the committed bytes");
    }
    ck(dw[RB_WR_PAY_B + RB_WR_REPLY_DW - 1u] != 0xdeadbeefu, "pack: the whole B payload is written");
    ck(dw[RB_WR_BLOB_DW] == 0xdeadbeefu, "pack: nothing past the blob is written");
}

/* W8: a partial B copy zero-fills the rest, so a decoder reading past `copied` sees zeros. */
static void case_partial(void) {
    static rb_wr_state_t st;
    static uint32_t dw[RB_WR_BLOB_DW];
    uint32_t n;
    st.busy = 0u; st.seq = 0u; st.dropped = 0u; st.calls = 1u;
    rb_wr_set_route(&st, RB_WR_ROUTE_ON);
    rb_wr_begin(&st);
    fill_b(&st, 0x40u);
    rb_wr_end(&st);
    n = rb_wr_snapshot(&st, dw, RB_WR_BLOB_DW);
    ck(n == RB_WR_BLOB_DW, "partial: packs");
    ck(dw[RB_WR_W_SLOT_B + RB_WR_F_COPIED] == 0x40u && dw[RB_WR_W_SLOT_B + RB_WR_F_LEN] == 0x23bcu,
       "partial: copied is 0x40 and len is the full 0x23bc Apple wrote");
    ck(dw[RB_WR_W_SLOT_B + RB_WR_F_CUT] == 1u, "partial: cut is set because the copy is shorter than the reply");
    {
        const uint8_t *pb = (const uint8_t *)(dw + RB_WR_PAY_B);
        ck(pb[0x3f] == (uint8_t)((0x3fu * 7u + 3u) & 0xffu), "partial: last copied byte is real");
        ck(pb[0x40] == 0u && pb[0x23bb] == 0u, "partial: bytes past copied are zero");
    }
}

/* W9: a torn or mid-write state publishes nothing (rule 20: never a half capture). */
static void case_torn(void) {
    static rb_wr_state_t st;
    static uint32_t dw[RB_WR_BLOB_DW];
    st.busy = 0u; st.seq = 0u; st.dropped = 0u; st.calls = 0u;
    ck(rb_wr_snapshot(&st, dw, RB_WR_BLOB_DW) == RB_WR_BLOB_DW, "torn: idle state packs");
    rb_wr_begin(&st);
    ck(rb_wr_snapshot(&st, dw, RB_WR_BLOB_DW) == 0u, "torn: a state mid-write packs nothing");
    rb_wr_end(&st);
    ck(rb_wr_snapshot(&st, dw, RB_WR_BLOB_DW) == RB_WR_BLOB_DW, "torn: packs again after end");
    ck(rb_wr_snapshot(&st, dw, RB_WR_BLOB_DW - 1u) == 0u, "torn: a short buffer packs nothing");
}

/* W10: the drop path counts, and a dropped capture changes no slot. */
static void case_drop(void) {
    static rb_wr_state_t st;
    st.busy = 0u; st.seq = 0u; st.dropped = 0u; st.calls = 0u;
    rb_wr_begin(&st);
    ck(rb_wr_begin(&st) == 0 && rb_wr_begin(&st) == 0, "drop: held lock refuses every begin");
    ck(st.dropped == 2u, "drop: each refusal counted");
    ck(st.s[0].hits == 0u && st.s[1].hits == 0u, "drop: no slot changed by a refused capture");
    rb_wr_end(&st);
}

int wrangler_tests(void) {
    int before = fails;
    case_constants();
    case_wanted();
    case_select();
    case_copy();
    case_ptr();
    case_lock();
    case_pack();
    case_partial();
    case_torn();
    case_drop();
    printf("wrangler: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef RB_WRANGLER_STANDALONE
int main(void) {
    int n = wrangler_tests();
    return n ? 1 : 0;
}
#endif
