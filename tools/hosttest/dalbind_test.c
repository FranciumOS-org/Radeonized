/* dalbind_test.c: 3bnd - the -rbgpudalbind decision logic (src/common/rb_dalbind.h).
 *
 * Every refusal code has a case in which THAT guard is the only one failing,
 * so a break of that guard flips exactly that case (rule 48). The precedence
 * cases show the order: an earlier guard wins over a later one. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dalbind.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dalbind: %s\n", what); fails++; }
}

/* A fully-good stage-1 input; each case flips one argument. */
static uint32_t pre_good(void) {
    return rb_dalbind_pre(1, 1, 1, 1, RB_DALBIND_FB_IDX, 1, 3u, 1, 1);
}

static void case_fnv(void) {
    /* Published FNV-1a 64 vectors. */
    ck(rb_dalbind_fnv1a((const uint8_t *)"", 0) == 0xcbf29ce484222325ULL,
       "fnv1a of empty input is the offset basis");
    ck(rb_dalbind_fnv1a((const uint8_t *)"a", 1) == 0xaf63dc4c8601ec8cULL,
       "fnv1a of 'a' matches the published vector");
    ck(rb_dalbind_fnv1a((const uint8_t *)"foobar", 6) == 0x85944171f73967e8ULL,
       "fnv1a of 'foobar' matches the published vector");
}

static void case_ptr(void) {
    ck(rb_dalbind_heap_ok(0xffffff8000000008ULL) == 1, "aligned heap floor+8 is ok");
    ck(rb_dalbind_heap_ok(0xffffff8000000004ULL) == 0, "misaligned heap pointer refused");
    ck(rb_dalbind_heap_ok(0xffffff7f80000000ULL) == 0, "text address is not a heap pointer");
    ck(rb_dalbind_heap_ok(0u) == 0, "NULL is not a heap pointer");
    ck(rb_dalbind_text_ok(0xffffff7fb9594810ULL) == 1, "vtable in kext text band is ok");
    ck(rb_dalbind_text_ok(0xffffff8000000000ULL) == 0, "heap address is not text");
    ck(rb_dalbind_text_ok(0u) == 0, "NULL is not text");
}

static void case_good(void) {
    ck(pre_good() == RB_DALBIND_OK, "all-good pre-stage is OK");
    ck(rb_dalbind_link(1, 1, 1) == RB_DALBIND_OK, "all-good link stage is OK");
    ck(rb_dalbind_conn(1) == RB_DALBIND_OK, "connected is OK");
}

/* One guard per case. Each case is the good input with ONE term flipped. */
static void case_guard_armed(void) {
    ck(rb_dalbind_pre(0, 1, 1, 1, 1, 1, 3u, 1, 1) == RB_DALBIND_W_NOT_ARMED,
       "guard armed: disarmed refuses with NOT_ARMED");
}
static void case_guard_os(void) {
    ck(rb_dalbind_pre(1, 0, 1, 1, 1, 1, 3u, 1, 1) == RB_DALBIND_W_OS,
       "guard os: an OS the row does not claim refuses with OS");
}
static void case_guard_fnhash(void) {
    ck(rb_dalbind_pre(1, 1, 0, 1, 1, 1, 3u, 1, 1) == RB_DALBIND_W_FNHASH,
       "guard fnhash: a non-25G342 build refuses with FNHASH");
}
static void case_guard_self(void) {
    ck(rb_dalbind_pre(1, 1, 1, 0, 1, 1, 3u, 1, 1) == RB_DALBIND_W_SELF,
       "guard self: unusable framebuffer pointer refuses with SELF");
}
static void case_guard_idx(void) {
    ck(rb_dalbind_pre(1, 1, 1, 1, 0u, 1, 3u, 1, 1) == RB_DALBIND_W_NOT_IDX1,
       "guard idx: index 0 is NOT_IDX1 (nothing to do)");
    ck(rb_dalbind_pre(1, 1, 1, 1, 2u, 1, 3u, 1, 1) == RB_DALBIND_W_NOT_IDX1,
       "guard idx: index 2 is NOT_IDX1");
}
static void case_guard_ctrl(void) {
    ck(rb_dalbind_pre(1, 1, 1, 1, 1, 0, 3u, 1, 1) == RB_DALBIND_W_CTRL,
       "guard ctrl: unusable controller refuses with CTRL");
}
static void case_guard_nlinks(void) {
    ck(rb_dalbind_pre(1, 1, 1, 1, 1, 1, 2u, 1, 1) == RB_DALBIND_W_NLINKS,
       "guard nlinks: count 2 (not above index 2) refuses");
    ck(rb_dalbind_pre(1, 1, 1, 1, 1, 1, 0u, 1, 1) == RB_DALBIND_W_NLINKS,
       "guard nlinks: count 0 refuses");
}
static void case_guard_dispa(void) {
    ck(rb_dalbind_pre(1, 1, 1, 1, 1, 1, 3u, 0, 1) == RB_DALBIND_W_DISP_A,
       "guard dispA: unusable path A refuses with DISP_A");
}
static void case_guard_dispb(void) {
    ck(rb_dalbind_pre(1, 1, 1, 1, 1, 1, 3u, 1, 0) == RB_DALBIND_W_DISP_B,
       "guard dispB: unusable path B refuses with DISP_B");
}
static void case_guard_linknull(void) {
    ck(rb_dalbind_link(0, 1, 1) == RB_DALBIND_W_LINK_NULL,
       "guard linkNull: unusable getLink(2) result refuses");
}
static void case_guard_mismatch(void) {
    ck(rb_dalbind_link(1, 0, 1) == RB_DALBIND_W_LINK_MISMATCH,
       "guard mismatch: getLink(2) != array entry refuses");
}
static void case_guard_vt(void) {
    ck(rb_dalbind_link(1, 1, 0) == RB_DALBIND_W_VT_LINK,
       "guard vt: unusable link vtable or slot refuses");
}
static void case_guard_conn(void) {
    ck(rb_dalbind_conn(0) == RB_DALBIND_W_NOT_CONN,
       "guard conn: disconnected link is never streamed");
}

