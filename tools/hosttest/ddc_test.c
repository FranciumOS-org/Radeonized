/* SPDX-License-Identifier: MIT */
/* Host test for src/common/rb_ddc.h (Issue #13 / 3iss-d). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "rb_ddc.h"

static void fix_sum(uint8_t *blk)
{
    uint32_t s = 0u;
    for (unsigned i = 0; i < 127u; i++) { s += blk[i]; }
    blk[127] = (uint8_t)((256u - (s & 0xffu)) & 0xffu);
}

static void make_base(uint8_t *blk, uint8_t ext_count, uint8_t w_cm, uint8_t h_cm)
{
    static const uint8_t hdr[8] = {
        0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00
    };
    memset(blk, 0, RB_DDC_BLOCK_LEN);
    memcpy(blk, hdr, 8);
    blk[21] = w_cm;
    blk[22] = h_cm;
    blk[0x7e] = ext_count;
    fix_sum(blk);
}

static void make_ext(uint8_t *blk, uint8_t tag)
{
    memset(blk, 0, RB_DDC_BLOCK_LEN);
    blk[0] = tag;
    blk[1] = 0x03;
    fix_sum(blk);
}

int ddc_tests(void)
{
    int bad = 0;
    uint8_t buf[RB_DDC_MAX_BYTES];
    uint32_t blocks = 99u, why = 99u, off = 99u, w = 99u, h = 99u;

    /* D1: NULL / empty blob refused with NO_DATA */
    if (rb_ddc_validate_blob(NULL, 128u, &blocks, &why) != 0 ||
        blocks != 0u || why != RB_DDC_WHY_NO_DATA) {
        printf("FAIL ddc: NULL blob accepted\n"); bad++;
    }
    if (rb_ddc_validate_blob(buf, 0u, &blocks, &why) != 0 ||
        blocks != 0u || why != RB_DDC_WHY_NO_DATA) {
        printf("FAIL ddc: zero-length blob accepted\n"); bad++;
    }

    /* D2: non-multiple of 128 and > RB_DDC_MAX_BYTES refused with BAD_LEN */
    make_base(buf, 0u, 30u, 19u);
    if (rb_ddc_validate_blob(buf, 127u, &blocks, &why) != 0 ||
        blocks != 0u || why != RB_DDC_WHY_BAD_LEN) {
        printf("FAIL ddc: 127-byte blob accepted\n"); bad++;
    }
    if (rb_ddc_validate_blob(buf, RB_DDC_MAX_BYTES + 128u, &blocks, &why) != 0 ||
        blocks != 0u || why != RB_DDC_WHY_BAD_LEN) {
        printf("FAIL ddc: oversized blob accepted\n"); bad++;
    }

    /* D3: bad header refused with BAD_HDR */
    make_base(buf, 0u, 30u, 19u);
    buf[0] = 0x02; /* extension tag where base header must be */
    fix_sum(buf);
    if (rb_ddc_validate_blob(buf, 128u, &blocks, &why) != 0 ||
        blocks != 0u || why != RB_DDC_WHY_BAD_HDR) {
        printf("FAIL ddc: bad header accepted\n"); bad++;
    }

    /* D4: bad base checksum refused with BAD_SUM */
    make_base(buf, 0u, 30u, 19u);
    buf[127] ^= 0x01;
    if (rb_ddc_validate_blob(buf, 128u, &blocks, &why) != 0 ||
        blocks != 0u || why != RB_DDC_WHY_BAD_SUM) {
        printf("FAIL ddc: bad base checksum accepted\n"); bad++;
    }

    /* Valid 1-block base EDID */
    make_base(buf, 0u, 30u, 19u);
    if (rb_ddc_validate_blob(buf, 128u, &blocks, &why) != 1 ||
        blocks != 1u || why != RB_DDC_WHY_OK) {
        printf("FAIL ddc: valid 128 B base EDID refused\n"); bad++;
    }

    /* D5: trailing block beyond declared ext_count=0 is trimmed, not served */
    make_base(buf, 0u, 30u, 19u);
    memset(buf + 128u, 0x55, 128u); /* bogus trailing data */
    if (rb_ddc_validate_blob(buf, 256u, &blocks, &why) != 1 ||
        blocks != 1u || why != RB_DDC_WHY_OK) {
        printf("FAIL ddc: ext_count=0 did not cap block count at 1\n"); bad++;
    }

    /* Valid 2-block (base + CEA ext) EDID */
    make_base(buf, 1u, 30u, 19u);
    make_ext(buf + 128u, 0x02);
    if (rb_ddc_validate_blob(buf, 256u, &blocks, &why) != 1 ||
        blocks != 2u || why != RB_DDC_WHY_OK) {
        printf("FAIL ddc: valid 256 B EDID refused\n"); bad++;
    }

    /* D6: bad extension checksum refuses the blob */
    buf[255] ^= 0x80;
    if (rb_ddc_validate_blob(buf, 256u, &blocks, &why) != 0 ||
        blocks != 0u || why != RB_DDC_WHY_BAD_SUM) {
        printf("FAIL ddc: corrupt extension block accepted\n"); bad++;
    }

    /* Valid 4-block EDID (max) */
    make_base(buf, 5u, 34u, 19u); /* declares 5 exts, clamped to 4 total */
    make_ext(buf + 128u, 0x02);
    make_ext(buf + 256u, 0x70);
    make_ext(buf + 384u, 0x02);
    if (rb_ddc_validate_blob(buf, 512u, &blocks, &why) != 1 ||
        blocks != 4u || why != RB_DDC_WHY_OK) {
        printf("FAIL ddc: valid 512 B EDID refused (blocks=%u why=%u)\n",
               blocks, why);
        bad++;
    }

    /* D7 / D8: AUX extension count cap */
    if (rb_ddc_aux_ext_count(NULL, 128u) != 0u ||
        rb_ddc_aux_ext_count(buf, 64u) != 0u) {
        printf("FAIL ddc: aux_ext_count did not refuse NULL/short\n"); bad++;
    }
    make_base(buf, 0u, 30u, 19u);
    if (rb_ddc_aux_ext_count(buf, 128u) != 0u) {
        printf("FAIL ddc: aux_ext_count != 0 for ext=0\n"); bad++;
    }
    make_base(buf, 1u, 30u, 19u);
    if (rb_ddc_aux_ext_count(buf, 128u) != 1u) {
        printf("FAIL ddc: aux_ext_count != 1 for ext=1\n"); bad++;
    }
    make_base(buf, 3u, 30u, 19u);
    if (rb_ddc_aux_ext_count(buf, 128u) != 1u) {
        printf("FAIL ddc: aux_ext_count did not cap ext=3 to 1\n"); bad++;
    }

    /* D9 / D10: 1-based block offset dispatch (Issue #13's 0-based trap) */
    if (rb_ddc_block_offset(0u, 2u, &off) != 0) {
        printf("FAIL ddc: 0-based blockNumber=0 accepted\n"); bad++;
    }
    if (rb_ddc_block_offset(1u, 0u, &off) != 0 ||
        rb_ddc_block_offset(1u, RB_DDC_MAX_BLOCKS + 1u, &off) != 0) {
        printf("FAIL ddc: invalid blockCount accepted\n"); bad++;
    }
    if (rb_ddc_block_offset(3u, 2u, &off) != 0) {
        printf("FAIL ddc: out-of-range blockNumber=3 accepted for count=2\n"); bad++;
    }
    if (rb_ddc_block_offset(1u, 2u, &off) != 1 || off != 0u) {
        printf("FAIL ddc: blockNumber=1 did not map to offset 0\n"); bad++;
    }
    if (rb_ddc_block_offset(2u, 2u, &off) != 1 || off != 128u) {
        printf("FAIL ddc: blockNumber=2 did not map to offset 128\n"); bad++;
    }

    /* D11 / D12: physical dimensions from EDID bytes 21-22 */
    if (rb_ddc_phys_cm(NULL, 128u, &w, &h) != 0 ||
        rb_ddc_phys_cm(buf, 64u, &w, &h) != 0) {
        printf("FAIL ddc: phys_cm did not refuse NULL/short\n"); bad++;
    }
    make_base(buf, 1u, 0x1eu, 0x13u); /* 30 x 19 cm, BOE NE140QDM-NX2 (#13) */
    if (rb_ddc_phys_cm(buf, 128u, &w, &h) != 1 || w != 30u || h != 19u) {
        printf("FAIL ddc: phys_cm wrong for 30x19 (%u x %u)\n", w, h); bad++;
    }
    make_base(buf, 0u, 0u, 19u);
    if (rb_ddc_phys_cm(buf, 128u, &w, &h) != 0 || w != 0u || h != 0u) {
        printf("FAIL ddc: phys_cm accepted zero width\n"); bad++;
    }
    make_base(buf, 0u, 30u, 0u);
    if (rb_ddc_phys_cm(buf, 128u, &w, &h) != 0 || w != 0u || h != 0u) {
        printf("FAIL ddc: phys_cm accepted zero height\n"); bad++;
    }

    return bad;
}
