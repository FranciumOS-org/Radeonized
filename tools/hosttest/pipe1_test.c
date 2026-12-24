/* pipe1_test.c: 3bnd-dh - the -rbgpupipe1 decision logic (src/common/rb_pipe1.h).
 *
 * Every guard has a case in which that guard is the only one failing, so a break of
 * that guard flips exactly that case (rule 48). The OTG1 timing below is SYNTHETIC
 * (1280x720 and 1920x1080 blanking built from the porch arithmetic, not read from this
 * chip); the 1920x1080 numbers are the panel's measured ones (rb_otg.h), the 1280x720
 * viewport word 0x02d00500 is measured (journal 3bnd-de). */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_pipe1.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL pipe1: %s\n", what); fails++; }
}

/* 1280x720 at 60 Hz, synthetic: htot 1650, blank 110..1390, sync 0..40;
 * vtot 750, blank 30..750, sync 0..5. */
static void in_1280(struct rb_pipe1_in *in) {
    in->cfg1080 = 0u;
    in->cfg1440 = 0u;
    in->armed = 1; in->live = 1; in->enc_ok = 1;
    in->otg_ctrl = 0x00011201u;
    in->htot = 1650u;  in->hblank = (1390u << 16) | 110u;  in->hsync = (40u << 16) | 0u;
    in->vtot = 750u;   in->vblank = (750u << 16) | 30u;    in->vsync = (5u << 16) | 0u;
    in->hubp1_vp = 0u; in->hubp1_pitch = 0u; in->det1 = 0u;
}

/* 1920x1080: the panel's measured timing (rb_otg.h, 2106 x 1129). */
static void in_1920(struct rb_pipe1_in *in) {
    in_1280(in);
    in->htot = 2106u;  in->hblank = (2047u << 16) | 127u;  in->hsync = (60u << 16) | 0u;
    in->vtot = 1129u;  in->vblank = (1100u << 16) | 20u;   in->vsync = (5u << 16) | 0u;
}

static void case_geom_measured(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in);
    ck(rb_pipe1_geom(&in, &g) == RB_P1_OK, "geom: 1280x720 timing parses");
    ck(g.hact == 1280u && g.vact == 720u, "geom: active size 1280x720");
    ck(g.viewport == 0x02d00500u, "geom: viewport word is 0x02d00500 (height<<16|width)");
    ck(g.pitch_m1 == 0x4ffu, "geom: pitch word is width-1 (0x4ff)");
    ck(g.measured == 1u, "geom: 1280x720 is the measured mode");
}

static void case_geom_other(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1920(&in);
    ck(rb_pipe1_geom(&in, &g) == RB_P1_OK, "geom: 1920x1080 timing parses");
    ck(g.hact == 1920u && g.vact == 1080u, "geom: 1920x1080 active size");
    ck(g.viewport == 0x04380780u, "geom: 1920x1080 viewport word");
    ck(g.measured == 0u, "geom: 1920x1080 is NOT the measured mode");
}

static void case_geom_notiming(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in); in.htot = 0u;
    ck(rb_pipe1_geom(&in, &g) == RB_P1_W_NOTIMING, "guard htot: zero total refuses");
    in_1280(&in); in.vtot = 0u;
    ck(rb_pipe1_geom(&in, &g) == RB_P1_W_NOTIMING, "guard vtot: zero total refuses");
    in_1280(&in); in.hblank = (110u << 16) | 110u;
    ck(rb_pipe1_geom(&in, &g) == RB_P1_W_NOTIMING, "guard hact: empty active refuses");
    in_1280(&in); in.htot = 1200u;
    ck(rb_pipe1_geom(&in, &g) == RB_P1_W_NOTIMING, "guard hact<htot: active >= total refuses");
    in_1280(&in); in.vsync = (5u << 16) | 5u;
    ck(rb_pipe1_geom(&in, &g) == RB_P1_W_NOTIMING, "guard vsync: zero sync width refuses");
    in_1280(&in); in.hsync = (40u << 16) | 40u;
    ck(rb_pipe1_geom(&in, &g) == RB_P1_W_NOTIMING, "guard hsync: zero sync width refuses");
}

