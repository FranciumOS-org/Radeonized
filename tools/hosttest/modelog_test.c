/* 3bnd-bg / 3bi: -rbgpudal mode-validation log (src/common/rb_modelog.h).
 *
 * Checks the pure record logic only: the distinct-record table (dedupe with a
 * count), the 0xcc timing source (+0x2c), the IODetailedTimingInformationV2
 * field offsets, and the entry-prologue guard. The routes and pointer checks
 * live in the plugin and are checked by the build and the kmutil step (journal
 * 3bnd-bi). The break-it run for the dedupe key is in the journal (rule 48).
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/common/rb_modelog.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL modelog: %s\n", what); fails++; }
}

int modelog_tests(void);

/* A 720x576 IODetailedTimingInformationV2 prefix (50 Hz, 27 MHz pixel clock,
 * H total 864, V total 625), written at the offsets the header names. */
static void fill_timing_720x576(uint8_t b[RB_MODELOG_TIMING_BYTES]) {
    uint32_t i;
    for (i = 0u; i < RB_MODELOG_TIMING_BYTES; i++) b[i] = 0u;
    b[RB_MODELOG_T_HSCALED + 0] = 720u & 0xffu;  b[RB_MODELOG_T_HSCALED + 1] = 720u >> 8;
    b[RB_MODELOG_T_VSCALED + 0] = 576u & 0xffu;  b[RB_MODELOG_T_VSCALED + 1] = 576u >> 8;
    b[RB_MODELOG_T_HACT + 0] = 720u & 0xffu;     b[RB_MODELOG_T_HACT + 1] = 720u >> 8;
    b[RB_MODELOG_T_HBLK + 0] = 144u;
    b[RB_MODELOG_T_VACT + 0] = 576u & 0xffu;     b[RB_MODELOG_T_VACT + 1] = 576u >> 8;
    b[RB_MODELOG_T_VBLK + 0] = 49u;
    /* pixel clock, u64 little-endian: 27000000 = 0x019bfcc0 */
    b[RB_MODELOG_T_PCLK + 0] = 0xc0u; b[RB_MODELOG_T_PCLK + 1] = 0xfcu;
    b[RB_MODELOG_T_PCLK + 2] = 0x9bu; b[RB_MODELOG_T_PCLK + 3] = 0x01u;
}

static uint32_t dw_at(const uint32_t *w, uint32_t byte_off) {
    return w[byte_off / 4u];
}

/* A raw timing as validateDetailedTiming sees it for arg 0xcc: the first
 * argument points at an IOFBDisplayModeDescription with the V2 struct at +0x2c. */
static void fill_desc_0x2c(uint8_t d[0x2c + RB_MODELOG_TIMING_BYTES], uint8_t t[RB_MODELOG_TIMING_BYTES]) {
    memset(d, 0xa5, 0x2c + RB_MODELOG_TIMING_BYTES);   /* the description's own bytes */
    memcpy(d + 0x2c, t, RB_MODELOG_TIMING_BYTES);
}

