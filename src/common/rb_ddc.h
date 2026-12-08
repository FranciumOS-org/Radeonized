/* SPDX-License-Identifier: MIT */
/* rb_ddc.h - pure DDC/EDID validation and 1-based block dispatch for the
 * internal panel (Issue #13 / 3iss-d).
 *
 * Freestanding C: no kernel headers, no I/O, no allocation. The hosttest
 * decides every validation, boundary and block-indexing rule here.
 *
 * WHY THIS EXISTS. RBAMDFramebuffer previously declined
 * `kConnectionSupportsHLDDCSense` and implemented neither `hasDDCConnect` nor
 * `getDDCBlock`, so macOS identified every internal panel as fallback vendor
 * `"unkn"` (0x756E6B6E) / product 0 with no `IODisplayEDID`.
 *
 * Issue #13 verified the IOFramebuffer DDC delivery chain on hardware
 * (RBFBDDCConnectCalls = 1, RBFBDDCBlockCalls = 2, RBFBDDCLastBlock = 2,
 * DisplayVendorID/DisplayProductID/IODisplayEDID populated) and noted the
 * upstream rule: mechanism MUST be separated from panel data. No panel's EDID
 * is hardcoded here; bytes come either from an IORegistry property
 * (`RBFBEDID` / `IODisplayEDID` on the GPU provider) or from a runtime
 * I2C-over-AUX read of the internal eDP panel on HPD 0. If neither supplies a
 * valid EDID, DDC stays declined and the existing `unkn` behaviour stands.
 *
 * ONE-BASED BLOCK NUMBERS. `IOFramebuffer.h:945` specifies `blockNumber`
 * "ranging from one to the number of blocks returned by the display":
 *   blockNumber == 1 -> bytes [0..127]   (base block, 00 FF..00 header + sum)
 *   blockNumber == 2 -> bytes [128..255] (first extension block, checksum)
 * A 0-based dispatch hands the extension block to block 1; macOS rejects it
 * for lacking the base header and falls back to `unkn`/0.
 */
#ifndef RB_DDC_H
#define RB_DDC_H

#include <stdint.h>
#include "rb_dpcd.h"

#define RB_DDC_BLOCK_LEN       128u
#define RB_DDC_MAX_BLOCKS      4u     /* up to 512 B via property injection */
#define RB_DDC_MAX_AUX_BLOCKS  2u     /* base + 1 ext (256 B) via 1-byte I2C off */
#define RB_DDC_MAX_BYTES       (RB_DDC_BLOCK_LEN * RB_DDC_MAX_BLOCKS)

/* Source that populated the cached EDID (rule 14: codes, not bools). */
#define RB_DDC_SRC_NONE   0u   /* no valid EDID available; DDC declined      */
#define RB_DDC_SRC_PROP   1u   /* OSData property on provider IOPCIDevice    */
#define RB_DDC_SRC_AUX    2u   /* live I2C-over-AUX0 read from internal eDP  */

/* Refusal / outcome codes for ddcSetup() (rule 14). */
#define RB_DDC_WHY_OK        0u  /* valid EDID cached and DDC armed          */
#define RB_DDC_WHY_DISARMED  1u  /* -rbgpufbedid not present                 */
#define RB_DDC_WHY_NO_DATA   2u  /* no property and AUX not attempted        */
#define RB_DDC_WHY_BAD_LEN   3u  /* blob not a non-zero multiple of 128 B    */
#define RB_DDC_WHY_BAD_HDR   4u  /* base block missing 00 FF..00 header      */
#define RB_DDC_WHY_BAD_SUM   5u  /* base or extension block checksum failed  */
#define RB_DDC_WHY_NO_HW     6u  /* BAR5 / HPD not mapped                    */
#define RB_DDC_WHY_NO_AUX    7u  /* no enabled AUX engine mapped to HPD 0    */
#define RB_DDC_WHY_AUX_FAIL  8u  /* I2C-over-AUX base block read failed      */
#define RB_DDC_WHY_EXT_TRUNC 9u  /* base block OK, an ext block failed/bad   */

/* Validate an EDID blob of `len` bytes (from property injection or assembled
 * blocks). Checks:
 *   1. non-NULL, non-zero multiple of 128 bytes, <= RB_DDC_MAX_BYTES;
 *   2. block 0 has the 8-byte EDID 1.x header (00 FF FF FF FF FF FF 00);
 *   3. block 0 passes the 128-byte modulo-256 checksum;
 *   4. every present extension block (up to min(nBlocks - 1, block0[0x7E]))
 *      passes the 128-byte modulo-256 checksum.
 *
 * Returns 1 if valid (writing accepted block count to `*blocksOut` and
 * RB_DDC_WHY_OK to `*whyOut`), or 0 on refusal (writing 0 to `*blocksOut` and
 * the specific RB_DDC_WHY_* code to `*whyOut`).
 */
