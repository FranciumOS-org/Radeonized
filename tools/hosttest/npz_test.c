/* 3bnd-bm: -rbgpudalnopipe0, the free-pipe picker patch (src/common/rb_npz.h).
 *
 * Checks the byte tables against the bytes read from build/re (site c009736,
 * loop c009749), the scan (exact one match, straddle, short span, NULL), the
 * pre-write plan (every refusal code), the window and readback compares, and
 * the changed bit. The kext-side write and the counters live in the plugin.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_npz.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL npz: %s\n", what); fails++; }
}

/* Bytes of build/re/AMDRadeonX6000Framebuffer at c009736 (19) and c009749 (15),
 * read with xxd at file offset 0xb5736 and 0xb5749. */
static const uint8_t binary_site[19] = {
    0x48, 0x85, 0xc9, 0x0f, 0x84, 0xa7, 0x00, 0x00, 0x00,
    0x49, 0x8d, 0x86, 0xf0, 0x01, 0x00, 0x00, 0x45, 0x31, 0xed };
static const uint8_t binary_loop[15] = {
    0x48, 0x83, 0x38, 0x00, 0x74, 0x13, 0x49, 0xff, 0xc5,
    0x48, 0x05, 0x30, 0x05, 0x00, 0x00 };

static uint8_t buf[320];

int npz_tests(void);

