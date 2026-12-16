/* 3nwt: the early-stop patch table, its wildcard windows, its decision codes
 * and the poll arithmetic behind the count patches.
 *
 * The patterns are copied here as LITERALS from the on-disk
 * AMDRadeonX6000Framebuffer (25G342), not from the macros, so a typo in a macro
 * is caught rather than copied. tools/re/nwtscan.c verifies each pattern
 * against the binary: exactly one match, and zero with one identity byte
 * flipped (3nwt-b report).
 *
 * A break-it sweep removes one guard at a time in src/common/rb_nowait.h and
 * requires a FAIL or a compile error for each (rule 48). Guard labels are in the
 * header: L0..L2, W1..W4, S1..S3, P1..P6, A1, A2, C0, C1, M1, M2, K1..K3, V1,
 * V2, PM1. The reused codes (RB_SMF_V_*) are rb_smufast.h's.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "rb_nowait.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL nowait: %s\n", what); fails++; }
}

int nowait_tests(void);

/* Site A and B, disk bytes (wildcard byte 0 is the push, shown as is). */
static const uint8_t disk_a[RB_NWT_LEN_A] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54,
    0x53, 0x48, 0x83, 0xec, 0x38, 0x45, 0x89, 0xcd, 0x45, 0x89, 0xc6, 0x89,
    0x4d, 0xc8, 0x89, 0x55, 0xcc, 0x89, 0x75, 0xd0, 0x8b, 0x55, 0x20, 0x48,
    0x8b, 0x4d, 0x18, 0x44, 0x8b, 0x7d, 0x10, 0x48, 0x89, 0x7d, 0xc0, 0x48,
    0x8b, 0x87, 0x88, 0x00, 0x00, 0x00,
};

static const uint8_t disk_b[RB_NWT_LEN_B] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x89,
    0xf3, 0x49, 0x89, 0xfe, 0x41, 0xbc, 0xe8, 0x03, 0x00, 0x00, 0x4c, 0x8d,
    0x3d, 0x69, 0x59, 0x10, 0x00, 0x49, 0x8b, 0x3e, 0xbe, 0xa3, 0x02, 0x00,
    0x00, 0x4c, 0x89, 0xfa, 0xe8, 0xc9, 0xdc, 0xff, 0xff,
};

/* Sites C and D, disk bytes. C: the poll call in 0xc103edb (count at +18).
 * D: 0xbfdcc44, its two count immediates at +53 (D1) and +79 (D2). */

static const uint8_t disk_c[42] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53, 0x48, 0x89, 0xfb, 0x48, 0x8b,
    0x3f, 0x4c, 0x8b, 0x73, 0x58, 0xbe, 0xa0, 0x86, 0x01, 0x00, 0xe8, 0x21,
    0x78, 0xf2, 0xff, 0x85, 0xc0, 0x74, 0x22, 0x49, 0x8b, 0x7e, 0x10, 0x48,
    0x8d, 0x15, 0x42, 0x31, 0x07, 0x00,
};

static const uint8_t disk_d[94] = {
    0x55, 0x48, 0x89, 0xe5, 0x53, 0x48, 0x83, 0xec, 0x18, 0x31, 0xc0, 0x48,
    0x89, 0x45, 0xe8, 0x48, 0x89, 0x45, 0xf0, 0x80, 0xbf, 0xc9, 0x01, 0x00,
    0x00, 0x00, 0x74, 0x24, 0x48, 0x89, 0xfb, 0x48, 0x8d, 0x7d, 0xe8, 0xe8,
    0x60, 0x34, 0x03, 0xf4, 0x80, 0xbb, 0xd2, 0x02, 0x00, 0x00, 0x00, 0x74,
    0x16, 0x48, 0x89, 0xdf, 0xbe, 0xa0, 0x86, 0x01, 0x00, 0xe8, 0x26, 0x02,
    0x00, 0x00, 0xeb, 0x18, 0xbb, 0x04, 0x00, 0x00, 0x00, 0xeb, 0x1c, 0x48,
    0x83, 0xc3, 0x20, 0x48, 0x89, 0xdf, 0xbe, 0xa0, 0x86, 0x01, 0x00, 0xe8,
    0x22, 0xea, 0x04, 0x00, 0x89, 0xc3, 0x48, 0x8d, 0x7d, 0xf0,
};

