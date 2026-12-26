/* 3bnd-gj: the DCN 3.1.2 hardware cursor, pure part.
 *
 * Sequence and encodings are upstream Linux v6.6 (MIT): hubp2_cursor_set_attributes,
 * hubp2_cursor_set_position, dpp3_set_cursor_attributes, dpp1_set_cursor_position,
 * and hw/hubp.h for the pitch and lines-per-chunk values. Offsets and masks are
 * dcn_3_1_2 (DMU segment 2, pipe 0 = the internal panel).
 *
 * Shared by the framebuffer kext and tools/hosttest. No state, no I/O. */
#ifndef RB_CURSOR_H
#define RB_CURSOR_H

#include <stdint.h>

/* Pipe 0 dword offsets inside DMU segment 2. */
#define RB_CUR_CONTROL      0x0678u
#define RB_CUR_ADDR         0x0679u
#define RB_CUR_ADDR_HI      0x067au
#define RB_CUR_SIZE         0x067bu
#define RB_CUR_POSITION     0x067cu
#define RB_CUR_HOT_SPOT     0x067du
#define RB_CUR_DST_OFFSET   0x067fu
#define RB_CUR_SETTINGS     0x065cu   /* HUBPREQ0_CURSOR_SETTINGS */
#define RB_CUR_TTU0         0x0630u   /* HUBPREQ0_DCN_CUR0_TTU_CNTL0 */
#define RB_CUR_TTU1         0x0631u
#define RB_CUR_CNVC         0x0cf1u   /* CNVC_CUR0_CURSOR0_CONTROL */

/* Pipe 1 (Apple's DAL programs it for the external display): read only. */
#define RB_CUR1_CONTROL     0x0754u
#define RB_CUR1_ADDR        0x0755u
#define RB_CUR1_ADDR_HI     0x0756u
#define RB_CUR1_SIZE        0x0757u
#define RB_CUR1_POSITION    0x0758u
#define RB_CUR1_HOT_SPOT    0x0759u
#define RB_CUR1_DST_OFFSET  0x075bu
#define RB_CUR1_SETTINGS    0x0738u
#define RB_CUR1_TTU0        0x070cu
#define RB_CUR1_TTU1        0x070du
#define RB_CUR1_CNVC        0x0e5cu

#define RB_CUR_MODE_UNPREMULT 3u      /* what convertCursorImage() produces */
#define RB_CUR_SETTINGS_VAL   0x300u  /* DST_Y_OFFSET 0, CHUNK_HDL_ADJUST 3 */
#define RB_CUR_MAX            256u

/* Video memory for the two image buffers. It is inside the accelerator's
 * permanent reservation [0, 10 MB) - only when the plugin has widened it
 * (rb_dmubrgn.h) - above the 1080p boot picture (ends 0x7E9000) and below the
 * DMCUB region (9 MB). Apple's own cursor slots are the twelve 256 KB at 0. */
#define RB_CUR_VRAM_MIN     0x00800000ull
#define RB_CUR_VRAM_MAX     0x04000000ull  /* above this: no hardware cursor */
#define RB_CUR_RESV_BYTES   0x00100000ull  /* reserved from the offset up */
#define RB_CUR_BUF_BYTES    0x00040000u   /* 256 * 256 * 4 */
#define RB_CUR_BUFS         2u

/* The hardware takes pitches of 64, 128 or 256 pixels. 0 = does not fit. */
static inline uint32_t rb_cursor_class(uint32_t w, uint32_t h) {
    const uint32_t m = w > h ? w : h;
    if (w == 0u || h == 0u || m > RB_CUR_MAX) { return 0u; }
    return m <= 64u ? 64u : (m <= 128u ? 128u : 256u);
}