/* Precedence: the earlier guard wins. */
static void case_precedence(void) {
    ck(rb_dalbind_pre(0, 0, 0, 0, 0u, 0, 0u, 0, 0) == RB_DALBIND_W_NOT_ARMED,
       "precedence: NOT_ARMED outranks everything");
    ck(rb_dalbind_pre(1, 0, 0, 0, 0u, 0, 0u, 0, 0) == RB_DALBIND_W_OS,
       "precedence: OS outranks FNHASH");
    ck(rb_dalbind_pre(1, 1, 0, 0, 0u, 0, 0u, 0, 0) == RB_DALBIND_W_FNHASH,
       "precedence: FNHASH outranks SELF");
    ck(rb_dalbind_pre(1, 1, 1, 0, 0u, 0, 0u, 0, 0) == RB_DALBIND_W_SELF,
       "precedence: SELF outranks NOT_IDX1 (a bad pointer is not 'index 0')");
    ck(rb_dalbind_pre(1, 1, 1, 1, 0u, 0, 0u, 0, 0) == RB_DALBIND_W_NOT_IDX1,
       "precedence: NOT_IDX1 outranks CTRL (index 0 never reads the controller)");
    ck(rb_dalbind_pre(1, 1, 1, 1, 1, 0, 0u, 0, 0) == RB_DALBIND_W_CTRL,
       "precedence: CTRL outranks NLINKS");
    ck(rb_dalbind_pre(1, 1, 1, 1, 1, 1, 0u, 0, 0) == RB_DALBIND_W_NLINKS,
       "precedence: NLINKS outranks DISP_A");
    ck(rb_dalbind_pre(1, 1, 1, 1, 1, 1, 3u, 0, 0) == RB_DALBIND_W_DISP_A,
       "precedence: DISP_A outranks DISP_B");
}

static void case_readback(void) {
    ck(rb_dalbind_readback(2u, 2u, 2u) == RB_DALBIND_OK, "both readbacks agree: applied");
    ck(rb_dalbind_readback(2u, 0u, 2u) == RB_DALBIND_W_READBACK, "B not read back refuses READBACK");
    ck(rb_dalbind_readback(0u, 2u, 2u) == RB_DALBIND_W_READBACK, "A not read back refuses READBACK");
}

static void case_guard_readback(void) {
    ck(rb_dalbind_readback(0u, 0u, 2u) == RB_DALBIND_W_READBACK,
       "guard readback: neither object read back refuses");
}

static void case_fn_ok(void) {
    static const uint8_t blob[RB_DALBIND_FN_BYTES] = { 0 };
    ck(rb_dalbind_fn_ok(0, RB_DALBIND_FN_BYTES) == 0, "NULL bytes refused");
    ck(rb_dalbind_fn_ok(blob, RB_DALBIND_FN_BYTES - 1u) == 0, "short length refused");
    ck(rb_dalbind_fn_ok(blob, RB_DALBIND_FN_BYTES) == 0,
       "zeroed bytes do not hash to the 25G342 value");
}

static void case_constants(void) {
    ck(RB_DALBIND_FB_IDX == 1u, "bound framebuffer is index 1");
    ck(RB_DALBIND_LINK_IDX == 2u, "bound link is DAL link index 2");
    ck(RB_DALBIND_OFF_IDX == 0x1e0u, "guard byte offset 0x1e0 (disassembly)");
    ck(RB_DALBIND_OFF_DISP_A == 0x81d0u && RB_DALBIND_OFF_DISP_B == 0x81c8u,
       "display object offsets 0x81d0/0x81c8 (disassembly)");
    ck(RB_DALBIND_CTRL_NLINKS == 0x120u && RB_DALBIND_CTRL_LINKS == 0x128u,
       "controller link count/array offsets 0x120/0x128 (3ext-d)");
    ck(RB_DALBIND_VT_GETLINK == 0x8e8u && RB_DALBIND_VT_ISCONN == 0x188u
       && RB_DALBIND_VT_SETSTREAM == 0x1b8u,
       "vtable call offsets 0x8e8/0x188/0x1b8 (disassembly)");
    ck(RB_DALBIND_DISP_CONN == 0x719u && RB_DALBIND_DISP_BOUND == 0xd0u
       && RB_DALBIND_DISP_LINK == 0xecu,
       "display fields 0x719/0xd0/0xec (disassembly)");
}

int dalbind_tests(void) {
    int before = fails;
    case_fnv();
    case_ptr();
    case_good();
    case_guard_armed();
    case_guard_os();
    case_guard_fnhash();
    case_guard_self();
    case_guard_idx();
    case_guard_ctrl();
    case_guard_nlinks();
    case_guard_dispa();
    case_guard_dispb();
    case_guard_linknull();
    case_guard_mismatch();
    case_guard_vt();
    case_guard_conn();
    case_precedence();
    case_fn_ok();
    case_readback();
    case_guard_readback();
    case_constants();
    if (fails == before) { printf("dalbind: ok\n"); }
    return fails - before;
}
