/* SPDX-License-Identifier: MIT */
/* Host tests for src/common/rb_panel.h (2.0.1 EDID panel-size fix).
 *
 * The EDID base block is the only input. These tests pin the accept case
 * (a 30x19 cm BOE sample kept here, not in the kext), a synthetic base block,
 * and every refusal path - including that a refusal does not touch the
 * output (2rg).
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "rb_panel.h"

/* Panel sample with bytes 21/22 = 0x1e/0x13 (30x19 cm) and a valid base
 * checksum; includes an extension block so the test exercises the
 * "ignore everything past byte 127" rule. Kept in the hosttest only - the
 * kext has no hardcoded EDID. */
static const uint8_t kSampleEDID[256] = {
    0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x09, 0xe5, 0xf2, 0x0a,
    0x00, 0x00, 0x00, 0x00, 0x20, 0x1f, 0x01, 0x04, 0xa5, 0x1e, 0x13, 0x78,
    0x03, 0xee, 0x96, 0xa3, 0x54, 0x4c, 0x99, 0x26, 0x0f, 0x4e, 0x51, 0x00,
    0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x60, 0xd2, 0x00, 0xa0, 0xa0, 0x40,
    0x32, 0x60, 0x30, 0x20, 0x35, 0x00, 0x2e, 0xbd, 0x10, 0x00, 0x00, 0x18,
    0xc8, 0x9d, 0x00, 0xa0, 0xa0, 0x40, 0x32, 0x60, 0x30, 0x20, 0x35, 0x00,
    0x2e, 0xbd, 0x10, 0x00, 0x00, 0x18, 0x00, 0x00, 0x00, 0xfd, 0x00, 0x30,
    0x78, 0xc6, 0xc6, 0x36, 0x01, 0x0a, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x00, 0x00, 0x00, 0xfe, 0x00, 0x4e, 0x45, 0x31, 0x34, 0x30, 0x51, 0x44,
    0x4d, 0x2d, 0x4e, 0x58, 0x32, 0x20, 0x01, 0xf8, 0x70, 0x13, 0x79, 0x00,
    0x00, 0x03, 0x01, 0x14, 0x30, 0x69, 0x00, 0x05, 0xff, 0x09, 0x9f, 0x00,
    0x2f, 0x00, 0x1f, 0x00, 0x3f, 0x06, 0x31, 0x00, 0x02, 0x00, 0x04, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x4d, 0x90,
};

static int fails;
#define ck(c, msg) do { if (!(c)) { printf("FAIL panel: %s\n", (msg)); fails++; } } while (0)

/* A synthetic base block: valid header, size fields as asked, correct
 * checksum. Everything else is zero, which is what makes it "synthetic". */
static void make_base(uint8_t *buf, uint8_t width_cm, uint8_t height_cm)
{
    unsigned sum = 0;
    unsigned i;

    memset(buf, 0, RB_PANEL_BASE_LEN);
    buf[0] = 0x00;
    for (i = 1; i <= 6; i++) {
        buf[i] = 0xff;
    }
    buf[7] = 0x00;
    buf[21] = width_cm;
    buf[22] = height_cm;
    for (i = 0; i < 127; i++) {
        sum += buf[i];
    }
    buf[127] = (uint8_t)(0u - (sum & 0xffu));
}

