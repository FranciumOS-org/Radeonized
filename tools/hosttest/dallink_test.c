/* 3dlc: the fail-safe link cap patch table (src/common/rb_dallink.h).
 *
 * Guards, each with a case that only passes when that guard is present (rule 48):
 *   G1 the plan refuses in priority order: disarmed, OS, text, then the count
 *   G2 the count must be EXACTLY four: zero, three and five all refuse
 *   G3 the scan counts whole matches only: a decoy with one byte off, and a
 *      pattern straddling the end of the span, are not counted (S1, S2)
 *   G4 the window check reads all ten bytes: each single-byte edit refuses (W1)
 *   G5 the post-write verdict: a lock failure and a readback mismatch are
 *      distinct codes (A1, A2)
 *   G6 the changed bit is per byte and is 0 for an unchanged image (C0, C1)
 *   G7 the new bytes say lane_count 2 and link_rate 0x0a, and the stock bytes say
 *      1 and 6 (the flag's values match the immediate)
 *   G8 a simulated apply on a buffer: four sites go stock -> new, the stock
 *      pattern is gone, the new bytes read back, changed is 1
 *   G9 when build/re/AMDRadeonX6000Framebuffer exists (25G342 extract), the four
 *      sites are found at the journal offsets and nowhere else (skipped if absent)
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/rb_dallink.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dallink: %s\n", what); fails++; }
}

static void put_stock(uint8_t *b, uint64_t at) { memcpy(b + at, rb_dlc_stock, RB_DLC_PAT_LEN); }
static void put_new(uint8_t *b, uint64_t at)   { memcpy(b + at, rb_dlc_new, RB_DLC_PAT_LEN); }

static void case_plan(void) {
    ck(rb_dlc_plan(0, 1, 1, 4) == RB_DLC_V_DISARMED, "G1 disarmed refuses first");
    ck(rb_dlc_plan(0, 0, 0, 0) == RB_DLC_V_DISARMED, "G1 disarmed beats OS, text and count");
    ck(rb_dlc_plan(1, 0, 1, 4) == RB_DLC_V_OS_UNMEASURED, "G1 unmeasured OS refuses");
    ck(rb_dlc_plan(1, 1, 0, 4) == RB_DLC_V_TEXT_REFUSED, "G1 text range refuses");
    ck(rb_dlc_plan(1, 0, 0, 0) == RB_DLC_V_OS_UNMEASURED, "G1 OS beats text");
    ck(rb_dlc_plan(1, 1, 1, 0) == RB_DLC_V_NO_MATCH, "G2 zero matches is NO_MATCH");
    ck(rb_dlc_plan(1, 1, 1, 3) == RB_DLC_V_COUNT_MISMATCH, "G2 three matches refuses");
    ck(rb_dlc_plan(1, 1, 1, 5) == RB_DLC_V_COUNT_MISMATCH, "G2 five matches refuses");
    ck(rb_dlc_plan(1, 1, 1, 4) == RB_DLC_V_READY, "G2 exactly four is READY");
}

static void case_scan(void) {
    uint8_t buf[256];
    uint8_t one[RB_DLC_PAT_LEN + 1];
    memset(one, 0, sizeof one);
    uint64_t offs[RB_DLC_SITES];
    uint8_t edge[40];   /* the span is 30; the buffer holds a write past it */
    uint32_t n;

    memset(buf, 0, sizeof buf);
    put_stock(buf, 10); put_stock(buf, 40); put_stock(buf, 100); put_stock(buf, 200);
    /* decoys: last byte off, first byte off */
    memcpy(buf + 60, rb_dlc_stock, RB_DLC_PAT_LEN); buf[60 + 9] = 0x07;
    memcpy(buf + 80, rb_dlc_stock, RB_DLC_PAT_LEN); buf[80] = 0x49;
    n = rb_dlc_scan(buf, sizeof buf, offs);
    ck(n == 4u, "G3 four whole matches counted, decoys not");
    ck(offs[0] == 10u && offs[1] == 40u && offs[2] == 100u && offs[3] == 200u,
       "G3 offsets in scan order");

    /* S2 boundary: a pattern ending exactly at the span counts, one past does not */
    memset(edge, 0, sizeof edge);
    put_stock(edge, 20);                       /* ends at 30 == span: a match */
    ck(rb_dlc_scan(edge, 30, NULL) == 1u, "G3 positive control: match ending at span");
    memset(edge, 0, sizeof edge);
    put_stock(edge, 21);                       /* ends at 31 > span: not a match */
    ck(rb_dlc_scan(edge, 30, NULL) == 0u, "G3 straddling the span end is not counted");

    /* S1: a span shorter than the pattern, and a NULL base */
    ck(rb_dlc_scan(one, RB_DLC_PAT_LEN - 1u, NULL) == 0u, "G3 span shorter than pattern");
    ck(rb_dlc_scan(NULL, 256u, NULL) == 0u, "G3 NULL base counts nothing");
}

static void case_window(void) {
    uint8_t w[RB_DLC_PAT_LEN];
    uint32_t j;
    memcpy(w, rb_dlc_stock, RB_DLC_PAT_LEN);
    ck(rb_dlc_window_eq(w, 0u) == 1u, "G4 stock window reads as stock");
    ck(rb_dlc_window_eq(w, 1u) == 0u, "G4 stock window is not new");
    for (j = 0u; j < RB_DLC_PAT_LEN; j++) {
        uint8_t t[RB_DLC_PAT_LEN];
        memcpy(t, rb_dlc_stock, RB_DLC_PAT_LEN);
        t[j] ^= 0x01u;
        if (rb_dlc_window_eq(t, 0u) != 0u) { ck(0, "G4 a one-byte edit must refuse as stock"); }
    }
    memcpy(w, rb_dlc_new, RB_DLC_PAT_LEN);
    ck(rb_dlc_window_eq(w, 1u) == 1u, "G4 new window reads as new");
    ck(rb_dlc_window_eq(NULL, 0u) == 0u, "G4 NULL window refuses");
}

