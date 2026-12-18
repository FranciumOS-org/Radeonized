/* 3bnd-bg: -rbgpudal mode-validation log (src/common/rb_modelog.h).
 *
 * Checks the pure record logic only. The routes, the pointer checks and the arm
 * guard live in the plugin and are checked by the build and the kmutil step
 * (journal 3bnd-bg). The one guard here is the entry-prologue check; its break-it
 * run is in the journal (rule 48).
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#include "../../src/common/rb_modelog.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL modelog: %s\n", what); fails++; }
}

int modelog_tests(void);

/* A 720x576 timing as the getters would see it (50 Hz, 27 MHz pixel clock,
 * H total 864, V total 625): the test writes the offsets the header names. */
static void fill_timing_720x576(uint8_t b[RB_MODELOG_TIMING_BYTES]) {
    uint32_t i;
    for (i = 0u; i < RB_MODELOG_TIMING_BYTES; i++) b[i] = 0u;   /* clean dwords: reads are whole dwords */
    b[RB_MODELOG_T_HACT + 0] = 720u & 0xffu;  b[RB_MODELOG_T_HACT + 1] = 720u >> 8;
    b[RB_MODELOG_T_VACT + 0] = 576u & 0xffu;  b[RB_MODELOG_T_VACT + 1] = 576u >> 8;
    b[RB_MODELOG_T_HACT_ALT + 0] = 720u & 0xffu; b[RB_MODELOG_T_HACT_ALT + 1] = 720u >> 8;
    b[RB_MODELOG_T_HBLK + 0] = 144u;
    b[RB_MODELOG_T_VACT_ALT + 0] = 576u & 0xffu; b[RB_MODELOG_T_VACT_ALT + 1] = 576u >> 8;
    b[RB_MODELOG_T_VBLK + 0] = 49u;
    /* pixel clock, u64 little-endian: 27000000 = 0x019bfcc0 */
    b[RB_MODELOG_T_PCLK + 0] = 0xc0u; b[RB_MODELOG_T_PCLK + 1] = 0xfcu;
    b[RB_MODELOG_T_PCLK + 2] = 0x9bu; b[RB_MODELOG_T_PCLK + 3] = 0x01u;
    b[RB_MODELOG_T_PCLK + 4] = 0u;    b[RB_MODELOG_T_PCLK + 5] = 0u;
    b[RB_MODELOG_T_PCLK + 6] = 0u;    b[RB_MODELOG_T_PCLK + 7] = 0u;
}

static uint32_t dw_at(const uint32_t *w, uint32_t byte_off) {
    return w[byte_off / 4u];
}