static const uint8_t pat_a[] = { RB_NWT_S1_BYTES };
static const uint8_t pat_b[] = { RB_NWT_S2_BYTES };
static const uint8_t pat_c[] = { RB_NWT_S3_BYTES };
static const uint8_t pat_d[] = { RB_NWT_S4_BYTES };

/* The pattern a site scans, by the header's pattern id. */
static const uint8_t *pat_of(uint32_t site, uint32_t *len) {
    switch (rb_nwt_pat(site)) {
    case RB_NWT_PAT_S1: *len = sizeof(pat_a); return pat_a;
    case RB_NWT_PAT_S2: *len = sizeof(pat_b); return pat_b;
    case RB_NWT_PAT_S3: *len = sizeof(pat_c); return pat_c;
    case RB_NWT_PAT_S4: *len = sizeof(pat_d); return pat_d;
    default:            *len = 0u; return NULL;
    }
}

static const uint8_t *disk_of(uint32_t site) {
    switch (site) {
    case RB_NWT_SITE_A:  return disk_a;
    case RB_NWT_SITE_B:  return disk_b;
    case RB_NWT_SITE_C:  return disk_c;
    default:             return disk_d;      /* D1 and D2 */
    }
}

/* Loop shapes, transcribed from the disassembly (3nwt-b). Each returns the
 * number of reads a poll makes with a stock count and misses every time. */
static uint64_t sim_c(uint32_t count) {        /* 0xc02b717: incl r12; cmp r14,r12; jbe */
    uint32_t r12 = 0u, reads = 0u;
    for (;;) {
        reads++;                               /* read, miss, usdelay(1) */
        r12++;
        if (!(r12 <= count)) { break; }
    }
    return reads;
}
static uint64_t sim_d(uint32_t count) {        /* 0xc02b6be: addl ,r12; cmp; jbe */
    uint32_t r12 = 0u, reads = 0u;
    for (;;) {
        reads++;                               /* read, miss, usdelay(100) */
        r12 += 100u;
        if (!(r12 <= count)) { break; }
    }
    return reads;
}
static uint64_t sim_p3(uint32_t count) {       /* 0xbfdcea8: r13 starts 100; cmp OLD r13 */
    uint32_t r13 = 100u, reads = 0u;
    for (;;) {
        uint32_t old = r13;
        reads++;                               /* read, miss, IODelay(100) */
        r13 = old + 100u;
        if (!(old <= count)) { break; }
    }
    return reads;
}