static void case_after(void) {
    ck(rb_dlc_after(0u, 1u) == RB_DLC_V_LOCK_FAILED, "G5 lock failure is LOCK_FAILED");
    ck(rb_dlc_after(1u, 0u) == RB_DLC_V_READBACK, "G5 readback mismatch is READBACK");
    ck(rb_dlc_after(1u, 1u) == RB_DLC_V_PATCHED, "G5 lock and readback is PATCHED");
    ck(rb_dlc_after(0u, 0u) == RB_DLC_V_LOCK_FAILED, "G5 lock failure beats readback");
}

static void case_changed(void) {
    uint8_t a[RB_DLC_SITES * RB_DLC_PAT_LEN];
    uint8_t b[RB_DLC_SITES * RB_DLC_PAT_LEN];
    memset(a, 0x33, sizeof a);
    memcpy(b, a, sizeof b);
    ck(rb_dlc_changed(a, b, sizeof a) == 0u, "G6 identical image is not changed");
    b[sizeof b - 1u] ^= 0x80u;
    ck(rb_dlc_changed(a, b, sizeof a) == 1u, "G6 a last-byte difference is changed");
    ck(rb_dlc_changed(NULL, b, sizeof b) == 0u, "G6 NULL refuses");
}

static void case_imm(void) {
    ck(rb_dlc_imm_lo(rb_dlc_stock) == RB_DLC_LANES_STOCK, "G7 stock lane_count 1");
    ck(rb_dlc_imm_hi(rb_dlc_stock) == RB_DLC_RATE_STOCK, "G7 stock link_rate 6");
    ck(rb_dlc_imm_lo(rb_dlc_new) == RB_DLC_LANES_NEW, "G7 new lane_count 2");
    ck(rb_dlc_imm_hi(rb_dlc_new) == RB_DLC_RATE_NEW, "G7 new link_rate 0x0a");
    ck(rb_dlc_new[0] == 0x48 && rb_dlc_new[1] == 0xb8, "G7 same movabsq opcode");
}

static void case_apply_sim(void) {
    uint8_t img[256];
    uint8_t before[RB_DLC_SITES * RB_DLC_PAT_LEN];
    uint8_t after[RB_DLC_SITES * RB_DLC_PAT_LEN];
    uint64_t offs[RB_DLC_SITES];
    uint32_t s, allNow = 1u;

    memset(img, 0x90, sizeof img);
    put_stock(img, 10); put_stock(img, 40); put_stock(img, 100); put_stock(img, 200);
    ck(rb_dlc_scan(img, sizeof img, offs) == RB_DLC_SITES, "G8 sim sees four sites");
    for (s = 0u; s < RB_DLC_SITES; s++) {
        memcpy(before + s * RB_DLC_PAT_LEN, img + offs[s], RB_DLC_PAT_LEN);
        put_new(img, offs[s]);
    }
    for (s = 0u; s < RB_DLC_SITES; s++) {
        memcpy(after + s * RB_DLC_PAT_LEN, img + offs[s], RB_DLC_PAT_LEN);
        if (!rb_dlc_window_eq(img + offs[s], 1u)) { allNow = 0u; }
    }
    ck(rb_dlc_scan(img, sizeof img, NULL) == 0u, "G8 no stock pattern left after the write");
    ck(allNow == 1u, "G8 every site reads back as new");
    ck(rb_dlc_after(1u, allNow) == RB_DLC_V_PATCHED, "G8 verdict PATCHED");
    ck(rb_dlc_changed(before, after, sizeof before) == 1u, "G8 changed is 1");
    ck(rb_dlc_plan(1, 1, 1, 0) == RB_DLC_V_NO_MATCH, "G8 a second run finds nothing (idempotent)");
}

static void case_disk(void) {
    /* G9: the extract from tools/re. Skipped when absent (make clean removes it). */
    static const uint64_t want[RB_DLC_SITES] = { 0x6b173u, 0x192a8du, 0x192d7cu, 0x192fa3u };
    const char *path = "build/re/AMDRadeonX6000Framebuffer";
    FILE *f = fopen(path, "rb");
    uint8_t *img;
    long len;
    uint64_t offs[RB_DLC_SITES];
    uint32_t n, s;

    if (!f) { printf("dallink_test: G9 skipped (no %s)\n", path); return; }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); ck(0, "G9 seek"); return; }
    len = ftell(f);
    rewind(f);
    img = malloc((size_t)len);
    if (!img || fread(img, 1u, (size_t)len, f) != (size_t)len) {
        free(img); fclose(f); ck(0, "G9 read"); return;
    }
    fclose(f);
    n = rb_dlc_scan(img, (uint64_t)len, offs);
    ck(n == RB_DLC_SITES, "G9 exactly four matches in the 25G342 extract");
    for (s = 0u; s < RB_DLC_SITES && s < n; s++) {
        ck(offs[s] == want[s], "G9 site at the journal offset");
    }
    ck(rb_dlc_plan(1, 1, 1, n) == RB_DLC_V_READY, "G9 the extract is READY");
    free(img);
}

int dallink_tests(void) {
    fails = 0;
    case_plan();
    case_scan();
    case_window();
    case_after();
    case_changed();
    case_imm();
    case_apply_sim();
    case_disk();
    if (fails == 0) printf("dallink_test: all passed\n");
    return fails;
}