int modelog_tests(void) {
    rb_modelog_t *st = (rb_modelog_t *)calloc(1, sizeof(rb_modelog_t));
    uint32_t *blob = (uint32_t *)calloc(RB_MODELOG_BLOB_DW, sizeof(uint32_t));
    uint8_t tb[RB_MODELOG_TIMING_BYTES];
    uint32_t raw[RB_MODELOG_RAW_DW];
    uint32_t info[RB_MODELOG_INFO_DW] = { 0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u };
    uint32_t i;
    uint32_t w[RB_MODELOG_REC_DW];
    const uint8_t prolog_dt[6]  = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    const uint8_t prolog_pop[6] = { 0x4d, 0x85, 0xc0, 0x0f, 0x84, 0xa6 };

    if (!st || !blob) { printf("FAIL modelog: allocation\n"); fails++; return 1; }

    /* ---- sizes: the numbers the decoder and the plugin both rely on ---------- */
    ck(RB_MODELOG_RAW_DW == 22u, "raw is 22 dwords (0x58 bytes)");
    ck(RB_MODELOG_INFO_DW == 6u, "info is 6 dwords (0x18 bytes)");
    ck(RB_MODELOG_REC_DW == 35u, "record is 35 dwords");
    ck(RB_MODELOG_BLOB_DW == 12u + 256u * 35u, "blob is header + 256 records");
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

    /* ---- bytes to dwords, little-endian -------------------------------------- */
    fill_timing_720x576(tb);
    rb_modelog_bytes_to_dw(tb, RB_MODELOG_TIMING_BYTES, raw);
    ck(dw_at(raw, RB_MODELOG_T_HACT) == 720u, "H active reads 720 at +0x18");
    ck(dw_at(raw, RB_MODELOG_T_VACT) == 576u, "V active reads 576 at +0x1c");
    ck(dw_at(raw, RB_MODELOG_T_HACT_ALT) == 720u, "alt H active reads 720 at +0x40");
    ck(dw_at(raw, RB_MODELOG_T_VACT_ALT) == 576u, "alt V active reads 576 at +0x50");
    ck(dw_at(raw, RB_MODELOG_T_HBLK) == 144u, "H blank reads 144 at +0x44");
    ck(dw_at(raw, RB_MODELOG_T_VBLK) == 49u, "V blank reads 49 at +0x54");
    ck(raw[RB_MODELOG_T_PCLK / 4u] == 27000000u, "pixel clock low dword is 27000000 at +0x28");
    ck(raw[RB_MODELOG_T_PCLK / 4u + 1u] == 0u, "pixel clock high dword is 0");
    ck(dw_at(raw, RB_MODELOG_T_HACT) + dw_at(raw, RB_MODELOG_T_HBLK) == 864u,
       "H total from the offsets is 864");
    ck(dw_at(raw, RB_MODELOG_T_VACT_ALT) + dw_at(raw, RB_MODELOG_T_VBLK) == 625u,
       "V total from the offsets is 625");
    ck(27000000u / (864u * 625u) == 50u, "720x576 at 27 MHz is 50 Hz");
    ck(RB_MODELOG_T_HACT == 0x18u && RB_MODELOG_T_VACT == 0x1cu && RB_MODELOG_T_PCLK == 0x28u,
       "named offsets match the getters (0x18, 0x1c, 0x28)");

    /* ---- meta packing -------------------------------------------------------- */
    ck(rb_modelog_meta(RB_MODELOG_KIND_NTB, 1u, RB_MODELOG_F_RAW | RB_MODELOG_F_FB)
           == (2u | (1u << 8) | ((1u | 4u) << 16)), "meta packs kind, fb and flags");

    /* ---- first window fills in order, then the ring ------------------------- */
    for (i = 0u; i < RB_MODELOG_FIRST_CAP; i++) {
        ck(rb_modelog_offer(st, RB_MODELOG_KIND_DT, 1u, RB_MODELOG_F_RAW, 0xE00002C7u,
                            i, i, 0u, 0u, raw, 0) == 1, "offer returns 1 (publish request)");
    }
    ck(st->first_n == RB_MODELOG_FIRST_CAP, "first window full");
    ck(st->last_n == 0u && st->dropped == 0u, "ring untouched while first window fills");
    ck(st->first[0].seq == 1u && st->first[127].seq == 128u, "first window seq is 1-based, in order");
    ck(st->first[5].arg_lo == 5u, "first window keeps the argument");
    ck(st->first[3].raw[RB_MODELOG_T_HACT / 4u] == 720u, "first window keeps the raw timing bytes");

    for (i = 0u; i < RB_MODELOG_LAST_CAP; i++)
        rb_modelog_offer(st, RB_MODELOG_KIND_ATI, RB_MODELOG_FB_NONE, 0u, 0u, 500u + i,
                         0u, 0u, 0u, 0, info);
    ck(st->last_n == RB_MODELOG_LAST_CAP && st->dropped == 0u, "ring full, nothing dropped yet");
    ck(st->last_head == 0u, "ring head wrapped to slot 0");
    ck(st->last[0].seq == 129u && st->last[127].seq == 256u, "ring keeps seq in slot order");
    ck(st->last[0].info[2] == 0x33u, "ATI record keeps its info bytes");
    ck(st->last[0].raw[0] == 0u, "a record offered with raw NULL is zero-filled");

    for (i = 0u; i < 5u; i++)
        rb_modelog_offer(st, RB_MODELOG_KIND_SM, 2u, 0u, 1u, 900u + i, 2u, 0u, 0u, raw, 0);
    ck(st->dropped == 5u, "five overwrites are counted as dropped");
    ck(st->last_head == 5u, "ring head is at slot 5 after five more offers");
    ck(st->total == 128u + 128u + 5u, "total counts every offer");
    ck(st->kind_n[RB_MODELOG_KIND_DT] == 128u, "DT count is 128");
    ck(st->kind_n[RB_MODELOG_KIND_ATI] == 128u, "ATI count is 128");
    ck(st->kind_n[RB_MODELOG_KIND_SM] == 5u, "SM count is 5");
    ck(st->kind_n[RB_MODELOG_KIND_NTB] == 0u, "NTB count is 0 (never offered)");
    ck(rb_modelog_offer(0, RB_MODELOG_KIND_DT, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0, 0) == 0,
       "NULL state is refused");
    ck(rb_modelog_offer(st, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0, 0) == 0, "kind 0 is refused");
    ck(rb_modelog_offer(st, RB_MODELOG_KINDS, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0, 0) == 0,
       "kind past the table is refused");
    ck(st->total == 128u + 128u + 5u, "refused offers do not count");

    /* ---- pack: header and one record -------------------------------------- */
    rb_modelog_pack(st, blob);
    ck(blob[0] == RB_MODELOG_VER, "header version");
    ck(blob[1] == st->total, "header total");
    ck(blob[2] == RB_MODELOG_FIRST_CAP && blob[3] == RB_MODELOG_LAST_CAP, "header caps");
    ck(blob[4] == 5u && blob[5] == 5u, "header last_head and dropped");
    ck(blob[8] == 128u && blob[10] == 128u && blob[11] == 5u, "header per-kind counts");
    rb_modelog_pack_rec(&st->first[0], w);
    ck(w[0] == st->first[0].meta && w[2] == 0xE00002C7u, "record packs meta and ret");
    ck(w[RB_MODELOG_REC_HDR_DW + RB_MODELOG_T_HACT / 4u] == 720u, "record packs raw at dword 7");
    ck(blob[12 + 0 * RB_MODELOG_REC_DW + 1] == 1u, "first record seq in the blob");
    ck(blob[12 + RB_MODELOG_FIRST_CAP * RB_MODELOG_REC_DW + 1] == st->last[0].seq,
       "ring slot 0 starts after the first window");

    /* ---- info dwords survive the ring in order -------------------------------- */
    ck(st->last[5].info[0] == 0x11u && st->last[5].info[5] == 0x66u,
       "info dwords kept in order (ATI slot 5)");

    free(blob);
    free(st);
    if (!fails)
        printf("modelog: 720x576 field offsets, the entry prologue guard, ring and pack: passed\n");
    return fails ? 1 : 0;
}