int panel_tests(void);
int panel_tests(void)
{
    static const struct rb_panel_size untouched = { 0xaaaa, 0xbbbb };
    struct rb_panel_size out;
    uint8_t edid[256];

    fails = 0;

    /* 1. Full 30x19 cm panel sample (base + extension). */
    out = untouched;
    ck(rb_panel_size_from_edid(kSampleEDID, sizeof(kSampleEDID), &out) ==
       RB_PANEL_OK, "the 30x19 cm sample EDID is accepted");
    ck(out.width_mm == 300 && out.height_mm == 190,
       "the sample EDID is 300x190 mm, from its own bytes");

    /* 2. Minimal synthetic base block. */
    make_base(edid, 0x1e, 0x13);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) == RB_PANEL_OK,
       "a synthetic 0x1e/0x13 base block is accepted");
    ck(out.width_mm == 300 && out.height_mm == 190,
       "0x1e/0x13 converts to 300x190 mm");

    /* 8. Base-only 128 B EDID passes (extension blocks are ignored). */
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) == RB_PANEL_OK &&
       out.width_mm == 300 && out.height_mm == 190,
       "128-byte base-only EDID is accepted");
    /* trailing garbage past byte 127 must not matter */
    memcpy(edid + RB_PANEL_BASE_LEN, kSampleEDID + RB_PANEL_BASE_LEN,
           RB_PANEL_BASE_LEN);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, sizeof(edid), &out) == RB_PANEL_OK &&
       out.width_mm == 300 && out.height_mm == 190,
       "bytes past the base block are ignored");

    /* 3. Short length / NULL / zero length. */
    make_base(edid, 0x1e, 0x13);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN - 1, &out) ==
       RB_PANEL_E_ARGS, "127 bytes is E_ARGS");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "a short block leaves the output untouched");
    out = untouched;
    ck(rb_panel_size_from_edid(edid, 0, &out) == RB_PANEL_E_ARGS,
       "zero length is E_ARGS");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "zero length leaves the output untouched");
    out = untouched;
    ck(rb_panel_size_from_edid(NULL, RB_PANEL_BASE_LEN, &out) ==
       RB_PANEL_E_ARGS, "NULL EDID is E_ARGS");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "NULL EDID leaves the output untouched");
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, NULL) ==
       RB_PANEL_E_ARGS, "NULL out is E_ARGS");

    /* 4. Bad header. */
    make_base(edid, 0x1e, 0x13);
    edid[0] = 0x12;
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) ==
       RB_PANEL_E_HEADER, "a wrong header is E_HEADER");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "E_HEADER leaves the output untouched");

    /* 5. Bad checksum. */
    make_base(edid, 0x1e, 0x13);
    edid[127] ^= 0x01;
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) ==
       RB_PANEL_E_CHECKSUM, "a wrong base checksum is E_CHECKSUM");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "E_CHECKSUM leaves the output untouched");

    /* 6. Zero / undefined / range values. */
    make_base(edid, 0x00, 0x00);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) ==
       RB_PANEL_E_ZERO, "0x00/0x00 is E_ZERO");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "E_ZERO leaves the output untouched");
    make_base(edid, 0x00, 0x13);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) ==
       RB_PANEL_E_ZERO, "one zero byte is E_ZERO");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "E_ZERO leaves the output untouched");

    make_base(edid, 0xff, 0xff);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) ==
       RB_PANEL_E_RANGE, "0xff/0xff is E_RANGE");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "E_RANGE leaves the output untouched");
    make_base(edid, 0xff, 0x13);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) ==
       RB_PANEL_E_RANGE, "a single 0xff byte is E_RANGE");
    ck(memcmp(&out, &untouched, sizeof(out)) == 0,
       "E_RANGE leaves the output untouched");

    /* 0x01/0x01 -> 10x10 mm: the inclusive minimum boundary is accepted;
     * 0xfe/0xfe -> 2540x2540 mm is the largest byte-encoded size. */
    make_base(edid, 0x01, 0x01);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) == RB_PANEL_OK,
       "0x01/0x01 is the inclusive minimum and accepted");
    ck(out.width_mm == 10 && out.height_mm == 10,
       "0x01/0x01 converts to 10x10 mm");
    make_base(edid, 0xfe, 0xfe);
    out = untouched;
    ck(rb_panel_size_from_edid(edid, RB_PANEL_BASE_LEN, &out) == RB_PANEL_OK,
       "0xfe/0xfe is below the maximum and accepted");
    ck(out.width_mm == 2540 && out.height_mm == 2540,
       "0xfe/0xfe converts to 2540x2540 mm");

    /* 7. Diagnostic code mapping, including the no-EDID refusal code. */
    ck(rb_panel_err_code(RB_PANEL_OK) == 0 &&
       rb_panel_err_code(RB_PANEL_E_ARGS) == 1 &&
       rb_panel_err_code(RB_PANEL_E_HEADER) == 2 &&
       rb_panel_err_code(RB_PANEL_E_CHECKSUM) == 3 &&
       rb_panel_err_code(RB_PANEL_E_ZERO) == 4 &&
       rb_panel_err_code(RB_PANEL_E_RANGE) == 5 &&
       rb_panel_err_code(RB_PANEL_E_NO_EDID) == 6,
       "rb_panel_err_code preserves every enum value");
    ck(rb_panel_err_code(-1) == RB_PANEL_E_ARGS &&
       rb_panel_err_code(99) == RB_PANEL_E_ARGS,
       "unknown error codes map to E_ARGS");
    ck(rb_panel_checksum_ok(kSampleEDID), "checksum_ok accepts the sample");
    ck(!rb_panel_checksum_ok(NULL), "checksum_ok rejects NULL");

    if (fails == 0) {
        printf("panel: ok\n");
    }
    return fails;
}