/* CURSOR0_0_CURSOR_CONTROL for a class, keeping the bits we do not own. */
static inline uint32_t rb_cursor_control(uint32_t old, uint32_t cls, int enable) {
    const uint32_t pitch = cls == 64u ? 0u : (cls == 128u ? 1u : 2u);
    const uint32_t lpc = cls == 64u ? 3u : (cls == 128u ? 2u : 1u);  /* 8, 4, 2 lines */
    uint32_t v = old & ~(0x1u | 0x10u | 0x700u | 0x30000u | 0x1F000000u);
    v |= (enable ? 1u : 0u) | (RB_CUR_MODE_UNPREMULT << 8) | (pitch << 16) | (lpc << 24);
    return v;
}

/* CNVC_CUR0_CURSOR0_CONTROL, same idea: mode, no expansion, no degamma ROM. */
static inline uint32_t rb_cursor_cnvc(uint32_t old, int enable) {
    uint32_t v = old & ~(0x1u | 0x2u | 0x8u | 0x70u);
    return v | (enable ? 1u : 0u) | (RB_CUR_MODE_UNPREMULT << 4);
}

struct rb_cursor_pos {
    int      enable;
    uint32_t position;   /* CURSOR_POSITION: x in 16..29, y in 0..13 */
    uint32_t hot_spot;   /* CURSOR_HOT_SPOT: x in 16..24, y in 0..8 */
    uint32_t src_x;      /* left edge on screen, for the fetch offset */
};

/* 3bnd-hx: in a B3 scaled mode IOGraphics hands over cursor coordinates in
 * BACKING pixels (the scaled slot's dimensions), while the cursor plane is
 * positioned in SCANOUT pixels (geoW x geoH). Convert with truncation toward
 * zero so positive and negative coordinates round the same way. Zero or
 * equal dimensions mean no scaling and return the input unchanged. */
static inline int32_t rb_cursor_scan_coord(int32_t v, uint32_t scan, uint32_t backing) {
    if (backing == 0u || scan == 0u || backing == scan) { return v; }
    return (int32_t)(((int64_t)v * (int64_t)scan) / (int64_t)backing);
}

/* IOGraphics hands over the image's TOP-LEFT on screen, possibly negative. The
 * hardware takes an unsigned position and draws at position - hot spot. */
static inline struct rb_cursor_pos rb_cursor_place(int32_t x, int32_t y, uint32_t w, uint32_t h,
                                                   uint32_t screen_w, uint32_t screen_h,
                                                   int visible) {
    struct rb_cursor_pos p = {0, 0u, 0u, 0u};
    if (!visible || w == 0u || h == 0u) { return p; }
    if (x >= (int32_t)screen_w || y >= (int32_t)screen_h) { return p; }
    if (x <= -(int32_t)w || y <= -(int32_t)h) { return p; }
    const uint32_t px = x > 0 ? (uint32_t)x : 0u, py = y > 0 ? (uint32_t)y : 0u;
    const uint32_t hx = x < 0 ? (uint32_t)-x : 0u, hy = y < 0 ? (uint32_t)-y : 0u;
    p.enable = 1;
    p.position = (px << 16) | py;
    p.hot_spot = (hx << 16) | hy;
    p.src_x = px;
    return p;
}

/* CURSOR_DST_OFFSET: the left edge in reference-clock units. */
static inline uint32_t rb_cursor_dst_x(uint32_t src_x, uint32_t ref_khz, uint32_t pix_khz) {
    if (pix_khz == 0u) { return 0u; }
    const uint64_t v = (uint64_t)src_x * ref_khz / pix_khz;
    return v > 0x1FFFu ? 0x1FFFu : (uint32_t)v;
}

/* 3bnd-gr: where the two buffers go, from the size of the boot picture (the
 * console at VRAM 0): 1 MB aligned above it, never below 8 MB, and clear of the
 * moved DMCUB region [9 MB, 10 MB). The plugin reserves this spot and the
 * framebuffer uses it; both ask here. 0 = no hardware cursor. */
