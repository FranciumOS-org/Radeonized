/*
 * rb_venc.h - two bytes in Apple's video libraries that keep the hardware HEVC
 * encoder off this GPU (3bnd-hz). Pure: the plugin's page hook and hosttest
 * share it.
 *
 *  1. AppleGVAHEVCEncoder asks for an Intel encoder (vendor 2) unless the
 *     session carries "MetalRegistryID", which apps do not set. 2 -> 1 (AMD).
 *  2. AMDRadeonVADriver2 VAAcceleratorInfo::identify() does not know device
 *     0x1681 and returns type 11, which create() refuses. 11 -> 10 (Navi 23,
 *     also one VCN instance).
 *
 * A row is a file page, the exact bytes at an offset inside it, and one byte to
 * change. The compare is the whole authority: another OS build does not match
 * and gets nothing. macOS 26.7.3 (25G342) x86_64 files only.
 */
#ifndef RB_VENC_H
#define RB_VENC_H

#include <stdint.h>

#define RB_VENC_ROWS    2
#define RB_VENC_MAXLEN  32

struct rb_venc_row {
    uint64_t page;                  /* file offset of the 4 KB page */
    uint32_t in_page;               /* where the window starts in it */
    uint32_t len;                   /* bytes compared */
    uint32_t at;                    /* byte changed, inside the window */
    uint8_t  to;
    uint8_t  find[RB_VENC_MAXLEN];
};

static const struct rb_venc_row rb_venc_rows[RB_VENC_ROWS] = {
    /* AppleGVAHEVCEncoder, fat file: movl $0x2,(%rax) at 0x5657 */
    { 0x5000, 0x64b, 32, 14, 0x01,
      { 0xff, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x85, 0x38, 0xff, 0xff, 0xff,
        0xc7, 0x00, 0x02, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x05, 0x1c, 0xe0, 0x02,
        0x00, 0x8b, 0x38, 0xe8, 0xcb, 0x2c, 0x02, 0x00 } },
    /* dyld_shared_cache_x86_64h.03: AMDRadeonVADriver2 identify() default */
    { 0x10b00000, 0xf3d, 29, 18, 0x0a,
      { 0x3d, 0x60, 0x73, 0x00, 0x00, 0x75, 0x0a, 0xbb, 0x06, 0x00, 0x00, 0x00,
        0xe9, 0x9b, 0xfe, 0xff, 0xff, 0xbb, 0x0b, 0x00, 0x00, 0x00, 0xe9, 0x91,
        0xfe, 0xff, 0xff, 0x55, 0x48 } },
};

/* The row whose unpatched bytes this page holds, or -1. */
static inline int rb_venc_match(uint64_t page_offset, const uint8_t *page)
{
    if (!page)
        return -1;
    for (int i = 0; i < RB_VENC_ROWS; i++) {
        const struct rb_venc_row *r = &rb_venc_rows[i];
        uint32_t k = 0;
        if (page_offset != r->page)
            continue;
        while (k < r->len && page[r->in_page + k] == r->find[k])
            k++;
        if (k == r->len)
            return i;
    }
    return -1;
}

/* 3bnd-ie: HWLibs VCN config setting 7, "EnableVCNSecureLoad" (default 1),
 * picks the DPG start whose register load the PSP never answers here. 0 picks
 * the plain static start. hosttest checks the number against Apple's table. */
#define RB_VCN_CFG_SECURE_LOAD 7u

static inline uint32_t rb_vcn_config(uint32_t id, uint32_t value)
{
    return id == RB_VCN_CFG_SECURE_LOAD ? 0u : value;
}

#endif /* RB_VENC_H */