int npz_tests(void) {
    uint64_t offs[RB_NPZ_SITES];
    uint8_t live[RB_NPZ_PAT_LEN];
    uint8_t before[RB_NPZ_PAT_LEN], after[RB_NPZ_PAT_LEN];
    fails = 0;

    /* tables: the stock table is the binary's bytes, the new site is the spec */
    ck(RB_NPZ_SITE_LEN == 19u && RB_NPZ_LOOP_LEN == 15u && RB_NPZ_PAT_LEN == 34u,
       "lengths are 19 + 15");
    ck(RB_NPZ_SITES == 1u, "exactly one site");
    ck(memcmp(rb_npz_stock, binary_site, 19) == 0, "stock site = binary c009736");
    ck(memcmp(rb_npz_stock + 19, binary_loop, 15) == 0, "stock loop = binary c009749");
    ck(rb_npz_new[0] == 0x49 && rb_npz_new[1] == 0x8d && rb_npz_new[2] == 0x86,
       "new site starts leaq (%r14)");
    ck(rb_npz_new[3] == 0x20 && rb_npz_new[4] == 0x07 && rb_npz_new[5] == 0 && rb_npz_new[6] == 0,
       "lea disp 0x720 = 0x1f0 + 0x530");
    ck(rb_npz_new[7] == 0x41 && rb_npz_new[8] == 0xbd && rb_npz_new[9] == 1 && rb_npz_new[10] == 0,
       "mov $1,%r13d");
    ck(rb_npz_new[13] == 0x66 && rb_npz_new[14] == 0x0f && rb_npz_new[15] == 0x1f &&
       rb_npz_new[16] == 0x44 && rb_npz_new[17] == 0 && rb_npz_new[18] == 0,
       "6-byte nop tail");

    /* scan: one stock copy at offset 40 */
    memset(buf, 0x90, sizeof(buf));
    memcpy(buf + 40, rb_npz_stock, RB_NPZ_PAT_LEN);
    ck(rb_npz_scan(buf, sizeof(buf), offs) == 1u, "one copy -> one match");
    ck(offs[0] == 40u, "match offset is 40");

    /* two copies -> two matches, refused by the plan */
    memcpy(buf + 100, rb_npz_stock, RB_NPZ_PAT_LEN);
    ck(rb_npz_scan(buf, sizeof(buf), offs) == 2u, "two copies -> two matches");
    ck(rb_npz_plan(1, 1, 1, 2u) == RB_NPZ_V_AMBIGUOUS, "two matches refused");

    /* no copy */
    memset(buf, 0x90, sizeof(buf));
    ck(rb_npz_scan(buf, sizeof(buf), offs) == 0u, "no copy -> zero");

    /* a copy whose loop tail differs is not a match (the loop is part of the key) */
    memcpy(buf + 40, rb_npz_stock, RB_NPZ_PAT_LEN);
    buf[40 + 25] ^= 0x01;
    ck(rb_npz_scan(buf, sizeof(buf), offs) == 0u, "loop tail differs -> no match");

    /* a copy straddling the end of the span is not an occurrence (S2) */
    memset(buf, 0x90, sizeof(buf));
    memcpy(buf + 236, rb_npz_stock, RB_NPZ_PAT_LEN);   /* ends at 270 */
    ck(rb_npz_scan(buf, 269u, offs) == 0u, "straddling copy not counted");
    ck(rb_npz_scan(buf, 270u, offs) == 1u, "same copy counted once the span covers it");

    /* short span and NULL (S1) */
    ck(rb_npz_scan(buf, RB_NPZ_PAT_LEN - 1u, offs) == 0u, "span shorter than pattern");
    ck(rb_npz_scan(NULL, 256u, offs) == 0u, "NULL base");

    /* plan: each refusal code, then ready */
    ck(rb_npz_plan(0, 1, 1, 1u) == RB_NPZ_V_DISARMED, "P1 disarmed refuses");
    ck(rb_npz_plan(1, 0, 1, 1u) == RB_NPZ_V_OS_UNMEASURED, "P2 OS unmeasured refuses");
    ck(rb_npz_plan(1, 1, 0, 1u) == RB_NPZ_V_TEXT_REFUSED, "P3 text range refuses");
    ck(rb_npz_plan(1, 1, 1, 0u) == RB_NPZ_V_NO_MATCH, "P4 zero matches refuse");
    ck(rb_npz_plan(1, 1, 1, 1u) == RB_NPZ_V_READY, "one match, all gates -> ready");

    /* window: stock, new site + stock tail, and partial writes */
    memcpy(live, rb_npz_stock, RB_NPZ_PAT_LEN);
    ck(rb_npz_window_eq(live, 0u) == 1u, "stock window is stock");
    ck(rb_npz_window_eq(live, 1u) == 0u, "stock window is not new");
    memcpy(live, rb_npz_new, RB_NPZ_SITE_LEN);
    memcpy(live + RB_NPZ_SITE_LEN, binary_loop, RB_NPZ_LOOP_LEN);
    ck(rb_npz_window_eq(live, 1u) == 1u, "new site + stock tail is new");
    ck(rb_npz_window_eq(live, 0u) == 0u, "new site is not stock");
    live[RB_NPZ_PAT_LEN - 1u] ^= 0x01;
    ck(rb_npz_window_eq(live, 1u) == 0u, "W1 loop tail byte differs -> refuse");
    ck(rb_npz_window_eq(NULL, 1u) == 0u, "NULL window refuses");

    /* after: lock failure, readback failure, patched */
    ck(rb_npz_after(0u, 1u) == RB_NPZ_V_LOCK_FAILED, "A1 lock failure");
    ck(rb_npz_after(1u, 0u) == RB_NPZ_V_READBACK, "A2 readback mismatch");
    ck(rb_npz_after(1u, 1u) == RB_NPZ_V_PATCHED, "patched");

    /* changed: per byte over the full window */
    memcpy(before, rb_npz_stock, RB_NPZ_PAT_LEN);
    memcpy(after, rb_npz_stock, RB_NPZ_PAT_LEN);
    ck(rb_npz_changed(before, after, RB_NPZ_PAT_LEN) == 0u, "same bytes -> not changed");
    memcpy(after, rb_npz_new, RB_NPZ_SITE_LEN);
    ck(rb_npz_changed(before, after, RB_NPZ_PAT_LEN) == 1u, "site rewritten -> changed");
    ck(rb_npz_changed(NULL, after, RB_NPZ_PAT_LEN) == 0u, "NULL before -> not changed");

    printf("npz: %s\n", fails ? "FAILED" : "passed");
    return fails ? 1 : 0;
}