static void case_pre_order(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in); in.armed = 0;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_DISARMED, "guard armed: unarmed refuses");
    in_1280(&in); in.live = 0;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOLIVE, "guard live: no live self refuses");
    in_1280(&in); in.enc_ok = 0;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOENC, "guard enc: unknown encoding refuses");
}

static void case_pre_monitor(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in); in.otg_ctrl = 0u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOMONITOR, "guard monitor: OTG1 control 0 refuses");
    in_1280(&in); in.otg_ctrl = RB_OTG_OFF_VALUE;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOMONITOR, "guard monitor: off value 0x300 refuses");
    in_1280(&in); in.otg_ctrl = 0x00011200u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOMONITOR, "guard monitor: master enable clear refuses");
}

static void case_pre_measured(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1920(&in);
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOMEASURED, "guard measured: 1920x1080 refuses");
}

static void case_pre_busy(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in); in.hubp1_vp = 0x02d00400u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_BUSY, "guard busy: foreign viewport refuses");
    in_1280(&in); in.hubp1_vp = 0x02d00500u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_OK, "guard busy: our own viewport is not busy");
}

static void case_pre_ok(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in);
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_OK, "preflight: a clean 1280x720 pipe 1 runs");
}

static void case_stage1_needed(void) {
    struct rb_pipe1_in in;
    in_1280(&in);
    ck(rb_pipe1_stage1_needed(&in) == 1u, "stage1: unprogrammed pipe needs the bring-up");
    in_1280(&in); in.hubp1_vp = 0x02d00500u; in.det1 = 0x303u;
    ck(rb_pipe1_stage1_needed(&in) == 0u, "stage1: programmed pipe (boot 740 state) is not rewritten");
    in_1280(&in); in.hubp1_vp = 0x02d00500u; in.det1 = 0u;
    ck(rb_pipe1_stage1_needed(&in) == 1u, "stage1: DET1 off still needs the bring-up");
}

static void case_plan_stage1(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    struct rb_pipe1_w w[RB_PIPE1_MAX];
    uint32_t n, i, saw_pitch = 0u, saw_vp = 0u, saw_det = 0u, bad = 0u;
    in_1280(&in);
    rb_pipe1_geom(&in, &g);
    n = rb_pipe1_plan_stage1(&g, w, RB_PIPE1_MAX);
    ck(n >= 20u && n <= RB_PIPE1_MAX, "plan: stage 1 has the recipe's writes");
    for (i = 0u; i < n; i++) {
        if (!rb_pipe1_dw_ok(w[i].dw)) bad++;
        if (w[i].dw == RB_P1_HUBP1_PITCH && w[i].val == 0x4ffu) saw_pitch++;
        if (w[i].dw == RB_P1_HUBP1_VP && w[i].val == 0x02d00500u) saw_vp++;
        if (w[i].dw == RB_P1_DET1 && w[i].val == 3u) saw_det++;
    }
    ck(bad == 0u, "plan: every stage 1 dword is in the pipe-1 table");
    ck(saw_pitch == 1u, "plan: pitch word derived from OTG1 (0x4ff)");
    ck(saw_vp == 1u, "plan: viewport word derived from OTG1 (0x02d00500)");
    ck(saw_det == 1u, "plan: DET1 is the recipe value 3");
    for (i = 0u; i < n; i++) {
        if (w[i].dw == RB_P1_HUBP1_LO || w[i].dw == RB_P1_HUBP1_HI)
            bad++;   /* the address is never a stage 1 write */
    }
    ck(bad == 0u, "plan: stage 1 never writes the surface address");
    ck(rb_pipe1_plan_stage1(&g, w, 5u) == 0u, "plan: a short buffer writes nothing");
}