int nowait_tests(void) {
    uint8_t buf[256];
    uint8_t t[RB_NWT_MAX_LEN];
    uint64_t off = 0u;
    uint32_t n, len, s;
    rb_nwt_def_t d;
    uint8_t imm[4];

    fails = 0;

    /* ---- the constants and the patterns -------------------------------- */
    ck(RB_NWT_SITES == 5u, "five sites");
    ck(RB_NWT_LEN_A == 54u && RB_NWT_LEN_B == 45u && RB_NWT_LEN_C == 42u && RB_NWT_LEN_D == 94u,
       "pattern lengths 54 45 42 94");
    ck(RB_NWT_MAX_LEN == 94u, "max pattern length is the largest (94)");
    ck(RB_NWT_MAX_LEN >= 32u, "every pattern meets the 32-byte minimum");
    ck(sizeof(pat_a) == RB_NWT_LEN_A && sizeof(pat_b) == RB_NWT_LEN_B &&
       sizeof(pat_c) == RB_NWT_LEN_C && sizeof(pat_d) == RB_NWT_LEN_D,
       "each macro expands to exactly its length (a short brace list would zero-fill)");
    ck(memcmp(pat_a, disk_a, RB_NWT_LEN_A) == 0, "site A macro == disk bytes");
    ck(memcmp(pat_b, disk_b, RB_NWT_LEN_B) == 0, "site B macro == disk bytes");
    ck(memcmp(pat_c, disk_c, RB_NWT_LEN_C) == 0, "site C macro == disk bytes (0xc103edb)");
    ck(memcmp(pat_d, disk_d, RB_NWT_LEN_D) == 0, "site D macro == disk bytes (0xbfdcc44)");
    ck(RB_NWT_STOCK_BYTE == 0x55u && RB_NWT_PATCH_BYTE == 0xc3u, "A/B stock 55, patched c3");

    /* ---- pattern ids ---------------------------------------------------- */
    ck(rb_nwt_pat(RB_NWT_SITE_A) == RB_NWT_PAT_S1, "site A scans S1");
    ck(rb_nwt_pat(RB_NWT_SITE_B) == RB_NWT_PAT_S2, "site B scans S2");
    ck(rb_nwt_pat(RB_NWT_SITE_C) == RB_NWT_PAT_S3, "site C scans S3");
    ck(rb_nwt_pat(RB_NWT_SITE_D1) == RB_NWT_PAT_S4 && rb_nwt_pat(RB_NWT_SITE_D2) == RB_NWT_PAT_S4,
       "sites D1 and D2 scan S4");

    /* ---- the table: lengths, unknown sites ------------------------------ */
    ck(rb_nwt_len(RB_NWT_SITE_A) == 54u && rb_nwt_len(RB_NWT_SITE_B) == 45u &&
       rb_nwt_len(RB_NWT_SITE_C) == 42u && rb_nwt_len(RB_NWT_SITE_D1) == 94u &&
       rb_nwt_len(RB_NWT_SITE_D2) == 94u, "table lengths match the macros");
    ck(rb_nwt_len(5u) == 0u && rb_nwt_len(7u) == 0u, "an unknown site has length 0 (L0)");
    ck(rb_nwt_bit(RB_NWT_SITE_A) == 1u && rb_nwt_bit(RB_NWT_SITE_B) == 2u &&
       rb_nwt_bit(RB_NWT_SITE_C) == 4u && rb_nwt_bit(RB_NWT_SITE_D1) == 8u &&
       rb_nwt_bit(RB_NWT_SITE_D2) == 16u, "site masks are bits 0..4 (M2)");
    ck(rb_nwt_bit(5u) == 0u, "a site past the last has no mask bit (M1)");

    /* ---- the patch windows and their stock/now bytes -------------------- */
    d = rb_nwt_def(RB_NWT_SITE_A);
    ck(d.poff == 0u && d.plen == 1u && d.stock[0] == 0x55u && d.now[0] == 0xc3u,
       "site A window: byte 0, 55 -> c3");
    d = rb_nwt_def(RB_NWT_SITE_B);
    ck(d.poff == 0u && d.plen == 1u && d.stock[0] == 0x55u && d.now[0] == 0xc3u,
       "site B window: byte 0, 55 -> c3");
    d = rb_nwt_def(RB_NWT_SITE_C);
    ck(d.poff == 18u && d.plen == 4u, "site C window: the count immediate at +18");
    ck(d.stock[0] == 0xa0 && d.stock[1] == 0x86 && d.stock[2] == 0x01 && d.stock[3] == 0x00,
       "site C stock is 0x186a0 (100000), little-endian");
    ck(d.now[0] == 0x10 && d.now[1] == 0 && d.now[2] == 0 && d.now[3] == 0,
       "site C new count is 16");
    d = rb_nwt_def(RB_NWT_SITE_D1);
    ck(d.poff == 53u && d.plen == 4u && d.now[0] == 0x40 && d.now[1] == 0x06 &&
       d.now[2] == 0 && d.now[3] == 0, "site D1: immediate at +53, new count 1600");
    d = rb_nwt_def(RB_NWT_SITE_D2);
    ck(d.poff == 79u && d.plen == 4u && d.now[0] == 0x40 && d.now[1] == 0x06,
       "site D2: immediate at +79, new count 1600");
    /* The stock bytes must be what the disk holds at each window (rule 41). */
    ck(memcmp(&disk_c[18], rb_nwt_def(RB_NWT_SITE_C).stock, 4) == 0,
       "disk C window holds the stock count");
    ck(memcmp(&disk_d[53], rb_nwt_def(RB_NWT_SITE_D1).stock, 4) == 0,
       "disk D1 window holds the stock count");
    ck(memcmp(&disk_d[79], rb_nwt_def(RB_NWT_SITE_D2).stock, 4) == 0,
       "disk D2 window holds the stock count");
    ck(disk_a[0] == rb_nwt_def(RB_NWT_SITE_A).stock[0] && disk_b[0] == rb_nwt_def(RB_NWT_SITE_B).stock[0],
       "disk A and B byte 0 is the stock push");

    /* ---- wildcard windows (W1, W2) -------------------------------------- */
    ck(rb_nwt_care(RB_NWT_SITE_A, 0u) == 0u, "site A: byte 0 is the window (W1)");
    ck(rb_nwt_care(RB_NWT_SITE_A, 1u) == 1u, "site A: byte 1 is identity");
    ck(rb_nwt_care(RB_NWT_SITE_B, 0u) == 0u, "site B: byte 0 is the window (W1)");
    ck(rb_nwt_care(RB_NWT_SITE_B, 25u) == 0u && rb_nwt_care(RB_NWT_SITE_B, 28u) == 0u,
       "site B: lea disp32 window 25..28 (W2)");
    ck(rb_nwt_care(RB_NWT_SITE_B, 29u) == 1u && rb_nwt_care(RB_NWT_SITE_B, 41u) == 0u &&
       rb_nwt_care(RB_NWT_SITE_B, 44u) == 0u && rb_nwt_care(RB_NWT_SITE_B, 40u) == 1u,
       "site B: call rel32 window 41..44 (W2)");
    ck(rb_nwt_care(RB_NWT_SITE_C, 18u) == 0u && rb_nwt_care(RB_NWT_SITE_C, 21u) == 0u &&
       rb_nwt_care(RB_NWT_SITE_C, 17u) == 1u && rb_nwt_care(RB_NWT_SITE_C, 22u) == 1u,
       "site C: the count immediate is the window, the be opcode is identity");
    ck(rb_nwt_care(RB_NWT_SITE_C, 23u) == 0u && rb_nwt_care(RB_NWT_SITE_C, 26u) == 0u &&
       rb_nwt_care(RB_NWT_SITE_C, 27u) == 1u, "site C: call rel32 at 23..26 (W2)");
    ck(rb_nwt_care(RB_NWT_SITE_C, 38u) == 0u && rb_nwt_care(RB_NWT_SITE_C, 41u) == 0u,
       "site C: rip-relative lea disp32 at 38..41 (W2)");
    ck(rb_nwt_care(RB_NWT_SITE_D1, 53u) == 0u && rb_nwt_care(RB_NWT_SITE_D1, 56u) == 0u &&
       rb_nwt_care(RB_NWT_SITE_D1, 57u) == 1u, "site D1: immediate 53..56 is the window");
    ck(rb_nwt_care(RB_NWT_SITE_D1, 36u) == 0u && rb_nwt_care(RB_NWT_SITE_D1, 39u) == 0u &&
       rb_nwt_care(RB_NWT_SITE_D1, 58u) == 0u && rb_nwt_care(RB_NWT_SITE_D1, 61u) == 0u &&
       rb_nwt_care(RB_NWT_SITE_D1, 84u) == 0u && rb_nwt_care(RB_NWT_SITE_D1, 87u) == 0u &&
       rb_nwt_care(RB_NWT_SITE_D1, 88u) == 1u, "site D1: three call rel32 windows (W2)");
    ck(rb_nwt_care(RB_NWT_SITE_D2, 79u) == 0u && rb_nwt_care(RB_NWT_SITE_D2, 82u) == 0u &&
       rb_nwt_care(RB_NWT_SITE_D2, 78u) == 1u, "site D2: immediate 79..82 is the window");

    /* ---- match_at (L1, L2) ---------------------------------------------- */
    ck(rb_nwt_match_at(RB_NWT_SITE_A, disk_a, pat_a, RB_NWT_LEN_A) == 1u, "site A matches its disk bytes");
    ck(rb_nwt_match_at(RB_NWT_SITE_B, disk_b, pat_b, RB_NWT_LEN_B) == 1u, "site B matches its disk bytes");
    ck(rb_nwt_match_at(RB_NWT_SITE_C, disk_c, pat_c, RB_NWT_LEN_C) == 1u, "site C matches its disk bytes");
    ck(rb_nwt_match_at(RB_NWT_SITE_D1, disk_d, pat_d, RB_NWT_LEN_D) == 1u, "site D1 matches its disk bytes");
    ck(rb_nwt_match_at(RB_NWT_SITE_D2, disk_d, pat_d, RB_NWT_LEN_D) == 1u, "site D2 matches its disk bytes");
    ck(rb_nwt_match_at(RB_NWT_SITE_C, NULL, pat_c, RB_NWT_LEN_C) == 0u, "NULL live is refused (L1)");
    ck(rb_nwt_match_at(RB_NWT_SITE_C, disk_c, NULL, RB_NWT_LEN_C) == 0u, "NULL pattern is refused (L1)");
    ck(rb_nwt_match_at(RB_NWT_SITE_C, disk_c, pat_c, 0u) == 0u, "zero length is refused (L1)");
    /* live holds 94 bytes and pat_d is 94: no read past either buffer, whatever L1 does */
    memcpy(buf, disk_d, RB_NWT_LEN_D);
    ck(rb_nwt_match_at(RB_NWT_SITE_C, buf, pat_d, RB_NWT_LEN_D) == 0u,
       "site C refuses site D's length (L1)");
    ck(rb_nwt_match_at(RB_NWT_SITE_A, disk_a, pat_a, RB_NWT_LEN_B) == 0u,
       "site A refuses site B's length (L1)");
    ck(rb_nwt_match_at(5u, disk_a, pat_a, RB_NWT_LEN_A) == 0u, "an unknown site matches nothing (L0)");
    /* identity bytes must match, window and wildcards must not */
    memcpy(t, disk_c, RB_NWT_LEN_C); t[4] ^= 0xffu;          /* identity: push r14 */
    ck(rb_nwt_match_at(RB_NWT_SITE_C, t, pat_c, RB_NWT_LEN_C) == 0u, "site C: one identity byte changed (L2)");
    memcpy(t, disk_c, RB_NWT_LEN_C); t[18] = 0x11; t[19] = 0x22; t[20] = 0x33; t[21] = 0x44;
    ck(rb_nwt_match_at(RB_NWT_SITE_C, t, pat_c, RB_NWT_LEN_C) == 1u,
       "site C: the count window may hold anything and still match (W1)");
    memcpy(t, disk_c, RB_NWT_LEN_C); t[23] = 0x55; t[38] = 0x66; t[41] = 0x77;
    ck(rb_nwt_match_at(RB_NWT_SITE_C, t, pat_c, RB_NWT_LEN_C) == 1u,
       "site C: call and lea displacements may change and still match (W2)");
    memcpy(t, disk_d, RB_NWT_LEN_D); t[36] = 1; t[58] = 2; t[84] = 3;
    ck(rb_nwt_match_at(RB_NWT_SITE_D1, t, pat_d, RB_NWT_LEN_D) == 1u,
       "site D1: its three call displacements may change (W2)");
    memcpy(t, disk_d, RB_NWT_LEN_D); t[33] ^= 0xffu;         /* a register id inside the pattern */
    ck(rb_nwt_match_at(RB_NWT_SITE_D1, t, pat_d, RB_NWT_LEN_D) == 0u, "site D1: an identity byte changed (L2)");

    /* ---- window_eq (W3, W4) --------------------------------------------- */
    memcpy(t, disk_c, RB_NWT_LEN_C);
    ck(rb_nwt_window_eq(RB_NWT_SITE_C, t, 0u) == 1u, "stock window reads as stock (W4)");
    ck(rb_nwt_window_eq(RB_NWT_SITE_C, t, 1u) == 0u, "stock window is not the new bytes (W4)");
    t[18] = 0x10;
    ck(rb_nwt_window_eq(RB_NWT_SITE_C, t, 0u) == 0u, "one byte of the window changed: not stock (W4)");
    memcpy(t, disk_c, RB_NWT_LEN_C);
    ck(rb_nwt_window_eq(RB_NWT_SITE_C, NULL, 0u) == 0u, "NULL live is refused (W3)");
    ck(rb_nwt_window_eq(5u, disk_c, 0u) == 0u, "an unknown site has no window (W3)");

    /* ---- scan (S1, S2, S3) ---------------------------------------------- */
    memset(buf, 0x90, sizeof(buf));
    memcpy(buf + 10u, disk_c, RB_NWT_LEN_C);
    n = rb_nwt_scan(RB_NWT_SITE_C, buf, sizeof(buf), pat_c, RB_NWT_LEN_C, &off);
    ck(n == 1u && off == 10u, "one site C copy at offset 10 is found once (S3)");
    memset(buf, 0x90, sizeof(buf));
    memcpy(buf + 0u, disk_c, RB_NWT_LEN_C);
    n = rb_nwt_scan(RB_NWT_SITE_C, buf, RB_NWT_LEN_C, pat_c, RB_NWT_LEN_C, &off);
    ck(n == 1u, "a span exactly the pattern length finds it (S2 bound)");
    n = rb_nwt_scan(RB_NWT_SITE_C, buf, RB_NWT_LEN_C - 1u, pat_c, RB_NWT_LEN_C, &off);
    ck(n == 0u, "a span one byte short finds nothing (S1)");
    memset(buf, 0x90, sizeof(buf));
    memcpy(buf + 150u, disk_c, RB_NWT_LEN_C);                 /* 150 + 42 > 160 */
    n = rb_nwt_scan(RB_NWT_SITE_C, buf, 160u, pat_c, RB_NWT_LEN_C, &off);
    ck(n == 0u, "a copy straddling the span end is not counted (S2)");
    memset(buf, 0x90, sizeof(buf));
    memcpy(buf + 4u, disk_d, RB_NWT_LEN_D);
    memcpy(buf + 150u, disk_d, RB_NWT_LEN_D);
    n = rb_nwt_scan(RB_NWT_SITE_D1, buf, sizeof(buf), pat_d, RB_NWT_LEN_D, &off);
    ck(n == 2u && off == 4u, "two site D copies are counted and the first is reported (S3)");
    ck(rb_nwt_scan(RB_NWT_SITE_C, NULL, 160u, pat_c, RB_NWT_LEN_C, NULL) == 0u, "NULL base is refused (S1)");
    ck(rb_nwt_scan(RB_NWT_SITE_C, buf, 160u, pat_b, RB_NWT_LEN_B, NULL) == 0u,
       "a pattern of another site's length is refused (L1 in scan)");

    /* ---- plan (P1..P6) -------------------------------------------------- */
    ck(rb_nwt_plan(0, 1, 1, 1, 1) == RB_NWT_V_DISARMED, "unarmed refuses first (P1)");
    ck(rb_nwt_plan(1, 0, 1, 1, 1) == RB_NWT_V_OS_UNMEASURED, "unmeasured OS refuses (P2)");
    ck(rb_nwt_plan(1, 1, 0, 1, 1) == RB_NWT_V_TEXT_REFUSED, "text range refuses (P3)");
    ck(rb_nwt_plan(1, 1, 1, 0, 1) == RB_NWT_V_NO_MATCH, "no match refuses (P4)");
    ck(rb_nwt_plan(1, 1, 1, 2, 1) == RB_NWT_V_AMBIGUOUS, "two matches refuse (P5)");
    ck(rb_nwt_plan(1, 1, 1, 1, 0) == RB_NWT_V_BYTE_UNEXPECTED, "a window not holding stock refuses (P6)");
    ck(rb_nwt_plan(1, 1, 1, 1, 1) == RB_NWT_V_READY, "every gate passed is READY");
    ck(rb_nwt_plan(0, 0, 0, 0, 0) == RB_NWT_V_DISARMED, "gates are checked in order (P1 first)");
    ck(rb_nwt_plan(1, 0, 0, 0, 0) == RB_NWT_V_OS_UNMEASURED, "OS outranks text (P2 before P3)");

    /* ---- after and changed (A1, A2, C0, C1) ----------------------------- */
    ck(rb_nwt_after(0u, 1u) == RB_NWT_V_LOCK_FAILED, "a refused lock is LOCK_FAILED (A1)");
    ck(rb_nwt_after(1u, 0u) == RB_NWT_V_READBACK, "a readback that is not new is READBACK (A2)");
    ck(rb_nwt_after(1u, 1u) == RB_NWT_V_PATCHED, "a new readback is PATCHED");
    ck(rb_nwt_changed(disk_c + 18, disk_c + 18, 4u) == 0u, "unchanged window is not a change (rule 20)");
    ck(rb_nwt_changed(rb_nwt_def(RB_NWT_SITE_C).stock, rb_nwt_def(RB_NWT_SITE_C).now, 4u) == 1u,
       "stock -> new count is a change (C1)");
    ck(rb_nwt_changed(disk_c, disk_c, 0u) == 0u && rb_nwt_changed(NULL, disk_c, 4u) == 0u,
       "zero length and NULL are not changes (C0)");

    /* ---- the poll arithmetic (PM1) -------------------------------------- */
    ck(rb_nwt_reads(1u, RB_NWT_COUNT_STOCK) == 100001u, "stock C poll makes 100001 reads (spindump)");
    ck(rb_nwt_reads(RB_NWT_D_STEP, RB_NWT_COUNT_STOCK) == 1001u, "stock D poll makes 1001 reads");
    ck(rb_nwt_reads(RB_NWT_C_STEP, RB_NWT_C_NEW) == 17u, "site C new count makes 17 reads");
    ck(rb_nwt_reads(RB_NWT_D_STEP, RB_NWT_D_NEW) == 17u, "site D new count makes 17 reads");
    ck(rb_nwt_reads(RB_NWT_D_STEP, 0u) == 1u, "a zero count is one read");
    ck(rb_nwt_reads(0u, 5u) == 0u, "a zero step is refused (PM1)");
    ck(RB_NWT_C_NEW < RB_NWT_COUNT_STOCK && RB_NWT_D_NEW < RB_NWT_COUNT_STOCK,
       "both new counts are below the stock count");
    /* the closed form agrees with a transcription of each loop (rule 46). */
    ck(sim_c(RB_NWT_COUNT_STOCK) == 100001u && sim_c(RB_NWT_C_NEW) == 17u,
       "loop C transcription agrees with rb_nwt_reads (0xc02b717)");
    ck(sim_d(RB_NWT_COUNT_STOCK) == 1001u && sim_d(RB_NWT_D_NEW) == 17u,
       "loop D transcription agrees with rb_nwt_reads (0xc02b6be)");
    ck(sim_p3(RB_NWT_COUNT_STOCK) == 1001u && sim_p3(RB_NWT_D_NEW) == 17u,
       "loop D1 transcription agrees with rb_nwt_reads (0xbfdcea8)");
    for (n = 0u; n < 400u; n++) {
        if (sim_c(n) != rb_nwt_reads(1u, n) || sim_d(n * 37u) != rb_nwt_reads(100u, n * 37u) ||
            sim_p3(n * 37u) != rb_nwt_reads(100u, n * 37u)) {
            ck(0, "closed form disagrees with a loop transcription");
            break;
        }
    }
    rb_nwt_imm_bytes(RB_NWT_COUNT_STOCK, imm);
    ck(imm[0] == 0xa0 && imm[1] == 0x86 && imm[2] == 0x01 && imm[3] == 0x00, "imm bytes of 100000");
    rb_nwt_imm_bytes(RB_NWT_D_NEW, imm);
    ck(imm[0] == 0x40 && imm[1] == 0x06 && imm[2] == 0 && imm[3] == 0, "imm bytes of 1600");

    /* ---- packing (K1..K3, V1, V2) --------------------------------------- */
    ck(rb_nwt_pack_count(0u, 0u, 1u) == 0x1u, "site 0 count in bits 0..7 (K2)");
    ck(rb_nwt_pack_count(0u, 1u, 1u) == 0x100u, "site 1 count in bits 8..15 (K2)");
    ck(rb_nwt_pack_count(0u, 4u, 255u) == (0xffull << 32), "site 4 count in bits 32..39 (K2)");
    ck(rb_nwt_pack_count(0u, 2u, 300u) == (0xffull << 16), "a count of 300 saturates to 255 (K1)");
    ck(rb_nwt_pack_count(0u, 5u, 7u) == 0u, "a site past the last is not packed (K3)");
    {
        uint64_t w = 0u;
        for (s = 0u; s < RB_NWT_SITES; s++) { w = rb_nwt_pack_count(w, s, 1u); }
        ck(w == 0x0101010101ull, "five sites pack into five bytes without overlap (K2)");
    }
    ck(rb_nwt_pack_verdict(0u, 0u, RB_NWT_V_PATCHED) == 11u, "verdict 11 in site 0 (V1)");
    ck(rb_nwt_pack_verdict(0u, 3u, 0x1ffu) == (0xffull << 24), "a verdict wider than a byte is masked (V1)");
    ck(rb_nwt_pack_verdict(0u, 5u, 11u) == 0u, "a site past the last is not packed (V2)");

    /* ---- simulated apply: the write touches the window and nothing else -- */
    for (s = 0u; s < RB_NWT_SITES; s++) {
        const uint8_t *src = disk_of(s);
        uint32_t L = rb_nwt_len(s);
        const uint8_t *pat = pat_of(s, &len);
        uint8_t before[RB_NWT_PATCH_MAX], after[RB_NWT_PATCH_MAX];
        uint64_t at = 0u;
        uint32_t cnt, j;
        rb_nwt_def_t dd = rb_nwt_def(s);
        memset(buf, 0x90, sizeof(buf));
        memcpy(buf + 40u, src, L);
        cnt = rb_nwt_scan(s, buf, sizeof(buf), pat, L, &at);
        ck(cnt == 1u && at == 40u, "apply: one match at 40");
        ck(rb_nwt_window_eq(s, buf + at, 0u) == 1u, "apply: P6, the window holds stock");
        for (j = 0u; j < dd.plen; j++) { before[j] = buf[at + dd.poff + j]; }
        for (j = 0u; j < dd.plen; j++) { buf[at + dd.poff + j] = dd.now[j]; }   /* the write */
        for (j = 0u; j < dd.plen; j++) { after[j] = buf[at + dd.poff + j]; }
        ck(rb_nwt_after(1u, rb_nwt_window_eq(s, buf + at, 1u)) == RB_NWT_V_PATCHED,
           "apply: the readback is the new bytes (A1, A2)");
        ck(rb_nwt_changed(before, after, dd.plen) == 1u, "apply: the write changed the window (C1)");
        {
            /* every byte outside the window is still the disk byte */
            uint32_t bad = 0u, i;
            for (i = 0u; i < L; i++) {
                uint32_t inWin = (i >= dd.poff && i < dd.poff + dd.plen);
                if (!inWin && buf[at + i] != src[i]) { bad++; }
            }
            ck(bad == 0u, "apply: no byte outside the window was written");
        }
        cnt = rb_nwt_scan(s, buf, sizeof(buf), pat, L, &at);
        ck(cnt == 1u, "after the write the pattern still matches once (wildcards)");
        ck(rb_nwt_plan(1, 1, 1, cnt, rb_nwt_window_eq(s, buf + at, 0u)) == RB_NWT_V_BYTE_UNEXPECTED,
           "a second run refuses an already-patched site (P6)");
    }

    if (fails == 0) { printf("nowait: ok\n"); }
    return fails;
}
