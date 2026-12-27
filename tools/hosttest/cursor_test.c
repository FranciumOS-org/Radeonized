/* 3bnd-gj: the hardware cursor's pure part (src/common/rb_cursor.h). */
#include <stdio.h>
#include <string.h>
#include "../../src/common/rb_cursor.h"

#include "rb_ibwb.h"
#include "rb_patwc.h"
static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL cursor: %s\n", what); fails++; }
}

int cursor_tests(void) {
    ck(rb_cursor_class(17, 23) == 64 && rb_cursor_class(65, 10) == 128 &&
       rb_cursor_class(10, 129) == 256, "class follows the larger side");
    ck(rb_cursor_class(257, 1) == 0 && rb_cursor_class(0, 16) == 0, "too big or empty is refused");

    /* 64: pitch code 0, 8 lines per chunk (3), mode 3, enable */
    ck(rb_cursor_control(0, 64, 1) == 0x03000301u, "control word, 64");
    ck(rb_cursor_control(0, 256, 0) == 0x01020300u, "control word, 256 disabled");
    ck((rb_cursor_control(0xFFFFFFFFu, 64, 0) & 0x00101004u) == 0x00101004u,
       "bits we do not own survive");
    ck(rb_cursor_cnvc(0, 1) == 0x31u && rb_cursor_cnvc(0x7Fu, 0) == 0x34u,
       "cnvc: mode 3, no expansion, no rom, other bits kept");

    struct rb_cursor_pos p = rb_cursor_place(100, 200, 32, 32, 1920, 1080, 1);
    ck(p.enable && p.position == ((100u << 16) | 200u) && p.hot_spot == 0 && p.src_x == 100,
       "inside the screen");
    p = rb_cursor_place(-5, -7, 32, 32, 1920, 1080, 1);
    ck(p.enable && p.position == 0 && p.hot_spot == ((5u << 16) | 7u),
       "off the top left becomes a hot spot");
    ck(!rb_cursor_place(1920, 0, 32, 32, 1920, 1080, 1).enable, "past the right edge");
    ck(!rb_cursor_place(0, 1080, 32, 32, 1920, 1080, 1).enable, "past the bottom edge");
    ck(!rb_cursor_place(-32, 0, 32, 32, 1920, 1080, 1).enable, "wholly left of the screen");
    ck(rb_cursor_place(-31, 0, 32, 32, 1920, 1080, 1).enable, "one column still visible");
    ck(!rb_cursor_place(10, 10, 32, 32, 1920, 1080, 0).enable, "hidden");

    ck(rb_cursor_dst_x(1920, 48000, 342000) == 269, "fetch offset scales by the clocks");
    ck(rb_cursor_dst_x(10, 48000, 0) == 0, "no pixel clock, no division");

    uint32_t src[6] = {1, 2, 3, 4, 5, 6};          /* 3 wide, 2 high */
    static uint32_t dst[64 * 64];
    memset(dst, 0xee, sizeof(dst));
    rb_cursor_blit(dst, src, 3, 2, 64);
    ck(dst[0] == 1 && dst[2] == 3 && dst[3] == 0 && dst[64] == 4 && dst[66] == 6 &&
       dst[128] == 0 && dst[64 * 64 - 1] == 0, "image at pitch 64, transparent around");

    {
        uint8_t fn[32] = { 0x55, 0x48, 0x8b, 0xbb, 0x00, 0x8a, 0x00, 0x00, 0x90,
                           0x48, 0x8b, 0xbb, 0x28, 0x8a, 0x00, 0x00, 0xc3 };
        ck(rb_cursor_now_sites(fn, sizeof fn) == 1, "both member loads found: route");
        ck(rb_cursor_now_sites(fn, 9) == 0, "no presenter load in range: refuse");
        fn[4] = 0x08;
        ck(rb_cursor_now_sites(fn, sizeof fn) == 0, "cursor object moved: refuse");
        ck(rb_cursor_now_sites(0, 32) == 0, "no function: refuse");
    }

    ck(rb_cursor_dal_hi(0x3c16, 1) == 0xf4 && rb_cursor_dal_hi(0x3cf2, 1) == 0xf4 &&
       rb_cursor_dal_hi(0x3dce, 1) == 0xf4, "the DAL's cursor base is translated on pipes 1..3");
    ck(rb_cursor_dal_hi(0x3c16, 0xf4) == 0xf4 && rb_cursor_dal_hi(0x3c16, 0) == 0,
       "any other high word is left alone");
    ck(rb_cursor_dal_hi(0x3c15, 1) == 1 && rb_cursor_dal_hi(0x3b3a, 1) == 1,
       "the low word and the panel's pipe are never touched");

    {
        uint32_t diff = 0;
        for (uint32_t i = 0; i < RB_IBWB_LEN; i++) diff += rb_ibwb_find[i] != rb_ibwb_repl[i];
        ck(diff == 1 && rb_ibwb_find[RB_IBWB_BYTE] == 0x04 && rb_ibwb_repl[RB_IBWB_BYTE] == 0,
           "the command-buffer patch changes only the write-combine byte");
    }
    {
        /* the patch as OpenCore writes it, with its prefix and wrmsr */
        uint8_t a[24] = { 0x89, 0xc0, 0xb8, 0x06, 0x01, 0x07, 0x00, 0xba, 0x06, 0x01, 0x07, 0x00,
                          0x0f, 0x30, 0x90, 0x90 };
        uint32_t off = 99;
        ck(rb_patwc_find(a, sizeof(a), &off) == RB_PATWC_BROKEN && off == 2 &&
           a[off + RB_PATWC_BYTE] == 0x07, "the Algrey PAT patch is found at its PA6 byte");
        a[2 + RB_PATWC_BYTE] = 0x01;
        ck(rb_patwc_find(a, sizeof(a), &off) == RB_PATWC_FIXED, "a fixed config is left alone");
        a[2 + RB_PATWC_BYTE] = 0x06;
        ck(rb_patwc_find(a, sizeof(a), &off) == RB_PATWC_NONE, "another PAT patch is left alone");
        a[2 + RB_PATWC_BYTE] = 0x07;
        ck(rb_patwc_find(a, 11, &off) == RB_PATWC_NONE, "no match runs past the end");
        uint8_t two[32];
        for (int i = 0; i < 16; i++) two[i] = two[16 + i] = a[i];
        ck(rb_patwc_find(two, sizeof(two), &off) == RB_PATWC_NONE, "two matches are ambiguous");
    }
    ck(rb_cursor_vram_off(0x7E9000) == 0x800000, "1080p: 8 MB, under the moved DMCUB region");
    ck(rb_cursor_vram_off(1366 * 768 * 4) == 0x800000, "smaller screens: still 8 MB");
    ck(rb_cursor_vram_off(1920 * 1200 * 4) == 0xa00000, "1920x1200: past the DMCUB region");
    ck(rb_cursor_vram_off(2560 * 1600 * 4) == 0x1000000, "2560x1600: above its boot picture");
    for (uint64_t b = 0x100000; b <= RB_CUR_VRAM_MAX; b += 0x3f000) {
        const uint64_t o = rb_cursor_vram_off(b);
        ck(o == 0 || (o >= b && o >= RB_CUR_VRAM_MIN &&
                      (o + RB_CUR_BUFS * RB_CUR_BUF_BYTES <= 0x900000 || o >= 0xa00000)),
           "never inside the picture or the DMCUB region");
        if (fails) break;
    }
    ck(rb_cursor_vram_off(0) == 0 && rb_cursor_vram_off(1ull << 31) == 0, "unknown or absurd: none");
    {
        const uint64_t wujie_boot = 2560ull * 1600ull * 4ull;
        const uint64_t cur = rb_cursor_vram_off(wujie_boot);
        const uint64_t resv = cur ? cur + RB_CUR_RESV_BYTES : 0;
        ck(cur == 0x1000000 && resv == 0x1100000, "2560x1600 cursor reaches 17 MiB");
        ck(rb_aty_offset_above(0x1000000, resv) == 0x1100000,
           "2560x1600 ATY window moves above the cursor reservation");
        ck(rb_aty_offset_above(0x1000000, 0x900000) == 0x1000000,
           "1080p keeps the 16 MiB ATY default");
        ck(rb_aty_offset_above(0x1000000, 0) == 0x1000000,
           "no cursor armed leaves the ATY offset alone");
        ck(rb_aty_offset_above(0x2000000, resv) == 0x2000000,
           "an already-clear ATY offset is left alone");
    }

    /* 3bnd-hx: backing-pixel cursor coordinates map to scanout pixels. */
    ck(rb_cursor_scan_coord(1600, 2560, 3200) == 1280 &&
       rb_cursor_scan_coord(1000, 1600, 2000) == 800,
       "1600x1000 backing scales by 0.8 to 2560x1600 scanout");
    ck(rb_cursor_scan_coord(3200, 2560, 3200) == 2560 &&
       rb_cursor_scan_coord(2000, 1600, 2000) == 1600,
       "backing edge maps to the scanout edge");
    ck(rb_cursor_scan_coord(3199, 2560, 3200) == 2559 &&
       rb_cursor_scan_coord(1999, 1600, 2000) == 1599,
       "one before the backing edge stays inside the scanout");
    ck(rb_cursor_scan_coord(2880, 2560, 2880) == 2560 &&
       rb_cursor_scan_coord(1800, 1600, 1800) == 1600,
       "2880x1800 backing scales to 2560x1600 scanout");
    ck(rb_cursor_scan_coord(-1600, 2560, 3200) == -1280 &&
       rb_cursor_scan_coord(-1000, 1600, 2000) == -800 &&
       rb_cursor_scan_coord(-1, 2560, 3200) == 0 &&
       rb_cursor_scan_coord(-79, 2560, 3200) == -63,
       "negative backing coordinates truncate toward zero");
    ck(rb_cursor_scan_coord(123, 2560, 0) == 123 &&
       rb_cursor_scan_coord(-5, 2560, 0) == -5 &&
       rb_cursor_scan_coord(123, 0, 3200) == 123,
       "missing backing or scanout dimension leaves the coordinate alone");
    ck(rb_cursor_scan_coord(123, 2560, 2560) == 123 &&
       rb_cursor_scan_coord(-5, 1600, 1600) == -5 &&
       rb_cursor_scan_coord(999, 2560, 2560) == 999,
       "no scaled mode is the identity");

    p = rb_cursor_place(rb_cursor_scan_coord(3199, 2560, 3200),
                        rb_cursor_scan_coord(1999, 1600, 2000), 64, 64, 2560, 1600, 1);
    ck(p.enable && p.position == ((2559u << 16) | 1599u) && p.hot_spot == 0 &&
       p.src_x == 2559, "last scaled backing pixel lands inside the scanout");
    p = rb_cursor_place(rb_cursor_scan_coord(3200, 2560, 3200),
                        rb_cursor_scan_coord(2000, 1600, 2000), 64, 64, 2560, 1600, 1);
    ck(!p.enable, "the backing edge clamps out at the scanout edge");
    p = rb_cursor_place(rb_cursor_scan_coord(-80, 2560, 3200), 0, 64, 64, 2560, 1600, 1);
    ck(!p.enable, "scaled clamp boundary: -64 scanout is wholly left");
    p = rb_cursor_place(rb_cursor_scan_coord(-79, 2560, 3200), 0, 64, 64, 2560, 1600, 1);
    ck(p.enable && p.position == 0 && p.hot_spot == (63u << 16) && p.src_x == 0,
       "scaled clamp boundary: -63 scanout keeps one column");
    p = rb_cursor_place(rb_cursor_scan_coord(-1600, 2560, 3200),
                        rb_cursor_scan_coord(-1000, 1600, 2000), 64, 64, 2560, 1600, 1);
    ck(!p.enable, "far negative scaled coordinates stay disabled");
    p = rb_cursor_place(1600, 1000, 64, 64, 2560, 1600, 0);
    ck(!p.enable, "hidden is refused after scaling");
    return fails;
}