static void case_plan_unmeasured(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    struct rb_pipe1_w w[RB_PIPE1_MAX];
    in_1920(&in);
    rb_pipe1_geom(&in, &g);
    ck(rb_pipe1_plan_stage1(&g, w, RB_PIPE1_MAX) == 0u,
       "guard plan measured: 1920x1080 plans no bring-up writes");
}

static void case_dw_table(void) {
    uint32_t i;
    /* Pipe 0 never: the HUBP0 block (0x3a80..0x3b00), its address pair, DET0, and the
     * OTG0 block (0x4fea..0x5062, panel-walled) are all refused. */
    ck(!rb_pipe1_dw_ok(0x3aca) && !rb_pipe1_dw_ok(0x3acb), "guard pipe0: HUBP0 address pair refused");
    ck(!rb_pipe1_dw_ok(0x3a86) && !rb_pipe1_dw_ok(0x3a8d), "guard pipe0: HUBP0 block refused");
    ck(!rb_pipe1_dw_ok(0x398c), "guard pipe0: DET0 refused");
    ck(!rb_pipe1_dw_ok(0x4fea) && !rb_pipe1_dw_ok(0x5062), "guard pipe0: OTG0 block refused");
    ck(!rb_pipe1_dw_ok(0x5081), "guard read-only: OTG1 control is not a write dword");
    ck(!rb_pipe1_dw_ok(0x3ba9) && !rb_pipe1_dw_ok(0x0), "guard table: unlisted dword refused");
    for (i = 0u; i < (uint32_t)RB_PIPE1_DW_N; i++) {
        const uint32_t d = rb_pipe1_dws[i];
        ck(!(d >= 0x3a80u && d < 0x3b00u), "table: no pipe-0 HUBP dword in the pipe-1 table");
        ck(d != 0x3acbu && d != 0x3acau, "table: pipe-0 address dword absent");
    }
}

static void case_addr(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in); rb_pipe1_geom(&in, &g);
    ck(rb_pipe1_addr_check(0x30000000u, 0xf4u, 0xf4u, &g) == RB_P1_A_RANGE,
       "above 512 MB refused until the size is known");
    rb_pipe1_vram_mb(0xffffffffu);
    ck(rb_pipe1_addr_check(0x30000000u, 0xf4u, 0xf4u, &g) == RB_P1_A_RANGE, "a dead read changes nothing");
    rb_pipe1_vram_mb(2048u);
    ck(rb_pipe1_addr_check(0x30000000u, 0xf4u, 0xf4u, &g) == RB_P1_A_OK, "a 2 GB carve-out reaches it");
    rb_pipe1_vram_mb(512u);
    ck(rb_pipe1_addr_check(0x13fc0000u, 0xf4u, 0xf4u, &g) == RB_P1_A_OK,
       "addr: measured desktop address passes");
    ck(0x13fc0000u + 1280u * 4u * 720u == 0x14344000u,
       "addr: the second buffer is one frame later (0x384000)");
    ck(rb_pipe1_addr_check(0u, 0xf4u, 0xf4u, &g) == RB_P1_A_ZERO, "guard zero(lo): refused");
    ck(rb_pipe1_addr_check(0x13fc0000u, 0u, 0xf4u, &g) == RB_P1_A_ZERO, "guard zero(hi): refused");
    ck(rb_pipe1_addr_check(0x13fc0010u, 0xf4u, 0xf4u, &g) == RB_P1_A_ALIGN,
       "guard align: unaligned base refused");
    ck(rb_pipe1_addr_check(0x13fc0000u, 0xf5u, 0xf4u, &g) == RB_P1_A_HI,
       "guard hi: high dword off the carve-out refused");
    ck(rb_pipe1_addr_check(0x13fc0000u, 0xf4u, 0u, &g) == RB_P1_A_HI,
       "guard hi: no carve-out high read refuses");
    ck(rb_pipe1_addr_check(0x1fff0000u, 0xf4u, 0xf4u, &g) == RB_P1_A_RANGE,
       "guard range: frame past the 512 MB carve-out refused");
    ck(rb_pipe1_addr_check(0x1ec00000u, 0xf4u, 0xf4u, &g) == RB_P1_A_OK,
       "addr: a frame that fits passes");
    in_1920(&in); rb_pipe1_geom(&in, &g);
    ck(rb_pipe1_addr_check(0x13fc0000u, 0xf4u, 0xf4u, &g) == RB_P1_A_NONE,
       "guard measured(addr): unmeasured mode never passes an address");
}