int modelog_tests(void) {
    rb_modelog_t *st = (rb_modelog_t *)calloc(1, sizeof(rb_modelog_t));
    uint32_t *blob = (uint32_t *)calloc(RB_MODELOG_BLOB_DW, sizeof(uint32_t));
    uint8_t tb[RB_MODELOG_TIMING_BYTES];
    uint8_t desc[0x2c + RB_MODELOG_TIMING_BYTES];
    uint32_t raw[RB_MODELOG_RAW_DW];
    uint32_t raw2[RB_MODELOG_RAW_DW];
    uint32_t info[RB_MODELOG_INFO_DW] = { 0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u };
    uint32_t i;
    uint32_t w[RB_MODELOG_REC_DW];
    const uint8_t prolog_dt[6]  = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    const uint8_t prolog_pop[6] = { 0x4d, 0x85, 0xc0, 0x0f, 0x84, 0xa6 };

    if (!st || !blob) { printf("FAIL modelog: allocation\n"); fails++; free(st); free(blob); return 1; }

    /* ---- sizes: the numbers the decoder and the plugin both rely on ---------- */
    ck(RB_MODELOG_RAW_DW == 22u, "raw is 22 dwords (0x58 bytes)");
    ck(RB_MODELOG_INFO_DW == 6u, "info is 6 dwords (0x18 bytes)");
    ck(RB_MODELOG_REC_DW == 38u, "record is 38 dwords");
    ck(RB_MODELOG_BLOB_DW == 12u + 224u * 38u, "blob is header + 224 records");
    ck(sizeof(rb_modelog_rec_t) == RB_MODELOG_REC_DW * 4u, "record struct has no padding");

    /* ---- the entry prologue (rule 2) ----------------------------------------- */
    ck(rb_modelog_prologue_ok(prolog_dt, 5u), "DT/NTB/ATI/SM prologue is accepted");
    ck(!rb_modelog_prologue_ok(prolog_pop, 5u),
       "populateAndSave prologue (branch first) is refused");
    ck(!rb_modelog_prologue_ok(prolog_dt, 4u), "fewer than 5 bytes is refused");
    ck(!rb_modelog_prologue_ok(0, 5u), "NULL is refused");

    /* ---- the page-span guard (the plugin's raw copies) ----------------------- */
    ck(rb_modelog_span_ok(0xffffff8000001000ull, 0x58u), "a 0x58 copy at a page start fits");
    ck(rb_modelog_span_ok(0xffffff8000001fa8ull, 0x58u), "a copy ending exactly on the page edge fits");
    ck(!rb_modelog_span_ok(0xffffff8000001fb0ull, 0x58u), "a copy crossing the page edge is refused");
    ck(!rb_modelog_span_ok(0xffffff8000001000ull, 0x1001u), "a copy longer than a page is refused");

    /* ---- the DT timing source: 0xcc reads +0x2c, anything else reads +0 ------ */
    ck(rb_modelog_timing_off(0xccull) == 0x2cu, "arg 0xcc takes the timing at +0x2c");
    ck(rb_modelog_timing_off(0x0ull) == 0u, "arg 0 takes the timing at +0");
    ck(rb_modelog_timing_off(0xcdull) == 0u, "arg 0xcd (next value) takes +0");
    ck(rb_modelog_timing_off(0x1cccull) == 0u, "arg 0x1cc (not 0xcc) takes +0");
    ck(rb_modelog_timing_off(0xcc00000000ull) == 0u, "arg with high bits set takes +0");

    fill_timing_720x576(tb);
    fill_desc_0x2c(desc, tb);
    rb_modelog_bytes_to_dw(desc + rb_modelog_timing_off(0xccull), RB_MODELOG_TIMING_BYTES, raw);
    ck(dw_at(raw, RB_MODELOG_T_HACT) == 720u, "0xcc: H active reads 720 at +0x40");
    ck(dw_at(raw, RB_MODELOG_T_VACT) == 576u, "0xcc: V active reads 576 at +0x50");
    ck(raw[RB_MODELOG_T_PCLK / 4u] == 27000000u, "0xcc: pixel clock reads 27000000 at +0x28");
    ck(raw[RB_MODELOG_T_PCLK / 4u + 1u] == 0u, "0xcc: pixel clock high dword is 0");
    rb_modelog_bytes_to_dw(desc, RB_MODELOG_TIMING_BYTES, raw2);   /* the wrong source, at +0 */
    ck(raw2[RB_MODELOG_T_PCLK / 4u] != 27000000u, "+0 source does not show the 0xcc clock");

    /* ---- field offsets against IODetailedTimingInformationV2 ----------------- */
    rb_modelog_bytes_to_dw(tb, RB_MODELOG_TIMING_BYTES, raw);
    ck(dw_at(raw, RB_MODELOG_T_HACT) == 720u, "H active reads 720 at +0x40");
    ck(dw_at(raw, RB_MODELOG_T_VACT) == 576u, "V active reads 576 at +0x50");
    ck(dw_at(raw, RB_MODELOG_T_HSCALED) == 720u, "H scaled reads 720 at +0x18");
    ck(dw_at(raw, RB_MODELOG_T_VSCALED) == 576u, "V scaled reads 576 at +0x1c");
    ck(dw_at(raw, RB_MODELOG_T_HBLK) == 144u, "H blank reads 144 at +0x44");
    ck(dw_at(raw, RB_MODELOG_T_VBLK) == 49u, "V blank reads 49 at +0x54");
    ck(dw_at(raw, RB_MODELOG_T_HACT) + dw_at(raw, RB_MODELOG_T_HBLK) == 864u,
       "H total is active + blank = 864");
    ck(dw_at(raw, RB_MODELOG_T_VACT) + dw_at(raw, RB_MODELOG_T_VBLK) == 625u,
       "V total is active + blank = 625");
    ck(27000000u / (864u * 625u) == 50u, "720x576 at 27 MHz is 50 Hz");
    ck(RB_MODELOG_T_HACT == 0x40u && RB_MODELOG_T_VACT == 0x50u && RB_MODELOG_T_PCLK == 0x28u
       && RB_MODELOG_T_HSCALED == 0x18u, "named offsets match IODetailedTimingInformationV2");

    /* ---- meta packing -------------------------------------------------------- */
    ck(rb_modelog_meta(RB_MODELOG_KIND_NTB, 1u, RB_MODELOG_F_RAW | RB_MODELOG_F_FB)
           == (2u | (1u << 8) | ((1u | 4u) << 16)), "meta packs kind, fb and flags");

    /* ---- dedupe: identical offers are one record with a count ---------------- */
    ck(rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0xE00002E6u, 10u, 0xcc, 0u, 0u, raw, 0) == 1,
       "first offer is accepted");
    ck(rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0xE00002E6u, 11u, 0xcc, 0u, 0u, raw, 0) == 1,
       "identical offer is accepted");
    ck(rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0xE00002E6u, 12u, 0xcc, 0u, 0u, raw, 0) == 1,
       "third identical offer is accepted");
    ck(st->n == 1u, "three identical offers make one record");
    ck(st->rec[0].count == 3u, "the record counts three offers");
    ck(st->rec[0].seq_first == 1u && st->rec[0].seq_last == 3u, "seq range is first..last");
    ck(st->rec[0].up_first == 10u && st->rec[0].up_last == 12u, "uptime range is first..last");
    ck(st->rec[0].arg_lo == 0xccu, "the record keeps the first argument");
    ck(st->total == 3u && st->kind_n[RB_MODELOG_KIND_DT] == 3u, "total and kind count see all three");

    raw[0] ^= 1u;   /* one byte of the timing differs: a new record */
    rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0xE00002E6u, 13u, 0xcc, 0u, 0u, raw, 0);
    ck(st->n == 2u, "a different timing is a new record");
    raw[0] ^= 1u;
    rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0u, 14u, 0xcc, 0u, 0u, raw, 0);
    ck(st->n == 3u, "a different ret is a new record");
    rb_modelog_offer(st, RB_MODELOG_KIND_DT, 2u, RB_MODELOG_F_RAW, 0u, 15u, 0xcc, 0u, 0u, raw, 0);
    ck(st->n == 4u, "a different fb is a new record");
    rb_modelog_offer(st, RB_MODELOG_KIND_NTB, 2u, RB_MODELOG_F_RAW, 0u, 16u, 0u, 0u, 0u, raw, 0);
    ck(st->n == 5u, "a different kind is a new record");
    rb_modelog_offer(st, RB_MODELOG_KIND_DT, 2u, 0u, 0u, 17u, 0xcc, 0u, 0u, 0, 0);
    ck(st->n == 6u, "a different flags word (timing not copied) is a new record");
    rb_modelog_offer(st, RB_MODELOG_KIND_DT, 2u, RB_MODELOG_F_RAW, 0u, 18u, 0xcc, 0u, 0u, raw, 0);
    ck(st->n == 6u && st->rec[3].count == 2u, "a repeat of an earlier key adds to its count");

    /* ---- the 0xcc copy: the record holds the description's V2 bytes --------- */
    ck(dw_at(raw, RB_MODELOG_T_HACT) == 720u, "record raw keeps H active");

    /* ---- ATI keeps the info bytes -------------------------------------------- */
    rb_modelog_offer(st, RB_MODELOG_KIND_ATI, RB_MODELOG_FB_NONE, RB_MODELOG_F_INFO, 0u, 20u,
                     0u, 0u, 0u, 0, info);
    ck(st->rec[st->n - 1u].info[2] == 0x33u && st->rec[st->n - 1u].info[5] == 0x66u,
       "ATI record keeps its info dwords in order");

    /* ---- refused offers ------------------------------------------------------- */
    ck(rb_modelog_offer(0, RB_MODELOG_KIND_DT, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0, 0) == 0,
       "NULL state is refused");
    ck(rb_modelog_offer(st, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0, 0) == 0, "kind 0 is refused");
    ck(rb_modelog_offer(st, RB_MODELOG_KINDS, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0, 0) == 0,
       "kind past the table is refused");
    ck(st->total == 10u, "refused offers do not count (ten valid offers so far)");

    /* ---- fill to the cap, then the next new record is dropped ---------------- */
    memset(st, 0, sizeof(*st));
    for (i = 0u; i < RB_MODELOG_CAP; i++) {
        uint32_t r0[RB_MODELOG_RAW_DW];
        memset(r0, 0, sizeof(r0));
        r0[0] = i + 1u;
        rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0xE00002E6u, i, 0u, 0u, 0u, r0, 0);
    }
    ck(st->n == RB_MODELOG_CAP && st->dropped == 0u, "224 distinct records fill the table, none dropped");
    {
        uint32_t r0[RB_MODELOG_RAW_DW];
        memset(r0, 0, sizeof(r0));
        r0[0] = 0xffffu;
        rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0xE00002E6u, 999u, 0u, 0u, 0u, r0, 0);
        ck(st->n == RB_MODELOG_CAP && st->dropped == 1u, "a new record with no slot is dropped and counted");
        memset(r0, 0, sizeof(r0));
        r0[0] = 1u;   /* an existing key still counts after the table is full */
        rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0xE00002E6u, 1000u, 0u, 0u, 0u, r0, 0);
        ck(st->rec[0].count == 2u && st->dropped == 1u, "a repeat after full still counts, not dropped");
    }
    ck(st->total == RB_MODELOG_CAP + 2u, "total counts every valid offer");

    /* ---- pack: header and records -------------------------------------------- */
    rb_modelog_pack(st, blob);
    ck(blob[0] == RB_MODELOG_VER && RB_MODELOG_VER == 2u, "header version is 2");
    ck(blob[1] == st->total, "header total");
    ck(blob[2] == RB_MODELOG_CAP && blob[3] == RB_MODELOG_CAP, "header n and cap");
    ck(blob[4] == 1u, "header dropped");
    ck(blob[8] == st->kind_n[RB_MODELOG_KIND_DT], "header DT count");
    rb_modelog_pack_rec(&st->rec[0], w);
    ck(w[2] == st->rec[0].count && w[0] == st->rec[0].meta, "record packs meta and count");
    ck(w[RB_MODELOG_REC_HDR_DW + 0] == 1u && w[RB_MODELOG_REC_HDR_DW + RB_MODELOG_T_HACT / 4u] == 0u,
       "record packs raw dwords after the header (rec 0 raw[0] is 1, H active 0 after the reset)");
    ck(blob[RB_MODELOG_HDR_DW + 2] == st->rec[0].count, "first record count sits in the blob");
    ck(blob[RB_MODELOG_HDR_DW + RB_MODELOG_REC_DW + 2] == st->rec[1].count,
       "second record starts one record after the first");

    free(blob);
    free(st);
    if (!fails)
        printf("modelog: 0xcc +0x2c source, V2 field offsets, dedupe with count, cap, pack: passed\n");
    return fails ? 1 : 0;
}
