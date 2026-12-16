/* 3nwt: the early-return patch's pattern, wildcard windows and decision codes.
 *
 * The two patterns are copied here as LITERALS from the on-disk
 * AMDRadeonX6000Framebuffer (25G342), not from the macros, so a typo in the
 * macro is caught rather than copied. The disk copy was verified by mapping
 * vmaddr to file offset (__text vmaddr 0xbf549b0, file offset 2480) and
 * requiring exactly one match in the kext's text; one identity byte flipped
 * gives zero (3nwt report).
 *
 * A break-it sweep removes one guard at a time in src/common/rb_nowait.h and
 * requires a FAIL or a compile error for each (rule 48). The guards are named
 * by label in the header: L0..L2, W1..W3, S1..S3, P1..P6, K1..K3, V1, M1, M2.
 * The guards of the reused helpers (A1, A2, C1) are rb_smufast.h's and are
 * covered by smufast_test.c.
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

/* Site A, 54 bytes, disk values (wildcard byte 0 is the push, shown as is). */
static const uint8_t disk_a[RB_NWT_LEN_A] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54,
    0x53, 0x48, 0x83, 0xec, 0x38, 0x45, 0x89, 0xcd, 0x45, 0x89, 0xc6, 0x89,
    0x4d, 0xc8, 0x89, 0x55, 0xcc, 0x89, 0x75, 0xd0, 0x8b, 0x55, 0x20, 0x48,
    0x8b, 0x4d, 0x18, 0x44, 0x8b, 0x7d, 0x10, 0x48, 0x89, 0x7d, 0xc0, 0x48,
    0x8b, 0x87, 0x88, 0x00, 0x00, 0x00,
};

/* Site B, 45 bytes. Its rip-relative lea (bytes 25..28) and call rel32
 * (bytes 41..44) are layout-dependent; the values here are the disk ones. */
static const uint8_t disk_b[RB_NWT_LEN_B] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x89,
    0xf3, 0x49, 0x89, 0xfe, 0x41, 0xbc, 0xe8, 0x03, 0x00, 0x00, 0x4c, 0x8d,
    0x3d, 0x69, 0x59, 0x10, 0x00, 0x49, 0x8b, 0x3e, 0xbe, 0xa3, 0x02, 0x00,
    0x00, 0x4c, 0x89, 0xfa, 0xe8, 0xc9, 0xdc, 0xff, 0xff,
};

static const uint8_t pat_a[] = { RB_NWT_S1_BYTES };
static const uint8_t pat_b[] = { RB_NWT_S2_BYTES };

/* A region of inert bytes with `src` dropped at `at`. */
static void place(uint8_t *buf, uint32_t size, uint32_t at,
                  const uint8_t *src, uint32_t len) {
    memset(buf, 0x90, size);
    memcpy(buf + at, src, len);
}