static void case_follow(void) {
    ck(rb_pipe1_follow(RB_P1_A_NONE, 0x13fc0000u, 0xf4u, 0u, 0u) == 0u,
       "guard source: no source never writes");
    ck(rb_pipe1_follow(RB_P1_A_RANGE, 0x13fc0000u, 0xf4u, 0u, 0u) == 0u,
       "guard source: a failed check never writes");
    ck(rb_pipe1_follow(RB_P1_A_OK, 0x13fc0000u, 0xf4u, 0x13fc0000u, 0xf4u) == 0u,
       "follow: the same address is not rewritten");
    ck(rb_pipe1_follow(RB_P1_A_OK, 0x14344000u, 0xf4u, 0x13fc0000u, 0xf4u) == 1u,
       "follow: a new buffer is followed");
}

static void case_surface_plan(void) {
    struct rb_pipe1_w w[4];
    uint32_t n;
    n = rb_pipe1_plan_surface(0x13fc0000u, 0xf4u, 1u, w, 4u);
    ck(n == 3u, "surface: first write is address pair plus MPCC top");
    ck(w[0].dw == RB_P1_HUBP1_HI && w[0].val == 0xf4u, "surface: high dword first");
    ck(w[1].dw == RB_P1_HUBP1_LO && w[1].val == 0x13fc0000u, "surface: then the low dword");
    ck(w[2].dw == RB_P1_MPCC1_TOP && w[2].val == 1u, "surface: MPCC1 top select on the first write");
    n = rb_pipe1_plan_surface(0x14344000u, 0xf4u, 0u, w, 4u);
    ck(n == 2u, "surface: later writes are the address pair only");
    ck(rb_pipe1_plan_surface(0x13fc0000u, 0xf4u, 1u, w, 2u) == 0u,
       "surface: a short buffer writes nothing");
}

static void case_exact(void) {
    ck(rb_pipe1_exact(RB_P1_HUBP1_VP) && rb_pipe1_exact(RB_P1_HUBP1_PITCH) &&
       rb_pipe1_exact(RB_P1_HUBP1_LO) && rb_pipe1_exact(RB_P1_HUBP1_HI),
       "exact: viewport, pitch and address are verified on readback");
    ck(!rb_pipe1_exact(RB_P1_DET1) && !rb_pipe1_exact(0x3b8fu),
       "exact: DET1 and HUBP1_CNTL are published, not verified");
}

static void case_codes(void) {
    ck(RB_P1_OK == 0 && RB_P1_W_BUSY == 7, "codes: why values as recorded");
    ck(RB_P1_A_OK == 0 && RB_P1_A_RANGE == 5, "codes: addr values as recorded");
}

static void case_owned(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in); in.hubp1_vp = 0x02d00400u;
    ck(rb_pipe1_preflight(&in, &g, 1u) == RB_P1_OK,
       "owned: a pipe we brought up is not BUSY after a reset (re-apply)");
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_BUSY,
       "guard busy (not owned): a foreign viewport still refuses on first bring-up");
}