static inline int rb_ddc_validate_blob(const uint8_t *buf, uint32_t len,
                                       uint32_t *blocksOut, uint32_t *whyOut)
{
    uint32_t nBlocks, wantBlocks, i;

    if (blocksOut) { *blocksOut = 0u; }
    if (whyOut)    { *whyOut = RB_DDC_WHY_NO_DATA; }
    if (!buf || len == 0u) { return 0; }                                   /* D1 */
    if ((len % RB_DDC_BLOCK_LEN) != 0u || len > RB_DDC_MAX_BYTES) {        /* D2 */
        if (whyOut) { *whyOut = RB_DDC_WHY_BAD_LEN; }
        return 0;
    }
    if (!rb_edid_header_ok(buf, RB_DDC_BLOCK_LEN)) {                       /* D3 */
        if (whyOut) { *whyOut = RB_DDC_WHY_BAD_HDR; }
        return 0;
    }
    if (!rb_edid_checksum_ok(buf, RB_DDC_BLOCK_LEN)) {                     /* D4 */
        if (whyOut) { *whyOut = RB_DDC_WHY_BAD_SUM; }
        return 0;
    }

    nBlocks = len / RB_DDC_BLOCK_LEN;
    wantBlocks = 1u + (uint32_t)buf[0x7Eu];
    if (wantBlocks > RB_DDC_MAX_BLOCKS) { wantBlocks = RB_DDC_MAX_BLOCKS; }
    if (nBlocks > wantBlocks) { nBlocks = wantBlocks; }                    /* D5 */

    for (i = 1u; i < nBlocks; i++) {                                       /* D6 */
        if (!rb_edid_checksum_ok(buf + i * RB_DDC_BLOCK_LEN,
                                 RB_DDC_BLOCK_LEN)) {
            if (whyOut) { *whyOut = RB_DDC_WHY_BAD_SUM; }
            return 0;
        }
    }

    if (blocksOut) { *blocksOut = nBlocks; }
    if (whyOut)    { *whyOut = RB_DDC_WHY_OK; }
    return 1;
}

/* Number of extension blocks declared by a validated 128-byte base block,
 * capped for the 1-byte I2C-offset AUX reader (max 1 ext = block 1 at offset
 * 128, so total 256 bytes without needing an E-DDC segment pointer write). */
static inline uint32_t rb_ddc_aux_ext_count(const uint8_t *block0, uint32_t len)
{
    uint32_t ext;

    if (!block0 || len < RB_DDC_BLOCK_LEN) { return 0u; }                  /* D7 */
    ext = (uint32_t)block0[0x7Eu];
    if (ext > RB_DDC_MAX_AUX_BLOCKS - 1u) {                                /* D8 */
        ext = RB_DDC_MAX_AUX_BLOCKS - 1u;
    }
    return ext;
}

/* Convert IOFramebuffer's 1-based `blockNumber` into a byte offset inside the
 * cached EDID buffer. Refuses block 0 (the 0-based bug), blocks past
 * `blockCount`, or a count above RB_DDC_MAX_BLOCKS. */
static inline int rb_ddc_block_offset(uint32_t blockNumber,
                                      uint32_t blockCount,
                                      uint32_t *offOut)
{
    if (offOut) { *offOut = 0u; }
    if (blockCount == 0u || blockCount > RB_DDC_MAX_BLOCKS) { return 0; }  /* D9 */
    if (blockNumber == 0u || blockNumber > blockCount)      { return 0; }  /* D10 */
    if (offOut) { *offOut = (blockNumber - 1u) * RB_DDC_BLOCK_LEN; }
    return 1;
}

/* Extract physical active-image dimensions in centimetres from EDID bytes
 * 21 (horizontal) and 22 (vertical). Returns 1 if both are non-zero (standard
 * physical-size encoding; 0 in either byte means aspect-ratio or undefined). */
static inline int rb_ddc_phys_cm(const uint8_t *block0, uint32_t len,
                                 uint32_t *wCmOut, uint32_t *hCmOut)
{
    uint32_t w, h;

    if (wCmOut) { *wCmOut = 0u; }
    if (hCmOut) { *hCmOut = 0u; }
    if (!block0 || len < RB_DDC_BLOCK_LEN) { return 0; }                   /* D11 */
    w = (uint32_t)block0[21];
    h = (uint32_t)block0[22];
    if (w == 0u || h == 0u) { return 0; }                                  /* D12 */
    if (wCmOut) { *wCmOut = w; }
    if (hCmOut) { *hCmOut = h; }
    return 1;
}

#endif /* RB_DDC_H */