int nowait_tests(void) {
    uint8_t buf[256];   /* room for a copy placed past the 160-byte span */
    uint64_t off = 0;
    uint32_t n;

    fails = 0;

    /* ---- the constants the disassembly fixed -------------------------- */
    ck(RB_NWT_LEN_A == 54u, "site A pattern is 54 bytes (+0x00..+0x35)");
    ck(RB_NWT_LEN_B == 45u, "site B pattern is 45 bytes (+0x00..+0x2c)");
    ck(RB_NWT_LEN_A >= 32u && RB_NWT_LEN_B >= 32u, "both meet the 32-byte minimum");
    ck(RB_NWT_STOCK_BYTE == 0x55u, "the stock first byte is push %rbp (0x55)");
    ck(RB_NWT_PATCH_BYTE == 0xc3u, "the patched first byte is ret (0xc3)");
    ck(RB_NWT_SITES == 2u, "two sites");
    ck(sizeof(pat_a) == RB_NWT_LEN_A, "site A macro expands to 54 bytes");
    ck(sizeof(pat_b) == RB_NWT_LEN_B, "site B macro expands to 45 bytes");

    /* The macros are the disk bytes, byte for byte (catches a macro typo). */
    ck(memcmp(pat_a, disk_a, RB_NWT_LEN_A) == 0, "site A macro == disk bytes");
    ck(memcmp(pat_b, disk_b, RB_NWT_LEN_B) == 0, "site B macro == disk bytes");

    /* ---- lengths and unknown sites ------------------------------------ */
    ck(rb_nwt_len(RB_NWT_SITE_A) == 54u, "rb_nwt_len(A) is 54");
    ck(rb_nwt_len(RB_NWT_SITE_B) == 45u, "rb_nwt_len(B) is 45");
    ck(rb_nwt_len(2u) == 0u, "an unknown site has length 0 (L0)");
    ck(rb_nwt_bit(RB_NWT_SITE_A) == 1u && rb_nwt_bit(RB_NWT_SITE_B) == 2u,
       "site masks are bit 0 and bit 1 (M2)");
    ck(rb_nwt_bit(2u) == 0u, "a site past the last has no mask bit (M1)");

    /* ---- wildcard windows (W1..W3) ------------------------------------ */
    ck(rb_nwt_care(RB_NWT_SITE_A, 0u) == 0u, "site A: byte 0 is a wildcard (W1)");
    ck(rb_nwt_care(RB_NWT_SITE_A, 1u) == 1u, "site A: byte 1 is identity");
    ck(rb_nwt_care(RB_NWT_SITE_B, 0u) == 0u, "site B: byte 0 is a wildcard (W1)");
    ck(rb_nwt_care(RB_NWT_SITE_B, 24u) == 1u, "site B: byte before the lea disp is identity");
    ck(rb_nwt_care(RB_NWT_SITE_B, 25u) == 0u, "site B: lea disp32 starts at 25 (W2)");
    ck(rb_nwt_care(RB_NWT_SITE_B, 28u) == 0u, "site B: lea disp32 ends at 28 (W2)");
    ck(rb_nwt_care(RB_NWT_SITE_B, 29u) == 1u, "site B: byte after the lea disp is identity");
    ck(rb_nwt_care(RB_NWT_SITE_B, 40u) == 1u, "site B: byte before the call rel32 is identity");
    ck(rb_nwt_care(RB_NWT_SITE_B, 41u) == 0u, "site B: call rel32 starts at 41 (W3)");
    ck(rb_nwt_care(RB_NWT_SITE_B, 44u) == 0u, "site B: call rel32 ends at 44 (W3)");
    ck(rb_nwt_care(RB_NWT_SITE_A, 25u) == 1u, "site A has no lea window (W2 is site B's)");

    /* ---- match_at (L1, L2) -------------------------------------------- */
    ck(rb_nwt_match_at(RB_NWT_SITE_A, disk_a, pat_a, RB_NWT_LEN_A) == 1u,
       "site A matches its own disk bytes");
    ck(rb_nwt_match_at(RB_NWT_SITE_B, disk_b, pat_b, RB_NWT_LEN_B) == 1u,
       "site B matches its own disk bytes");
    ck(rb_nwt_match_at(RB_NWT_SITE_A, NULL, pat_a, RB_NWT_LEN_A) == 0u, "NULL live is refused (L1)");
    ck(rb_nwt_match_at(RB_NWT_SITE_A, disk_a, NULL, RB_NWT_LEN_A) == 0u, "NULL pattern is refused (L1)");
    ck(rb_nwt_match_at(RB_NWT_SITE_A, disk_a, pat_a, 0u) == 0u, "zero length is refused (L1)");
    ck(rb_nwt_match_at(RB_NWT_SITE_A, disk_a, pat_a, RB_NWT_LEN_B) == 0u,
       "site A refuses site B's length (L1)");
    ck(rb_nwt_match_at(2u, disk_a, pat_a, RB_NWT_LEN_A) == 0u, "an unknown site matches nothing (L0)");
    {
        uint8_t t[RB_NWT_LEN_A];
        memcpy(t, disk_a, RB_NWT_LEN_A);
        t[0] = 0xc3;   /* already patched: the wildcard still matches the rest */
        ck(rb_nwt_match_at(RB_NWT_SITE_A, t, pat_a, RB_NWT_LEN_A) == 1u,
           "a patched first byte still matches (byte 0 is a wildcard)");
        memcpy(t, disk_a, RB_NWT_LEN_A);
        t[10] ^= 0xffu;   /* an identity byte */
        ck(rb_nwt_match_at(RB_NWT_SITE_A, t, pat_a, RB_NWT_LEN_A) == 0u,
           "one identity byte changed: no match (L2)");
    }
    {
        uint8_t t[RB_NWT_LEN_B];
        memcpy(t, disk_b, RB_NWT_LEN_B);
        t[25] = 0x11; t[26] = 0x22; t[27] = 0x33; t[28] = 0x44;   /* lea disp */
        t[41] = 0x55; t[42] = 0x66; t[43] = 0x77; t[44] = 0x88;   /* call rel32 */
        ck(rb_nwt_match_at(RB_NWT_SITE_B, t, pat_b, RB_NWT_LEN_B) == 1u,
           "site B: both rel32 windows may change and still match (W2, W3)");
        memcpy(t, disk_b, RB_NWT_LEN_B);
        t[33] ^= 0xffu;   /* the 0x2a3 register id: identity */
        ck(rb_nwt_match_at(RB_NWT_SITE_B, t, pat_b, RB_NWT_LEN_B) == 0u,
           "site B: a changed register id is no match");
    }

    /* ---- scan (S1, S2, S3) -------------------------------------------- */
    place(buf, sizeof(buf), 10u, disk_a, RB_NWT_LEN_A);
    n = rb_nwt_scan(RB_NWT_SITE_A, buf, sizeof(buf), pat_a, RB_NWT_LEN_A, &off);
    ck(n == 1u && off == 10u, "one site A copy at offset 10 is found once (S3)");

    place(buf, sizeof(buf), 0u, disk_a, RB_NWT_LEN_A);
    n = rb_nwt_scan(RB_NWT_SITE_A, buf, RB_NWT_LEN_A, pat_a, RB_NWT_LEN_A, &off);
    ck(n == 1u, "a span exactly the pattern length finds it (S2 bound)");
    n = rb_nwt_scan(RB_NWT_SITE_A, buf, RB_NWT_LEN_A - 1u, pat_a, RB_NWT_LEN_A, &off);
    ck(n == 0u, "a span one byte short finds nothing (S1)");

    /* A copy straddling the END of the span is not an occurrence. */
    place(buf, sizeof(buf), 150u, disk_a, RB_NWT_LEN_A);   /* 150 + 54 > 160 */
    n = rb_nwt_scan(RB_NWT_SITE_A, buf, 160u, pat_a, RB_NWT_LEN_A, &off);
    ck(n == 0u, "a copy straddling the span end is not counted (S2)");

    /* Two copies: counted twice, first offset is the lower one. */
    place(buf, sizeof(buf), 4u, disk_b, RB_NWT_LEN_B);
    memcpy(buf + 80u, disk_b, RB_NWT_LEN_B);
    n = rb_nwt_scan(RB_NWT_SITE_B, buf, sizeof(buf), pat_b, RB_NWT_LEN_B, &off);
    ck(n == 2u && off == 4u, "two site B copies are counted and the first is reported");

    memset(buf, 0x90, sizeof(buf));
    ck(rb_nwt_scan(RB_NWT_SITE_A, buf, sizeof(buf), pat_a, RB_NWT_LEN_A, &off) == 0u
       && off == 0u, "no copy: zero, first offset zero");
    ck(rb_nwt_scan(RB_NWT_SITE_A, NULL, 160u, pat_a, RB_NWT_LEN_A, NULL) == 0u,
       "NULL base is refused (S1)");

    /* ---- plan (P1..P6) ------------------------------------------------- */
    ck(rb_nwt_plan(0, 1, 1, 1, 0x55) == RB_NWT_V_DISARMED, "unarmed refuses first (P1)");
    ck(rb_nwt_plan(1, 0, 1, 1, 0x55) == RB_NWT_V_OS_UNMEASURED, "unmeasured OS refuses (P2)");
    ck(rb_nwt_plan(1, 1, 0, 1, 0x55) == RB_NWT_V_TEXT_REFUSED, "text range refuses (P3)");
    ck(rb_nwt_plan(1, 1, 1, 0, 0x55) == RB_NWT_V_NO_MATCH, "no match refuses (P4)");
    ck(rb_nwt_plan(1, 1, 1, 2, 0x55) == RB_NWT_V_AMBIGUOUS, "two matches refuse (P5)");
    ck(rb_nwt_plan(1, 1, 1, 1, 0xc3) == RB_NWT_V_BYTE_UNEXPECTED,
       "an already-patched byte refuses (P6)");
    ck(rb_nwt_plan(1, 1, 1, 1, 0x55) == RB_NWT_V_READY, "every gate passed is READY");
    /* Order: a disarmed run with a bad OS still says DISARMED. */
    ck(rb_nwt_plan(0, 0, 0, 0, 0x00) == RB_NWT_V_DISARMED, "gates are checked in order (P1 first)");
    ck(rb_nwt_plan(1, 0, 0, 0, 0x00) == RB_NWT_V_OS_UNMEASURED, "OS outranks text (P2 before P3)");

    /* ---- after and changed: the shared 3smf checks ---------------------- */
    ck(rb_nwt_after(0u, RB_NWT_PATCH_BYTE) == RB_NWT_V_LOCK_FAILED, "a refused lock is LOCK_FAILED");
    ck(rb_nwt_after(1u, 0x55u) == RB_NWT_V_READBACK, "a readback that is not ret is READBACK");
    ck(rb_nwt_after(1u, RB_NWT_PATCH_BYTE) == RB_NWT_V_PATCHED, "ret read back is PATCHED");
    ck(rb_nwt_changed(0x55u, 0xc3u) == 1u, "55 -> c3 is a change");
    ck(rb_nwt_changed(0xc3u, 0xc3u) == 0u, "c3 -> c3 is not a change (rule 20)");

    /* ---- packing (K1..K3, V1) ------------------------------------------ */
    ck(rb_nwt_pack_counts(0u, 0u) == 0u, "counts 0,0 pack to 0");
    ck(rb_nwt_pack_counts(1u, 0u) == 0x01u, "site A count in bits 0..7 (K3)");
    ck(rb_nwt_pack_counts(0u, 1u) == 0x100u, "site B count in bits 8..15 (K3)");
    ck(rb_nwt_pack_counts(300u, 0u) == 0xffu, "a count of 300 saturates to 255 (K1)");
    ck(rb_nwt_pack_counts(0u, 300u) == 0xff00u, "B's count saturates to 255 (K2)");
    ck(rb_nwt_pack_counts(2u, 2u) == 0x202u, "2 and 2 pack to 0x202");
    ck(rb_nwt_pack_verdicts(RB_NWT_V_PATCHED, RB_NWT_V_READY) == 0x080bu,
       "verdict A (11) in bits 0..7, verdict B (8) in bits 8..15 (V1)");
    ck(rb_nwt_pack_verdicts(0x1ffu, 0u) == 0xffu, "a verdict wider than a byte is masked (V1)");

    if (fails == 0) { printf("nowait: ok\n"); }
    return fails;
}