static void case_lost(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    in_1280(&in); in.hubp1_vp = 0x02d00500u; in.hubp1_pitch = 0x4ffu; in.det1 = 0x303u;
    rb_pipe1_geom(&in, &g);
    ck(rb_pipe1_lost(0u, RB_P1_OK, &in, &g) == 0u, "lost: nothing brought up is not lost");
    ck(rb_pipe1_lost(1u, RB_P1_OK, &in, &g) == 0u, "lost: our pipe still on is not lost");
    ck(rb_pipe1_lost(1u, RB_P1_W_NOMONITOR, &in, &g) == 1u, "guard lost: monitor off after sleep is lost");
    ck(rb_pipe1_lost(1u, RB_P1_W_NOLIVE, &in, &g) == 1u, "guard lost: no live self is lost");
    in.hubp1_vp = 0u;
    ck(rb_pipe1_lost(1u, RB_P1_OK, &in, &g) == 1u, "guard lost: viewport cleared by wake is lost");
    in.hubp1_vp = 0x02d00400u;
    ck(rb_pipe1_lost(1u, RB_P1_OK, &in, &g) == 1u, "guard lost: viewport changed by a modeset is lost");
    in.hubp1_vp = 0x02d00500u; in.det1 = 0u;
    ck(rb_pipe1_lost(1u, RB_P1_OK, &in, &g) == 1u, "guard lost: DET1 off is lost");
    in.det1 = 0x303u; in.hubp1_pitch = 0x77fu;
    ck(rb_pipe1_lost(1u, RB_P1_OK, &in, &g) == 1u, "guard lost: pitch reset to 0x77f after wake is lost");
}

static void case_src(void) {
    struct rb_pipe1_geom g;
    struct rb_pipe1_w w[4];
    g.hact = 1280u; g.vact = 720u; g.viewport = 0x02d00500u; g.pitch_m1 = 1279u; g.measured = 1u;
    ck(rb_pipe1_src_verdict(0x6c313072u, 1u, 0u, 5120u, 0x12c8d000u, 0xf4u, 0xf4u, &g) == RB_P1_S_OK,
       "src: l10r linear 5120 in range accepted");
    ck(rb_pipe1_src_verdict(0x42475241u, 1u, 0u, 5120u, 0x12c8d000u, 0xf4u, 0xf4u, &g) == RB_P1_S_FORMAT,
       "src: non-l10r refused as format");
    ck(rb_pipe1_src_verdict(0x6c313072u, 1u, 1u, 5120u, 0x12c8d000u, 0xf4u, 0xf4u, &g) == RB_P1_S_TILED,
       "src: tiled refused");
    ck(rb_pipe1_src_verdict(0x6c313072u, 0u, 0u, 5120u, 0x12c8d000u, 0xf4u, 0xf4u, &g) == RB_P1_S_TILED,
       "src: unknown tiling refused");
    ck(rb_pipe1_src_verdict(0x6c313072u, 1u, 0u, 5121u, 0x12c8d000u, 0xf4u, 0xf4u, &g) == RB_P1_S_PITCH,
       "src: wrong stride refused");
    ck(rb_pipe1_src_verdict(0x6c313072u, 1u, 0u, 5120u, 0x12c8d001u, 0xf4u, 0xf4u, &g) == RB_P1_S_ADDR,
       "src: unaligned address refused");
    ck(rb_pipe1_plan_fmt(w, 4u) == 2u && w[0].dw == 0x42fau && w[1].dw == 0x3b81u && w[0].val == 0xau && w[1].val == 0xau,
       "fmt: DPP1 and HUBP1 format words, value 0xa");
    ck(rb_pipe1_plan_fmt(w, 1u) == 0u, "fmt: short cap writes nothing");
    ck(rb_pipe1_dw_ok(0x42fau) && rb_pipe1_dw_ok(0x3b81u), "fmt: both words on the pipe-1 allowlist");
}

/* 3bnd-ds: partial loss. Each word is its own bit, a base is compared (not a fixed value),
 * and the action re-applies until the per-boot cap, then stops. */
