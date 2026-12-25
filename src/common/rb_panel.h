/* SPDX-License-Identifier: MIT */
/* rb_panel.h - the panel's physical size, read from its own EDID base block.
 *
 * `getInformationForDisplayMode()` leaves `imageWidth`/`imageHeight` zero, so
 * `CGDisplayScreenSize()` falls back to 903x564 mm (about 42"). The size is
 * not a constant of this board - 300x190 is what THIS panel's EDID says - so
 * the helper computes it from the bytes the panel reports, and a boot whose
 * EDID says something else publishes that instead.
 *
 * Freestanding and pure: no IOKit, no allocation, no I/O. Only the 128-byte
 * base block is read; the extension block and the detailed timing descriptors
 * are not needed for the size fields and are deliberately ignored.
 *
 * Failure leaves `*out` untouched (2rg): the caller keeps its "unknown" value
 * rather than publishing a guess, and the diagnostic code says why.
 */
#ifndef RB_PANEL_H
#define RB_PANEL_H

#include <stddef.h>
#include <stdint.h>

struct rb_panel_size {
    uint16_t width_mm;
    uint16_t height_mm;
};

/* Error codes 0..5 keep their original meanings; 6 is the caller-side
 * refusal for "no validated EDID is cached at all", so `RBFBPanelSizeWhy`
 * never reports 0 (success) when no size was computed. */
enum rb_panel_err {
    RB_PANEL_OK = 0,
    RB_PANEL_E_ARGS = 1,     /* NULL / length below one base block        */
    RB_PANEL_E_HEADER = 2,   /* 00 ff ff ff ff ff ff 00 does not hold     */
    RB_PANEL_E_CHECKSUM = 3, /* the 128 base bytes do not sum to 0 mod 256 */
    RB_PANEL_E_ZERO = 4,     /* byte 21 or 22 is zero (size undefined)    */
    RB_PANEL_E_RANGE = 5,    /* outside 10..3000 mm, or the 0xff sentinel */
    RB_PANEL_E_NO_EDID = 6   /* no validated EDID cached; nothing to read */
};

/* The EDID base block's size fields are in centimetres; the IOFramebuffer
 * `imageWidth`/`imageHeight` fields are millimetres. */
#define RB_PANEL_BASE_LEN 128u
#define RB_PANEL_MIN_MM 10u
#define RB_PANEL_MAX_MM 3000u

#define RB_PANEL_UNDEFINED_CM 0xffu

/* 1 if the 128-byte base block's checksum is correct. */
static inline int rb_panel_checksum_ok(const uint8_t *edid)
{
    unsigned sum = 0;
    unsigned i;

    if (!edid) {
        return 0;
    }
    for (i = 0; i < RB_PANEL_BASE_LEN; i++) {
        sum += edid[i];
    }
    return (sum & 0xffu) == 0;
}

/* Reads the physical size from the EDID base block.
 *
 * Returns an `enum rb_panel_err` code. On any failure `*out` is not written. */
static inline int rb_panel_size_from_edid(const uint8_t *edid, size_t len,
                                          struct rb_panel_size *out)
{
    static const uint8_t header[8] = {
        0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00
    };
    uint32_t width_mm;
    uint32_t height_mm;
    unsigned i;

    if (!edid || !out || len < RB_PANEL_BASE_LEN) {
        return RB_PANEL_E_ARGS;
    }
    for (i = 0; i < sizeof(header); i++) {
        if (edid[i] != header[i]) {
            return RB_PANEL_E_HEADER;
        }
    }
    if (!rb_panel_checksum_ok(edid)) {
        return RB_PANEL_E_CHECKSUM;
    }
    if (edid[21] == 0 || edid[22] == 0) {
        return RB_PANEL_E_ZERO;
    }
    /* 0xff is EDID's "undefined" value. It is not a 255 cm panel; refusing it
     * is the same policy as refusing zero - no guessing a default. */
    if (edid[21] == RB_PANEL_UNDEFINED_CM ||
        edid[22] == RB_PANEL_UNDEFINED_CM) {
        return RB_PANEL_E_RANGE;
    }
    width_mm = (uint32_t)edid[21] * 10u;
    height_mm = (uint32_t)edid[22] * 10u;
    if (width_mm < RB_PANEL_MIN_MM || width_mm > RB_PANEL_MAX_MM ||
        height_mm < RB_PANEL_MIN_MM || height_mm > RB_PANEL_MAX_MM) {
        return RB_PANEL_E_RANGE;
    }
    out->width_mm = (uint16_t)width_mm;
    out->height_mm = (uint16_t)height_mm;
    return RB_PANEL_OK;
}

/* The helper returns an int so a future caller can add codes without breaking
 * the enum's size; the framebuffer publishes a uint32_t diagnostic. */
static inline uint32_t rb_panel_err_code(int rc)
{
    if (rc < RB_PANEL_OK || rc > RB_PANEL_E_NO_EDID) {
        return (uint32_t)RB_PANEL_E_ARGS;
    }
    return (uint32_t)rc;
}

#endif /* RB_PANEL_H */
