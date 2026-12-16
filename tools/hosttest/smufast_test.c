/* 3smf: the SMU-poll shortening's pattern, immediate and decision codes.
 *
 * The pattern's bytes are copied here as a LITERAL, from the on-disk
 * AMDRadeonX6000Framebuffer (verified in 3smf with a script that maps vmaddr to
 * file offset and requires exactly one match in the kext's __TEXT). A literal
 * copy here catches a typo in the macro that a copy of the macro could not.
 *
 * A break-it sweep removes one guard at a time in src/common/rb_smufast.h and
 * requires a FAIL or a compile error for each (rule 48). Every guard is named
 * in the header by its label (P1..P7, N1..N3, F1, F2, S1, S2, W1, W2, A1, A2, C1).
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "rb_smufast.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL smufast: %s\n", what); fails++; }
}

int smufast_tests(void);

/* The 35 bytes as they stand in AMDRadeonX6000Framebuffer (25G342). The
 * displacement and the immediate are the ones that build carries; the
 * displacement is a wildcard, so its value here is only traceability. */
static const uint8_t disk_pat[RB_SMF_PAT_LEN] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x48,
    0x89, 0xfb, 0x41, 0xbc, 0xbf, 0xf2, 0xfc, 0xff, 0x4c, 0x8d, 0x35, 0x34,
    0x93, 0x17, 0x00, 0x48, 0x8b, 0x3b, 0xbe, 0x74, 0x62, 0x01, 0x00,
};

static const uint8_t pat[] = { RB_SMF_PAT_BYTES };

/* A 64-byte region of inert bytes with the pattern dropped at `at`. */
static void place(uint8_t *buf, uint32_t size, uint32_t at, const uint8_t *src) {
    memset(buf, 0x90, size);
    memcpy(buf + at, src, RB_SMF_PAT_LEN);
}