static void case_part(void) {
    struct rb_pipe1_base b = { 1u, 0x4001u, 0xau, 0xau }, n = b;
    ck(rb_pipe1_part_lost(&b, &n) == 0u, "part: equal bases are not lost");
    n.top = 0u;     ck(rb_pipe1_part_lost(&b, &n) == RB_P1_PART_TOP, "part: TOP alone");
    n = b; n.mux = 0u;     ck(rb_pipe1_part_lost(&b, &n) == RB_P1_PART_MUX, "part: MUX alone");
    n = b; n.fmt = 0u;     ck(rb_pipe1_part_lost(&b, &n) == RB_P1_PART_FMT, "part: HUBP format alone");
    n = b; n.fmt_dpp = 0u; ck(rb_pipe1_part_lost(&b, &n) == RB_P1_PART_FMTDPP, "part: CNVC format alone");
    n = b; n.top = 0xfu; n.mux = 0x4005u;
    ck(rb_pipe1_part_lost(&b, &n) == (RB_P1_PART_TOP | RB_P1_PART_MUX), "part: two words, two bits");
    ck(rb_pipe1_part_action(0u, 0u) == 0u, "part action: no mask, nothing");
    ck(rb_pipe1_part_action(RB_P1_PART_TOP, 0u) == 1u, "part action: first loss re-applies");
    ck(rb_pipe1_part_action(RB_P1_PART_TOP, RB_PIPE1_PART_MAX - 1u) == 1u, "part action: last re-apply");
    ck(rb_pipe1_part_action(RB_P1_PART_TOP, RB_PIPE1_PART_MAX) == 2u, "part action: cap stops the loop");
}

/* 3bnd-dx: the OTG-derived DSCL1/VTG1 words, control = the live 720p50 readback on boot 751
 * (OTG1 H blank 0x01040604, V blank 0x001902e9) and the stage-1 values those words carry. */
static void case_derive_otg(void) {
    struct rb_pipe1_otgw o;
    rb_pipe1_derive_otg(0x01040604u, 0x001902e9u, &o);
    ck(o.dscl_hblank == 0x01040604u, "derive: DSCL1_OTG_H_BLANK copies OTG1 (720p50 control)");
    ck(o.dscl_vblank == 0x001902e9u, "derive: DSCL1_OTG_V_BLANK copies OTG1 (720p50 control)");
    ck(o.vtg_ctrl == 0x82e90000u, "derive: VTG1_CONTROL = ENABLE | V blank start<<16 (0x82e90000)");
    rb_pipe1_derive_otg(0x01040604u, 0x001902e9u, &o);
    ck(o.vtg_ctrl != 0x02e90000u, "derive: ENABLE bit is set, not dropped");
}


/* 3bnd-dy: -rbgpu1080. 1920x1080 is supported only when armed; any other size refuses; the
 * 1080p plan uses the OTG1 blank words and keeps the measured DET1 and request-size words. */