static inline uint64_t rb_cursor_vram_off(uint64_t boot_bytes) {
    if (boot_bytes == 0u || boot_bytes > RB_CUR_VRAM_MAX) { return 0u; }
    uint64_t off = (boot_bytes + 0xFFFFFull) & ~0xFFFFFull;
    if (off < RB_CUR_VRAM_MIN) { off = RB_CUR_VRAM_MIN; }
    if (off + RB_CUR_RESV_BYTES > 0x00900000ull && off < 0x00a00000ull) { off = 0x00a00000ull; }
    return off <= RB_CUR_VRAM_MAX ? off : 0u;
}

/* 3bnd-hn: the exported ATY,fb_offset must stay clear of the permanent NDRV
 * reservation [0, resv_end). The cursor reservation is what makes resv_end
 * reach the default 16 MiB window on screens above 1080p: on this laptop's
 * 2560x1600 panel the boot picture is 0xFA0000, so the cursor lands at
 * 0x1000000 and resv_end is 0x1100000. The accelerator's
 * set_display_mode_and_vram then reserves the 16 MiB ATY window and the
 * allocator refuses because it overlaps the cursor's 1 MiB. Moving only the
 * ATY offset keeps the cursor where the plugin reserved it; 1080p (cursor at
 * 8 MiB, resv_end 9 MiB) still keeps the 16 MiB default. */
static inline uint64_t rb_aty_offset_above(uint64_t want, uint64_t resv_end) {
    return (resv_end != 0u && want < resv_end) ? resv_end : want;
}

/* 3bnd-gn: the DAL's idea of where video memory starts is 0x1_00000000; this
 * chip's is 0xF4_00000000 (same offsets, as in the DMCUB windows). For pipes
 * 1..3 the cursor's address-high word is translated, or HUBP fetches nothing it
 * can read and draws a solid square. `dw` is the absolute dword address. */
#define RB_CUR_DAL_HI   0x1u
#define RB_CUR_CHIP_HI  0xf4u
static inline uint32_t rb_cursor_dal_hi(uint32_t dw, uint32_t val) {
    if ((dw == 0x3c16u || dw == 0x3cf2u || dw == 0x3dceu) && val == RB_CUR_DAL_HI) {
        return RB_CUR_CHIP_HI;
    }
    return val;
}

/* 3bnd-gp: Apple's AmdRadeonFramebuffer::setCursorState loads its cursor object
 * and its flip presenter from these offsets (26.7.3). While the presenter runs,
 * the position is applied only on a refresh interrupt; the plugin applies it at
 * once. Before routing, the function's own bytes must show both loads. */
#define RB_CUR_AFB_CURSOR     0x8a00u
#define RB_CUR_AFB_PRESENTER  0x8a28u
static inline int rb_cursor_now_sites(const uint8_t *fn, uint32_t len) {
    static const uint8_t cur[7]  = { 0x48, 0x8b, 0xbb, 0x00, 0x8a, 0x00, 0x00 };
    static const uint8_t pres[7] = { 0x48, 0x8b, 0xbb, 0x28, 0x8a, 0x00, 0x00 };
    int has_cur = 0, has_pres = 0;
    for (uint32_t i = 0; fn && i + 7u <= len; i++) {
        int c = 1, p = 1;
        for (uint32_t j = 0; j < 7u; j++) {
            c &= fn[i + j] == cur[j];
            p &= fn[i + j] == pres[j];
        }
        has_cur |= c;
        has_pres |= p;
    }
    return has_cur && has_pres;
}

/* Copy a packed w*h image to a cls*cls one, transparent around it. */
static inline void rb_cursor_blit(volatile uint32_t *dst, const uint32_t *src,
                                  uint32_t w, uint32_t h, uint32_t cls) {
    for (uint32_t y = 0; y < cls; y++) {
        for (uint32_t x = 0; x < cls; x++) {
            dst[y * cls + x] = (x < w && y < h) ? src[y * w + x] : 0u;
        }
    }
}

#endif