int smufast_tests(void) {
    uint8_t buf[128];
    uint8_t copy[RB_SMF_PAT_LEN];
    uint64_t off = 0;
    uint32_t imm = 0;
    uint32_t n;
    uint8_t ib[RB_SMF_IMM_LEN];

    fails = 0;

    /* ---- the constants the disassembly fixed --------------------- */
    ck(RB_SMF_PAT_LEN == 35u, "the pattern is 35 bytes (+0x00..+0x22)");
    ck(RB_SMF_PAT_LEN >= 32u, "the pattern meets the 32-byte minimum");
    ck(RB_SMF_STOCK_ITERS == 0x30d41u, "stock is 200001 iterations (0x30d41)");
    ck(RB_SMF_STOCK_IMM == 0u - RB_SMF_STOCK_ITERS,
       "the stock immediate is 0 - 200001 (0xfffcf2bf)");
    ck(RB_SMF_STOCK_IMM == 0xfffcf2bfu, "stock immediate is bf f2 fc ff");
    ck(RB_SMF_ITER_DEFAULT == 16u, "the default is 16 iterations");
    ck(RB_SMF_ITER_MAX == 200001u, "the tunable ceiling is the stock count");

    /* ---- the macro is the disk's bytes, byte for byte ------------- */
    ck(sizeof(pat) == RB_SMF_PAT_LEN, "RB_SMF_PAT_BYTES has RB_SMF_PAT_LEN entries");
    ck(memcmp(pat, disk_pat, RB_SMF_PAT_LEN) == 0,
       "RB_SMF_PAT_BYTES equals the bytes of the on-disk function");
    ck(pat[0x0e] == 0x41 && pat[0x0f] == 0xbc,
       "+0x0e is the movl %imm,%r12d opcode (41 bc)");
    ck(pat[0x14] == 0x4c && pat[0x15] == 0x8d && pat[0x16] == 0x35,
       "+0x14 is the leaq %rip-relative opcode (4c 8d 35)");
    ck(pat[0x1b] == 0x48 && pat[0x1c] == 0x8b && pat[0x1d] == 0x3b,
       "+0x1b is the movq (%rbx),%rdi");
    ck(pat[0x1e] == 0xbe, "+0x1e is the movl $imm,%esi opcode");
    ck(rb_smf_read_imm(pat + RB_SMF_IMM_OFF) == RB_SMF_STOCK_IMM,
       "the pattern's immediate reads as the stock value");

    /* ---- the wildcards are exactly the immediate and the displacement */
    {
        uint32_t i, wild = 0;
        for (i = 0; i < RB_SMF_PAT_LEN; i++) {
            if (!rb_smf_care(i)) { wild++; }
        }
        ck(wild == 8u, "exactly eight bytes are wildcards (imm32 and disp32)");
        ck(rb_smf_care(0x0f) == 1u && rb_smf_care(0x14) == 1u &&
           rb_smf_care(0x1b) == 1u, "opcode bytes around the wildcards are compared");
        ck(rb_smf_care(0x10) == 0u && rb_smf_care(0x13) == 0u,
           "the immediate is a wildcard (so a patched site still matches)");
        ck(rb_smf_care(0x17) == 0u && rb_smf_care(0x1a) == 0u,
           "the leaq displacement is a wildcard");
    }

    /* ---- match_at ---------------------------------------------------- */
    memcpy(copy, pat, RB_SMF_PAT_LEN);
    ck(rb_smf_match_at(copy, pat, RB_SMF_PAT_LEN) == 1u, "an exact copy matches (F2)");
    copy[0x10] = 0xf0; copy[0x11] = 0xff; copy[0x12] = 0xff; copy[0x13] = 0xff;
    ck(rb_smf_match_at(copy, pat, RB_SMF_PAT_LEN) == 1u,
       "a patched immediate still matches, because it is a wildcard");
    memcpy(copy, pat, RB_SMF_PAT_LEN); copy[0] = 0x54;
    ck(rb_smf_match_at(copy, pat, RB_SMF_PAT_LEN) == 0u, "a changed first byte does not match");
    memcpy(copy, pat, RB_SMF_PAT_LEN); copy[0x0f] = 0xbd;
    ck(rb_smf_match_at(copy, pat, RB_SMF_PAT_LEN) == 0u, "a changed opcode byte does not match");
    memcpy(copy, pat, RB_SMF_PAT_LEN); copy[0x15] = 0x8c;
    ck(rb_smf_match_at(copy, pat, RB_SMF_PAT_LEN) == 0u, "a changed leaq opcode does not match");
    memcpy(copy, pat, RB_SMF_PAT_LEN); copy[0x1f] = 0xbf;
    ck(rb_smf_match_at(copy, pat, RB_SMF_PAT_LEN) == 0u,
       "a changed byte AFTER the leaq does not match (it is fixed)");
    ck(rb_smf_match_at(NULL, pat, RB_SMF_PAT_LEN) == 0u, "NULL live is refused (F1)");
    ck(rb_smf_match_at(copy, NULL, RB_SMF_PAT_LEN) == 0u, "NULL pattern is refused (F1)");
    memcpy(copy, pat, RB_SMF_PAT_LEN);   /* every byte of the prefix matches */
    ck(rb_smf_match_at(copy, pat, RB_SMF_PAT_LEN - 1u) == 0u, "a short length is refused even when the prefix matches (F1)");

    /* ---- scan ---------------------------------------------------------- */
    place(buf, 64u, 10u, pat);
    ck(rb_smf_scan(buf, 64u, pat, RB_SMF_PAT_LEN, &off) == 1u && off == 10u,
       "one occurrence: count 1, first offset 10 (S2)");

    /* An occurrence that ends exactly at the span's end is inside. */
    place(buf, 64u, 29u, pat);
    ck(rb_smf_scan(buf, 64u, pat, RB_SMF_PAT_LEN, &off) == 1u && off == 29u,
       "an occurrence ending exactly at span is counted");

    /* A span shorter than the pattern is refused before the loop (S1). */
    place(buf, 64u, 0u, pat);
    ck(rb_smf_scan(buf, RB_SMF_PAT_LEN - 1u, pat, RB_SMF_PAT_LEN, &off) == 0u,
       "a span one byte short of the pattern finds nothing");

    /* Straddling the span end, with the span long enough for the pattern: the
     * pattern sits at 10 and runs to 44, the span stops at 40. Only the loop
     * bound (S2) can refuse this one. The buffer holds the whole pattern, so a
     * bound that reads past the span finds it. */
    place(buf, 64u, 10u, pat);
    ck(rb_smf_scan(buf, 40u, pat, RB_SMF_PAT_LEN, &off) == 0u,
       "an occurrence running past the span end is not counted (S2)");

    /* Exactly one pattern's worth of span: found. */
    place(buf, 64u, 0u, pat);
    ck(rb_smf_scan(buf, RB_SMF_PAT_LEN, pat, RB_SMF_PAT_LEN, &off) == 1u && off == 0u,
       "span equal to the pattern length finds it at 0");

    /* Span shorter than the pattern: refused (S1). */
    ck(rb_smf_scan(buf, 10u, pat, RB_SMF_PAT_LEN, &off) == 0u && off == 0u,
       "span shorter than the pattern is refused (S1)");

    /* Two occurrences: the count is 2 and the caller refuses (P6). */
    place(buf, 128u, 4u, pat);
    memcpy(buf + 80u, pat, RB_SMF_PAT_LEN);
    ck(rb_smf_scan(buf, 128u, pat, RB_SMF_PAT_LEN, &off) == 2u && off == 4u,
       "two occurrences are counted as two, first at 4");

    /* None: count 0 and a first offset of 0. */
    memset(buf, 0x90, 128u);
    ck(rb_smf_scan(buf, 128u, pat, RB_SMF_PAT_LEN, &off) == 0u && off == 0u,
       "no occurrence: count 0");
    ck(rb_smf_scan(NULL, 128u, pat, RB_SMF_PAT_LEN, &off) == 0u,
       "NULL base is refused (S1)");

    /* ---- n -> immediate -------------------------------------------------- */
    ck(rb_smf_n_to_imm(16u, &imm) == RB_SMF_V_READY && imm == 0xfffffff0u,
       "16 iterations is immediate 0xfffffff0 (the default)");
    ck(rb_smf_n_to_imm(1u, &imm) == RB_SMF_V_READY && imm == 0xffffffffu,
       "1 iteration is immediate 0xffffffff");
    ck(rb_smf_n_to_imm(200001u, &imm) == RB_SMF_V_READY && imm == RB_SMF_STOCK_IMM,
       "200001 iterations is the stock immediate");
    ck(rb_smf_n_to_imm(0u, &imm) == RB_SMF_V_N_RANGE && imm == 0u,
       "0 iterations is refused: it would be 2^32 (N1)");
    ck(rb_smf_n_to_imm(200002u, &imm) == RB_SMF_V_N_RANGE && imm == 0u,
       "one above the stock count is refused (N2)");
    ck(rb_smf_n_to_imm(0xffffffffu, &imm) == RB_SMF_V_N_RANGE,
       "a negative tunable (as uint32) is refused (N2)");
    for (n = 1u; n <= 200001u; n = (n < 16u) ? n + 1u : n * 3u + 1u) {
        if (n > 200001u) { break; }
        if (rb_smf_n_to_imm(n, &imm) != RB_SMF_V_READY || (0u - imm) != n) {
            ck(0, "the iteration count round-trips through the immediate (N3)");
            break;
        }
    }
    ck(rb_smf_n_to_imm(12345u, &imm) == RB_SMF_V_READY && (0u - imm) == 12345u,
       "a mid-range count round-trips (N3)");

    /* ---- immediate bytes, little endian -------------------------------- */
    rb_smf_imm_bytes(0xfffffff0u, ib);
    ck(ib[0] == 0xf0 && ib[1] == 0xff && ib[2] == 0xff && ib[3] == 0xff,
       "the default immediate is stored f0 ff ff ff (little endian)");
    rb_smf_imm_bytes(RB_SMF_STOCK_IMM, ib);
    ck(ib[0] == 0xbf && ib[1] == 0xf2 && ib[2] == 0xfc && ib[3] == 0xff,
       "the stock immediate is stored bf f2 fc ff");
    ck(rb_smf_read_imm(ib) == RB_SMF_STOCK_IMM, "read_imm inverts imm_bytes");

    /* ---- plan: the gate order and each refusal ------------------------- */
    ck(rb_smf_plan(1u, 1u, 1u, 16u, 1u, RB_SMF_STOCK_IMM) == RB_SMF_V_READY,
       "the clean case is READY");
    ck(rb_smf_plan(0u, 1u, 1u, 16u, 1u, RB_SMF_STOCK_IMM) == RB_SMF_V_DISARMED,
       "no token is DISARMED (P1)");
    ck(rb_smf_plan(1u, 0u, 1u, 16u, 1u, RB_SMF_STOCK_IMM) == RB_SMF_V_OS_UNMEASURED,
       "an OS without RB_OSD_KEXTOFF is OS_UNMEASURED (P2)");
    ck(rb_smf_plan(1u, 1u, 0u, 16u, 1u, RB_SMF_STOCK_IMM) == RB_SMF_V_TEXT_REFUSED,
       "a range that is not a kext image is TEXT_REFUSED (P3)");
    ck(rb_smf_plan(1u, 1u, 1u, 0u, 1u, RB_SMF_STOCK_IMM) == RB_SMF_V_N_RANGE,
       "a tunable of 0 is N_RANGE (P4)");
    ck(rb_smf_plan(1u, 1u, 1u, 200002u, 1u, RB_SMF_STOCK_IMM) == RB_SMF_V_N_RANGE,
       "a tunable above the stock count is N_RANGE (P4)");
    ck(rb_smf_plan(1u, 1u, 1u, 16u, 0u, RB_SMF_STOCK_IMM) == RB_SMF_V_NO_MATCH,
       "no site is NO_MATCH (P5)");
    ck(rb_smf_plan(1u, 1u, 1u, 16u, 2u, RB_SMF_STOCK_IMM) == RB_SMF_V_AMBIGUOUS,
       "two sites is AMBIGUOUS, never a pick (P6)");
    ck(rb_smf_plan(1u, 1u, 1u, 16u, 1u, 0xfffffff0u) == RB_SMF_V_IMM_UNEXPECTED,
       "an already-patched immediate is IMM_UNEXPECTED (P7)");
    ck(rb_smf_plan(1u, 1u, 1u, 16u, 1u, 0x12345678u) == RB_SMF_V_IMM_UNEXPECTED,
       "a different build's immediate is IMM_UNEXPECTED (P7)");
    ck(rb_smf_plan(0u, 0u, 0u, 0u, 0u, 0u) == RB_SMF_V_DISARMED,
       "the first gate wins: disarmed is reported even when everything else fails");
    ck(rb_smf_plan(1u, 0u, 1u, 16u, 2u, 0u) == RB_SMF_V_OS_UNMEASURED,
       "OS is checked before the match count");

    /* ---- after: the write's own verdict and the rule 20 pair ---------- */
    ck(rb_smf_after(0u, 0xfffffff0u, 0xfffffff0u) == RB_SMF_V_LOCK_FAILED,
       "a refused lock is LOCK_FAILED even if the readback agrees (A1)");
    ck(rb_smf_after(1u, 0xfffffff0u, 0xfffcf2bfu) == RB_SMF_V_READBACK,
       "a readback that disagrees is READBACK (A2)");
    ck(rb_smf_after(1u, 0xfffffff0u, 0xfffffff0u) == RB_SMF_V_PATCHED,
       "a readback that agrees is PATCHED");
    ck(rb_smf_changed(RB_SMF_STOCK_IMM, 0xfffffff0u) == 1u,
       "the default write changes the immediate (C1)");
    ck(rb_smf_changed(RB_SMF_STOCK_IMM, RB_SMF_STOCK_IMM) == 0u,
       "a 200001 write changes nothing: changed 0 beside applied 1 (rule 20, C1)");

    /* ---- end to end on a synthetic kext image --------------------------- */
    {
        uint8_t img[128];
        uint64_t at = 0;
        uint32_t m, lv, verdict, now, tgt = 0;
        place(img, 128u, 40u, pat);
        m = rb_smf_scan(img, 128u, pat, RB_SMF_PAT_LEN, &at);
        lv = (m == 1u) ? rb_smf_read_imm(img + at + RB_SMF_IMM_OFF) : 0u;
        verdict = rb_smf_plan(1u, 1u, 1u, 16u, m, lv);
        ck(verdict == RB_SMF_V_READY && at == 40u,
           "the synthetic image plans READY at its one site");
        if (verdict == RB_SMF_V_READY) {
            rb_smf_n_to_imm(16u, &tgt);
            rb_smf_imm_bytes(tgt, img + at + RB_SMF_IMM_OFF);
            now = rb_smf_read_imm(img + at + RB_SMF_IMM_OFF);
            ck(rb_smf_after(1u, tgt, now) == RB_SMF_V_PATCHED && now == tgt,
               "the write reads back and is PATCHED");
            ck(rb_smf_changed(lv, now) == 1u, "and it changed the immediate");
            /* A second apply on the same image must refuse: the immediate is no
             * longer stock, so nothing is written twice. */
            m = rb_smf_scan(img, 128u, pat, RB_SMF_PAT_LEN, &at);
            lv = rb_smf_read_imm(img + at + RB_SMF_IMM_OFF);
            ck(rb_smf_plan(1u, 1u, 1u, 16u, m, lv) == RB_SMF_V_IMM_UNEXPECTED,
               "a second apply refuses: the site is already patched (P7)");
        }
    }

    /* ===== site 2: the rn-family poll (rn_smu_wait_for_response) ========= */
    {
        /* The 48 bytes as they stand in AMDRadeonX6000Framebuffer (25G342),
         * from the disk at vm 0xc0ffdb3. Literal, so a macro typo is caught. */
        static const uint8_t disk2[RB_SMF2_PAT_LEN] = {
            0x41, 0xbd, 0xbf, 0xf2, 0xfc, 0xff,
            0x4c, 0x8d, 0x25, 0x7e, 0x66, 0x07, 0x00,
            0x48, 0x8b, 0x3b,
            0xbe, 0x9b, 0x62, 0x01, 0x00,
            0x4c, 0x89, 0xe2,
            0xe8, 0x65, 0x49, 0xf6, 0xff,
            0x85, 0xc0,
            0x75, 0x11,
            0xbf, 0x0a, 0x00, 0x00, 0x00,
            0xe8, 0xbb, 0x20, 0xec, 0xff,
            0x41, 0xff, 0xc5,
            0x75, 0xdd,
        };
        static const uint8_t pat2[] = { RB_SMF2_PAT_BYTES };
        uint8_t c2[RB_SMF2_PAT_LEN];
        uint8_t b2[160];
        uint64_t o2 = 0;
        uint32_t i, wild = 0;
        uint32_t m, lv, verdict, now, tgt = 0;
        uint8_t ib2[RB_SMF_IMM_LEN];

        ck(sizeof(pat2) == 48u, "site 2 macro has 48 entries");
        ck(memcmp(pat2, disk2, RB_SMF2_PAT_LEN) == 0,
           "site 2 macro equals the disk bytes at vm 0xc0ffdb3");
        ck(RB_SMF2_PAT_LEN >= 32u, "site 2 pattern meets the 32-byte minimum");
        ck(pat2[0] == 0x41 && pat2[1] == 0xbd, "site 2 +0x00 is movl %imm,%r13d (41 bd)");
        ck(RB_SMF2_IMM_OFF == 2u && rb_smf_read_imm(pat2 + RB_SMF2_IMM_OFF) == RB_SMF2_STOCK_IMM,
           "site 2 immediate sits at +0x02 and reads as stock");
        ck(RB_SMF2_STOCK_IMM == 0u - RB_SMF_STOCK_ITERS,
           "site 2 stock is 200001 iterations, the same count as site 1");
        ck(pat2[0x0d] == 0x48 && pat2[0x0e] == 0x8b && pat2[0x0f] == 0x3b,
           "site 2 +0x0d is movq (%rbx),%rdi");
        ck(pat2[0x2e] == 0x75 && pat2[0x2f] == 0xdd, "site 2 ends in jne back to the loop");
        ck(pat2[0x1f] == 0x75 && pat2[0x20] == 0x11, "site 2 exits with jne on a non-zero read");

        for (i = 0u; i < RB_SMF2_PAT_LEN; i++) { if (!rb_smf2_care(i)) { wild++; } }
        ck(wild == 16u, "site 2 has sixteen wildcard bytes (four displacement groups)");

        /* ---- match ------------------------------------------------------ */
        memcpy(c2, pat2, RB_SMF2_PAT_LEN);
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN) == 1u, "site 2 exact copy matches (G2)");
        c2[0x02] = 0xf0; c2[0x03] = 0xff; c2[0x04] = 0xff; c2[0x05] = 0xff;
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN) == 1u,
           "site 2 patched immediate still matches (X1)");
        memcpy(c2, pat2, RB_SMF2_PAT_LEN); c2[0x09] = 0x11; c2[0x0a] = 0x22;
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN) == 1u,
           "site 2 leaq displacement may differ and still match (X2)");
        memcpy(c2, pat2, RB_SMF2_PAT_LEN); c2[0x19] = 0x99; c2[0x1a] = 0x98;
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN) == 1u,
           "site 2 callq read rel32 may differ and still match (X3)");
        memcpy(c2, pat2, RB_SMF2_PAT_LEN); c2[0x27] = 0x77; c2[0x28] = 0x66;
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN) == 1u,
           "site 2 callq usdelay rel32 may differ and still match (X4)");
        memcpy(c2, pat2, RB_SMF2_PAT_LEN); c2[0x01] = 0xbc;
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN) == 0u,
           "site 2 changed opcode byte does not match (G2)");
        memcpy(c2, pat2, RB_SMF2_PAT_LEN); c2[0x2e] = 0x74;
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN) == 0u,
           "site 2 changed jne back does not match (G2)");
        memcpy(c2, pat2, RB_SMF2_PAT_LEN); c2[0x0d] = 0x49;
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN) == 0u,
           "site 2 changed fixed byte after a wildcard does not match (G2)");
        memcpy(c2, pat2, RB_SMF2_PAT_LEN);
        ck(rb_smf2_match_at(NULL, pat2, RB_SMF2_PAT_LEN) == 0u, "site 2 NULL live is refused (G1)");
        ck(rb_smf2_match_at(c2, pat2, RB_SMF2_PAT_LEN - 1u) == 0u,
           "site 2 short length refused even when the prefix matches (G1)");

        /* ---- scan ------------------------------------------------------- */
        memset(b2, 0x90, sizeof(b2));
        memcpy(b2 + 10, pat2, RB_SMF2_PAT_LEN);
        ck(rb_smf2_scan(b2, 128u, pat2, RB_SMF2_PAT_LEN, &o2) == 1u && o2 == 10u,
           "site 2 one occurrence: count 1 at offset 10 (G4)");
        ck(rb_smf2_scan(b2, 58u, pat2, RB_SMF2_PAT_LEN, &o2) == 1u && o2 == 10u,
           "site 2 occurrence ending exactly at span is counted");
        ck(rb_smf2_scan(b2, 50u, pat2, RB_SMF2_PAT_LEN, &o2) == 0u,
           "site 2 occurrence running past the span end is not counted (G4)");
        ck(rb_smf2_scan(b2, 47u, pat2, RB_SMF2_PAT_LEN, &o2) == 0u,
           "site 2 span one byte short of the pattern finds nothing");
        memcpy(b2 + 70u, pat2, RB_SMF2_PAT_LEN);
        ck(rb_smf2_scan(b2, 128u, pat2, RB_SMF2_PAT_LEN, &o2) == 2u && o2 == 10u,
           "site 2 two occurrences are counted as two (Q6 input)");
        memset(b2, 0x90, sizeof(b2));
        ck(rb_smf2_scan(b2, 128u, pat2, RB_SMF2_PAT_LEN, &o2) == 0u && o2 == 0u,
           "site 2 no occurrence: count 0");
        ck(rb_smf2_scan(NULL, 128u, pat2, RB_SMF2_PAT_LEN, &o2) == 0u,
           "site 2 NULL base is refused (G3)");

        /* ---- the two sites cannot be confused -------------------------- */
        memset(b2, 0x90, sizeof(b2));
        memcpy(b2 + 10, pat2, RB_SMF2_PAT_LEN);
        ck(rb_smf_scan(b2, 128u, pat, RB_SMF_PAT_LEN, &o2) == 0u,
           "site 1's pattern does not find site 2's bytes");
        memset(b2, 0x90, sizeof(b2));
        memcpy(b2 + 10, pat, RB_SMF_PAT_LEN);
        ck(rb_smf2_scan(b2, 128u, pat2, RB_SMF2_PAT_LEN, &o2) == 0u,
           "site 2's pattern does not find site 1's bytes");

        /* ---- plan: the gate order and each refusal (Q1..Q7) ------------- */
        ck(rb_smf2_plan(1u, 1u, 1u, 16u, 1u, RB_SMF2_STOCK_IMM) == RB_SMF_V_READY,
           "site 2 clean case is READY");
        ck(rb_smf2_plan(0u, 1u, 1u, 16u, 1u, RB_SMF2_STOCK_IMM) == RB_SMF_V_DISARMED,
           "site 2 no token is DISARMED (Q1)");
        ck(rb_smf2_plan(1u, 0u, 1u, 16u, 1u, RB_SMF2_STOCK_IMM) == RB_SMF_V_OS_UNMEASURED,
           "site 2 unmeasured OS is OS_UNMEASURED (Q2)");
        ck(rb_smf2_plan(1u, 1u, 0u, 16u, 1u, RB_SMF2_STOCK_IMM) == RB_SMF_V_TEXT_REFUSED,
           "site 2 range that is not a kext image is TEXT_REFUSED (Q3)");
        ck(rb_smf2_plan(1u, 1u, 1u, 0u, 1u, RB_SMF2_STOCK_IMM) == RB_SMF_V_N_RANGE,
           "site 2 tunable of 0 is N_RANGE (Q4)");
        ck(rb_smf2_plan(1u, 1u, 1u, 200002u, 1u, RB_SMF2_STOCK_IMM) == RB_SMF_V_N_RANGE,
           "site 2 tunable above the stock count is N_RANGE (Q4)");
        ck(rb_smf2_plan(1u, 1u, 1u, 16u, 0u, RB_SMF2_STOCK_IMM) == RB_SMF_V_NO_MATCH,
           "site 2 no site is NO_MATCH (Q5)");
        ck(rb_smf2_plan(1u, 1u, 1u, 16u, 2u, RB_SMF2_STOCK_IMM) == RB_SMF_V_AMBIGUOUS,
           "site 2 two sites is AMBIGUOUS (Q6)");
        ck(rb_smf2_plan(1u, 1u, 1u, 16u, 1u, 0xfffffff0u) == RB_SMF_V_IMM_UNEXPECTED,
           "site 2 already-patched immediate is IMM_UNEXPECTED (Q7)");
        ck(rb_smf2_plan(0u, 0u, 0u, 0u, 0u, 0u) == RB_SMF_V_DISARMED,
           "site 2 the first gate wins");

        /* ---- end to end: write once, refuse a second apply ---------------- */
        memset(b2, 0x90, sizeof(b2));
        memcpy(b2 + 40u, pat2, RB_SMF2_PAT_LEN);
        m = rb_smf2_scan(b2, 128u, pat2, RB_SMF2_PAT_LEN, &o2);
        lv = (m == 1u) ? rb_smf_read_imm(b2 + o2 + RB_SMF2_IMM_OFF) : 0u;
        verdict = rb_smf2_plan(1u, 1u, 1u, 16u, m, lv);
        ck(verdict == RB_SMF_V_READY && o2 == 40u, "site 2 synthetic image plans READY at its one site");
        if (verdict == RB_SMF_V_READY) {
            rb_smf_n_to_imm(16u, &tgt);
            rb_smf_imm_bytes(tgt, ib2);
            memcpy(b2 + o2 + RB_SMF2_IMM_OFF, ib2, RB_SMF_IMM_LEN);
            now = rb_smf_read_imm(b2 + o2 + RB_SMF2_IMM_OFF);
            ck(rb_smf_after(1u, tgt, now) == RB_SMF_V_PATCHED && now == 0xfffffff0u,
               "site 2 write reads back and is PATCHED");
            ck(rb_smf_changed(lv, now) == 1u, "site 2 write changed the immediate");
            m = rb_smf2_scan(b2, 128u, pat2, RB_SMF2_PAT_LEN, &o2);
            lv = rb_smf_read_imm(b2 + o2 + RB_SMF2_IMM_OFF);
            ck(rb_smf2_plan(1u, 1u, 1u, 16u, m, lv) == RB_SMF_V_IMM_UNEXPECTED,
               "site 2 second apply refuses: the site is already patched (Q7)");
        }
    }

    /* ---- every verdict code is distinct, and UNSET is 0 ---------------- */
    {
        const uint32_t codes[] = {
            RB_SMF_V_DISARMED, RB_SMF_V_OS_UNMEASURED, RB_SMF_V_TEXT_REFUSED,
            RB_SMF_V_N_RANGE, RB_SMF_V_NO_MATCH, RB_SMF_V_AMBIGUOUS,
            RB_SMF_V_IMM_UNEXPECTED, RB_SMF_V_READY, RB_SMF_V_LOCK_FAILED,
            RB_SMF_V_READBACK, RB_SMF_V_PATCHED,
        };
        int distinct = 1;
        unsigned i, j;
        for (i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
            if (codes[i] == RB_SMF_V_UNSET) { distinct = 0; }
            for (j = i + 1; j < sizeof(codes) / sizeof(codes[0]); j++) {
                if (codes[i] == codes[j]) { distinct = 0; }
            }
        }
        ck(distinct, "verdict codes are distinct and none is UNSET (rule 14)");
        ck(RB_SMF_V_UNSET == 0u, "UNSET is 0, so an unwritten diag reads as unset");
    }

    if (fails == 0) { printf("smufast: ok\n"); }
    return fails;
}