static void case_big(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    struct rb_pipe1_w w[RB_PIPE1_MAX];
    uint32_t n, i, saw_dsh = 0u, saw_vtg = 0u, saw_det = 0u, saw_req = 0u, saw_vp = 0u, saw_pitch = 0u;
    uint32_t vtg_want;
    in_1920(&in); in.cfg1080 = 1u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_OK, "big gate: 1920x1080 runs when armed");
    ck(g.measured == 1u, "big gate: preflight marks the armed 1080p size as supported");
    n = rb_pipe1_plan_stage1(&g, w, RB_PIPE1_MAX);
    ck(n >= 20u && n <= RB_PIPE1_MAX, "big plan: stage 1 has writes at 1080p");
    vtg_want = RB_P1_VTG_ENABLE | ((rb_otg_hi(in.vblank) & 0x1fffu) << 16);
    for (i = 0u; i < n; i++) {
        if (w[i].dw == 0x433au && w[i].val == in.hblank) saw_dsh++;
        if (w[i].dw == 0x39eeu && w[i].val == vtg_want) saw_vtg++;
        if (w[i].dw == RB_P1_DET1 && w[i].val == 3u) saw_det++;
        if (w[i].dw == 0x3b8du && w[i].val == 0x055d0300u) saw_req++;
        if (w[i].dw == RB_P1_HUBP1_VP && w[i].val == 0x04380780u) saw_vp++;
        if (w[i].dw == RB_P1_HUBP1_PITCH && w[i].val == 0x77fu) saw_pitch++;
        if (!rb_pipe1_dw_ok(w[i].dw)) saw_det += 1000u;
    }
    ck(saw_dsh == 1u, "big plan: DSCL1 H blank is the OTG1 word");
    ck(saw_vtg == 1u, "big plan: VTG1 is ENABLE | V blank start");
    ck(saw_det == 1u, "big plan: DET1 is the measured 3 (INFERRED width-independent)");
    ck(saw_req == 1u, "big plan: request size is the measured word (INFERRED width-independent)");
    ck(saw_vp == 1u, "big plan: viewport is 1920x1080 from OTG1");
    ck(saw_pitch == 1u, "big plan: pitch is 1919 from OTG1");
    in_1920(&in); in.cfg1080 = 0u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOMEASURED, "big gate: unarmed 1920x1080 refuses");
    in_1280(&in); in.cfg1080 = 1u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_OK, "big gate: 1280x720 still runs when armed");
    in_1280(&in); in.cfg1080 = 1u; in.hblank = (1476u << 16) | 110u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOMEASURED, "big gate: 1366x720 refuses when armed");
}

/* 3bnd-ht: 2560x1440 only under -rbgpu1440; geometry comes from OTG1 (synthetic CVT-RB
 * style timing: htot 2720, vtot 1481). Not measured on any sink. */
static void case_qhd(void) {
    struct rb_pipe1_in in; struct rb_pipe1_geom g;
    struct rb_pipe1_w w[RB_PIPE1_MAX];
    uint32_t n, i, saw_vp = 0u, saw_pitch = 0u, saw_dsv = 0u;
    in_1280(&in);
    in.htot = 2720u;  in.hblank = (2640u << 16) | 80u;   in.hsync = (32u << 16) | 0u;
    in.vtot = 1481u;  in.vblank = (1474u << 16) | 34u;   in.vsync = (5u << 16) | 0u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOMEASURED, "1440: unarmed refuses");
    in.cfg1080 = 1u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_W_NOMEASURED, "1440: -rbgpu1080 alone does not allow it");
    in.cfg1440 = 1u;
    ck(rb_pipe1_preflight(&in, &g, 0u) == RB_P1_OK && g.measured == 1u, "1440: armed runs");
    n = rb_pipe1_plan_stage1(&g, w, RB_PIPE1_MAX);
    for (i = 0u; i < n; i++) {
        if (w[i].dw == RB_P1_HUBP1_VP && w[i].val == 0x05a00a00u) saw_vp++;
        if (w[i].dw == RB_P1_HUBP1_PITCH && w[i].val == 0x9ffu) saw_pitch++;
        if (w[i].dw == 0x433bu && w[i].val == in.vblank) saw_dsv++;
    }
    ck(saw_vp == 1u && saw_pitch == 1u, "1440: viewport 2560x1440 and pitch 2559 from OTG1");
    ck(saw_dsv == 1u, "1440: DSCL1 V blank is this mode's word, not the 720p constant");
}

int pipe1_tests(void) {
    case_qhd();
    int before = fails;
    case_big();
    case_owned();
    case_lost();
    case_geom_measured();
    case_geom_other();
    case_geom_notiming();
    case_pre_order();
    case_pre_monitor();
    case_pre_measured();
    case_pre_busy();
    case_pre_ok();
    case_stage1_needed();
    case_plan_stage1();
    case_plan_unmeasured();
    case_dw_table();
    case_addr();
    case_follow();
    case_surface_plan();
    case_exact();
    case_codes();
    case_src();
    case_part();
    case_derive_otg();
    if (fails == before) { printf("pipe1: ok\n"); }
    return fails - before;
}
