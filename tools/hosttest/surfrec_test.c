/* surfrec_test.c: 3bnd-dh - RBSurfRec pure logic (src/common/rb_surfrec.h).
 *
 * Each guard has a case in which that guard is the only one failing, so a break of that
 * guard flips exactly that case (rule 48). The prologue bytes are the 25G342 entry of
 * IOAccelSharedUserClient2::new_resource (objdump: 55 48 89 e5 41, then push r15). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_surfrec.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL surfrec: %s\n", what); fails++; }
}

static void case_prologue(void) {
    static const uint8_t good[] = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56 };
    uint8_t bad[sizeof(good)];
    uint32_t i;
    ck(rb_surfrec_prologue_ok(good) == 1, "prologue: 25G342 entry bytes pass");
    ck(rb_surfrec_prologue_ok(0) == 0, "prologue: NULL refused");
    for (i = 0u; i < RB_SURFREC_PRO_N; i++) {
        memcpy(bad, good, sizeof(good));
        bad[i] ^= 0x01u;
        ck(rb_surfrec_prologue_ok(bad) == 0, "guard prologue: any changed byte of the five refuses");
    }
    {   /* a relative jump in the first five bytes must never pass */
        static const uint8_t jmp[] = { 0xe9, 0x00, 0x00, 0x00, 0x00 };
        ck(rb_surfrec_prologue_ok(jmp) == 0, "guard branch: jmp rel32 first refuses");
    }
}

static void case_ptr(void) {
    ck(rb_surfrec_ptr_ok(0xffffff8012345678ull) == 1, "ptr: kalloc pointer passes");
    ck(rb_surfrec_ptr_ok(0u) == 0, "guard ptr: NULL refused");
    ck(rb_surfrec_ptr_ok(0x0000000100000000ull) == 0, "guard ptr: user-range address refused");
    ck(rb_surfrec_ptr_ok(0xffffff7f80000000ull) == 0, "guard ptr: kext-range address refused (below kalloc floor)");
    ck(rb_surfrec_ptr_ok(0xffffff8012345679ull) == 0, "guard ptr: unaligned pointer refused");
}

static void case_match(void) {
    uint32_t a[RB_SURFREC_ARGS];
    uint32_t i;
    for (i = 0u; i < RB_SURFREC_ARGS; i++) a[i] = 0u;
    ck(rb_surfrec_match(a, RB_SURFREC_ARGS) == 0u, "match: zeros do not match");
    a[3] = RB_SURFREC_W; a[7] = RB_SURFREC_HGT;
    ck(rb_surfrec_match(a, RB_SURFREC_ARGS) == RB_SURFREC_F_MATCH, "match: 1280 and 720 both present match");
    a[7] = 0u; a[9] = RB_SURFREC_HGT;
    ck(rb_surfrec_match(a, RB_SURFREC_ARGS) == RB_SURFREC_F_MATCH, "match: order does not matter");
    for (i = 0u; i < RB_SURFREC_ARGS; i++) a[i] = 0u;
    a[5] = RB_SURFREC_W;
    ck(rb_surfrec_match(a, RB_SURFREC_ARGS) == 0u, "guard match: width alone does not match");
    a[5] = 0u; a[6] = RB_SURFREC_HGT;
    ck(rb_surfrec_match(a, RB_SURFREC_ARGS) == 0u, "guard match: height alone does not match");
    ck(rb_surfrec_match(0, RB_SURFREC_ARGS) == 0u, "guard match: NULL args do not match");
}

static void case_slot(void) {
    ck(rb_surfrec_slot(0u, RB_SURFREC_N) == 0u, "slot: first call goes to slot 0");
    ck(rb_surfrec_slot(RB_SURFREC_N - 1u, RB_SURFREC_N) == RB_SURFREC_N - 1u, "slot: last slot");
    ck(rb_surfrec_slot(RB_SURFREC_N, RB_SURFREC_N) == 0u, "guard slot: wraps to 0");
    ck(rb_surfrec_slot(RB_SURFREC_N * 1000ull + 5u, RB_SURFREC_N) == 5u, "guard slot: wraps after many calls");
}

static void case_layout(void) {
    uint32_t h[RB_SURFREC_HDR];
    ck(RB_SURFREC_ENTRY == 4u + RB_SURFREC_ARGS + RB_SURFREC_RET, "layout: entry is seq, pid, ret, flags, args, ret");
    ck(RB_SURFREC_BLOB_DW == RB_SURFREC_HDR + (RB_SURFREC_N + RB_SURFREC_M) * RB_SURFREC_ENTRY,
       "layout: blob size is header plus both rings");
    ck(rb_surfrec_header(h, 1u, 0u, 7u, 3u, 7u, 3u) == RB_SURFREC_HDR, "header: returns its own size");
    ck(h[0] == RB_SURFREC_MAGIC && h[1] == 7u && h[2] == 1u && h[4] == 3u && h[5] == RB_SURFREC_ENTRY,
       "header: magic, total, routed, matched, entry size");
    ck(RB_SURFREC_PUB_BIT == 11u, "layout: publish bit is free (10 is TXLOG)");
}

static void case_codes(void) {
    ck(RB_SURFREC_WHY_OK == 0 && RB_SURFREC_WHY_ROUTE == 4, "codes: why values as recorded");
    ck((RB_SURFREC_F_MATCH | RB_SURFREC_F_PTRBAD | RB_SURFREC_F_RETBAD) == 0x7u, "codes: flag bits distinct");
}

int surfrec_tests(void) {
    int before = fails;
    case_prologue();
    case_ptr();
    case_match();
    case_slot();
    case_layout();
    case_codes();
    if (fails == before) { printf("surfrec: ok\n"); }
    return fails - before;
}
