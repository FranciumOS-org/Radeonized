/* SPDX-License-Identifier: MIT */
/* rb_pipe1.h - 3bnd-dh: -rbgpupipe1, the pipe-1 bring-up and the HUBP1 surface follow.
 *
 * The decision logic only. The kext (kern_start.cpp, rbgpu_pipe1_refresh) reads the
 * live registers, asks this file what to do, and makes only the writes listed here.
 * tools/hosttest/pipe1_test.c runs every function below on the host.
 *
 * WHAT IT REPLACES. The by-hand recipe: logs/plane2.sh and tools/pipe1_up.sh steps
 * 1..4 and 7 (journal 3bnd-bv, 3bnd-de), with the surface step from tools/msi_up.py
 * (3bnd-dg). Step 5 (the DIG2 stream) is NOT written here: under -rbgpudalpipe the
 * DAL owns the OTG1 -> DIG2 link.
 *
 * WHAT IS DERIVED AND WHAT IS NOT.
 *   Derived from OTG1's own registers: hactive, vactive, the viewport (vactive << 16
 *   | hactive, the HUBP1 viewport word: 1280x720 reads 0x02d00500), and the pitch
 *   word (hactive - 1; 1280 reads 0x4ff).
 *   NOT derived: the DET1 size, the DSCL1 scaler words, the VTG1, DPG1, MPCC1, CNVC
 *   and HUBP1 request-size and control words. Their field layouts are in
 *   dcn_3_1_2_sh_mask.h, which this repo does not carry (rb_hubp.h records the same
 *   limit). They are the recipe's measured values, so they are written only for the
 *   measured 1280x720 mode. Any other mode is refused (RB_P1_W_NOMEASURED), not
 *   scaled by guesswork.
 *
 * THE SURFACE. HUBP1's address is written only from a source the kext has
 * established. None is established yet (journal 3bnd-dh), so the surface stage never
 * runs in this build. The address check lives here so a source can be added without
 * touching the guards.
 *
 * GUARDS, in the order rb_pipe1_preflight tests them: armed, live self, enc, OTG1 on,
 * sane timing, measured mode, pipe 1 not owned by someone else. Every write goes through
 * rb_pipe1_dw_ok, a table of pipe-1 dwords; no pipe-0 dword is in it (the test checks).
 */
#ifndef RB_PIPE1_H
#define RB_PIPE1_H

#include <stdint.h>
#include "rb_otg.h"

#define RB_PIPE1_MEAS_W    1280u
#define RB_PIPE1_MEAS_H    720u
#define RB_PIPE1_BIG_W     1920u      /* 3bnd-dy: the 1080p experiment, -rbgpu1080 only */
#define RB_PIPE1_BIG_H     1080u
#define RB_PIPE1_QHD_W     2560u      /* 3bnd-ht: -rbgpu1440 only; not booted on any 1440p sink */
#define RB_PIPE1_QHD_H     1440u
#define RB_PIPE1_BPP       4u          /* ARGB2101010, linear, 4 bytes */
#define RB_PIPE1_ALIGN     0x1000u     /* surface base is page aligned */
/* The end of video memory: the firmware's UMA size, read at run time
 * (RCC_CONFIG_MEMSIZE, in MB).  512 MB until a sane answer arrives. */
static uint64_t rb_pipe1_vram_end = 0x20000000ull;
static inline void rb_pipe1_vram_mb(uint32_t mb)
{
    if (mb >= 256u && mb <= 16384u) rb_pipe1_vram_end = (uint64_t)mb << 20;
}
#define RB_PIPE1_MAX       32u

/* Absolute dwords: DMU seg 2 base 0x34c0 + the rb_regs.h offset. Same space as
 * rb_poke_tbl.h and rb_pipesnap.h (OTG1_OTG_CONTROL 0x5081 = 0x34c0 + 0x1bc1). */
#define RB_P1_OTG_CTRL     0x5081u     /* OTG1_OTG_CONTROL           (0x1bc1) */
#define RB_P1_OTG_HTOT     0x506au     /* OTG1_OTG_H_TOTAL           (0x1baa) */
#define RB_P1_OTG_HBLANK   0x506bu     /* OTG1_OTG_H_BLANK_START_END (0x1bab) */
#define RB_P1_OTG_HSYNC    0x506cu     /* OTG1_OTG_H_SYNC_A          (0x1bac) */
#define RB_P1_OTG_VTOT     0x506fu     /* OTG1_OTG_V_TOTAL           (0x1baf) */
#define RB_P1_OTG_VBLANK   0x5076u     /* OTG1_OTG_V_BLANK_START_END (0x1bb6) */
#define RB_P1_OTG_VSYNC    0x5077u     /* OTG1_OTG_V_SYNC_A          (0x1bb7) */
#define RB_P1_DET1         0x398du     /* DCHUBBUB_DET1_CTRL */
#define RB_P1_HUBP1_PITCH  0x3ba3u     /* HUBPREQ1 surface pitch, pixels - 1 */
#define RB_P1_HUBP1_VP     0x3b86u     /* HUBPREQ1 viewport, height << 16 | width */
#define RB_P1_HUBP1_CNTL   0x3b8fu     /* HUBP1_DCHUBP_CNTL: UNDERFLOW_STATUS bits 30:28 (read only) */
#define RB_P1_HUBP1_LO     0x3ba6u     /* HUBPREQ1 DCSURF_PRIMARY_SURFACE_ADDRESS */
#define RB_P1_HUBP1_HI     0x3ba7u     /* ... _HIGH, the carve-out high dword */
#define RB_P1_HUBP0_HI     0x3acbu     /* pipe 0's address high: READ ONLY, the carve-out */
#define RB_P1_MPCC1_TOP    0x9020u     /* MPCC1_MPCC_TOP_SEL */

/* Verdicts from rb_pipe1_preflight. RB_P1_OK is zero, so "why 0" means run. */
enum rb_pipe1_why {
    RB_P1_OK          = 0,
    RB_P1_W_DISARMED  = 1,  /* -rbgpupipe1 absent, stock boot, or -rbgpudalpipe absent */
    RB_P1_W_NOLIVE    = 2,  /* no live DAL self                                   */
    RB_P1_W_NOENC     = 3,  /* DAL register accessor encoding unknown             */
    RB_P1_W_NOMONITOR = 4,  /* OTG1 off: no master enable, or the off value 0x300  */
    RB_P1_W_NOTIMING  = 5,  /* OTG1 timing is not a sane one                      */
    RB_P1_W_NOMEASURED= 6,  /* the active size is not the measured 1280x720       */
    RB_P1_W_BUSY      = 7   /* pipe 1 viewport is set and is not ours             */
};

/* Verdicts from rb_pipe1_addr_check. */
enum rb_pipe1_addr {
    RB_P1_A_OK    = 0,
    RB_P1_A_NONE  = 1,  /* no source established (the kext passes this)        */
    RB_P1_A_ZERO  = 2,
    RB_P1_A_ALIGN = 3,
    RB_P1_A_HI    = 4,  /* high dword is not the carve-out high dword          */
    RB_P1_A_RANGE = 5   /* the frame does not fit below rb_pipe1_vram_end      */
};

/* Raw inputs: every value is a register read, or a flag the kext computed. */
struct rb_pipe1_in {
    uint32_t armed;
    uint32_t live;
    uint32_t enc_ok;
    uint32_t otg_ctrl;
    uint32_t htot, hblank, hsync;
    uint32_t vtot, vblank, vsync;
    uint32_t hubp1_vp;
    uint32_t hubp1_pitch;   /* HUBPREQ1 pitch word; sleep and modeset reset it (3bnd-dh) */
    uint32_t det1;
    uint32_t cfg1080;       /* 3bnd-dy: -rbgpu1080 armed: 1920x1080 is supported */
    uint32_t cfg1440;       /* 3bnd-ht: -rbgpu1440 armed: 2560x1440 is supported */
};

struct rb_pipe1_geom {
    uint32_t hact, vact;
    uint32_t hblank, vblank;   /* 3bnd-dy: raw OTG1 blank words (the DSCL1 and VTG1 source) */
    uint32_t viewport;
    uint32_t pitch_m1;
    uint32_t measured;
};

struct rb_pipe1_w {
    uint32_t dw;
    uint32_t val;
};

/* Every dword the bring-up or the surface step may write. Nothing else. */
static const uint32_t rb_pipe1_dws[] = {
    0x398du,                                  /* DET1_CTRL                       */
    0x4326u, 0x4328u, 0x4329u, 0x432bu,      /* DSCL1 scaler                    */
    0x432fu, 0x4337u, 0x433au, 0x433bu,
    0x433du, 0x433eu,                         /* DSCL1 viewport words            */
    0x3b90u, 0x42f0u,                         /* HUBP1 and DPP1 clocks           */
    0x3bd1u, 0x3bd2u,                         /* HUBPREQ1 aperture               */
    0x3ba3u, 0x3b86u,                         /* HUBPREQ1 pitch, viewport        */
    0x39eeu, 0x4d6eu,                         /* VTG1, DPG1                      */
    0x3b8du, 0x42fbu, 0x3b8fu,                /* HUBP1 request size, CNVC, CNTL  */
    0x9020u, 0x9022u, 0x9023u, 0x9584u,       /* MPCC1 top, control, MPC_OUT1    */
    0x3ba6u, 0x3ba7u,                         /* HUBPREQ1 surface address pair   */
    0x42fau, 0x3b81u                          /* 3bnd-dm: format words (plan_fmt) */
};
#define RB_PIPE1_DW_N (sizeof(rb_pipe1_dws) / sizeof(rb_pipe1_dws[0]))

static inline int rb_pipe1_dw_ok(uint32_t dw) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)RB_PIPE1_DW_N; i++) {
        if (rb_pipe1_dws[i] == dw) return 1;
    }
    return 0;
}

static inline uint32_t rb_pipe1_otg_on(uint32_t ctrl) {
    return ((ctrl & RB_OTG_MASTER_EN) != 0u && ctrl != RB_OTG_OFF_VALUE) ? 1u : 0u;
}

/* OTG1 timing -> active size, viewport and pitch. Returns RB_P1_OK or NOTIMING.
 * The blanking words hold start and end in two 13-bit halves; rb_otg_lo/hi take
 * the span, so the field order is not assumed (rb_otg.h). */
static inline uint32_t rb_pipe1_geom(const struct rb_pipe1_in *in, struct rb_pipe1_geom *g) {
    const uint32_t htot = in->htot & RB_OTG_TOTAL_MASK;
    const uint32_t vtot = in->vtot & RB_OTG_TOTAL_MASK;
    const uint32_t hact = rb_otg_hi(in->hblank) - rb_otg_lo(in->hblank);
    const uint32_t vact = rb_otg_hi(in->vblank) - rb_otg_lo(in->vblank);

    g->hact = 0u; g->vact = 0u; g->viewport = 0u; g->pitch_m1 = 0u; g->measured = 0u;
    g->hblank = in->hblank; g->vblank = in->vblank;
    if (!htot || !vtot) return RB_P1_W_NOTIMING;
    if (!hact || !vact || hact >= htot || vact >= vtot) return RB_P1_W_NOTIMING;
    if (hact > 0x3fffu || vact > 0x3fffu) return RB_P1_W_NOTIMING;
    if (rb_otg_hi(in->hsync) == rb_otg_lo(in->hsync)) return RB_P1_W_NOTIMING;
    if (rb_otg_hi(in->vsync) == rb_otg_lo(in->vsync)) return RB_P1_W_NOTIMING;

    g->hact = hact;
    g->vact = vact;
    g->viewport = (vact << 16) | hact;
    g->pitch_m1 = hact - 1u;
    g->measured = (hact == RB_PIPE1_MEAS_W && vact == RB_PIPE1_MEAS_H) ? 1u : 0u;
    return RB_P1_OK;
}

/* 1 when a size beyond the measured 720p is armed. */
static inline uint32_t rb_pipe1_big_ok(uint32_t w, uint32_t h, uint32_t cfg1080, uint32_t cfg1440) {
    if (cfg1080 && w == RB_PIPE1_BIG_W && h == RB_PIPE1_BIG_H) return 1u;
    if (cfg1440 && w == RB_PIPE1_QHD_W && h == RB_PIPE1_QHD_H) return 1u;
    return 0u;
}

/* The whole gate, in order. g is filled whenever the timing parsed. */
static inline uint32_t rb_pipe1_preflight(const struct rb_pipe1_in *in, struct rb_pipe1_geom *g,
                                         uint32_t owned) {
    uint32_t why;
    if (!in->armed) return RB_P1_W_DISARMED;
    if (!in->live) return RB_P1_W_NOLIVE;
    if (!in->enc_ok) return RB_P1_W_NOENC;
    if (!rb_pipe1_otg_on(in->otg_ctrl)) return RB_P1_W_NOMONITOR;
    why = rb_pipe1_geom(in, g);
    if (why != RB_P1_OK) return why;
    /* 720p is always supported; 1920x1080 under -rbgpu1080, 2560x1440 under -rbgpu1440. */
    if (!g->measured) {
        if (!rb_pipe1_big_ok(g->hact, g->vact, in->cfg1080, in->cfg1440)) return RB_P1_W_NOMEASURED;
        g->measured = 1u;
    }
    /* A pipe we brought up (owned) may have been reset by sleep or a modeset: its viewport
     * is then re-applied, not treated as someone else's. */
    if (!owned && in->hubp1_vp != 0u && in->hubp1_vp != g->viewport) return RB_P1_W_BUSY;
    return RB_P1_OK;
}

/* 1 when a bring-up we made is no longer on the pipe: any non-OK preflight (monitor off
 * after sleep, live self gone, mode changed), HUBP1 holding another viewport, or DET1
 * off. The kext then drops to stage 0 with force set and re-applies on the next OK
 * refresh. up is 1 once we have written or adopted pipe 1 (sticky). */
static inline uint32_t rb_pipe1_lost(uint32_t up, uint32_t why, const struct rb_pipe1_in *in,
                                     const struct rb_pipe1_geom *g) {
    if (!up) return 0u;
    if (why != RB_P1_OK) return 1u;
    return (in->hubp1_vp != g->viewport || in->hubp1_pitch != g->pitch_m1 || in->det1 == 0u) ? 1u : 0u;
}

/* 1 when the bring-up stage has to run: pipe 1 has no viewport or no DET1 buffer.
 * A pipe that already shows our viewport with DET1 set is left alone (no write). */
static inline uint32_t rb_pipe1_stage1_needed(const struct rb_pipe1_in *in) {
    return (in->hubp1_vp == 0u || in->det1 == 0u) ? 1u : 0u;
}

/* 3bnd-ds: partial loss. rb_pipe1_lost sees viewport, pitch and DET1 only. The MPCC1 top
 * select, the MPC_OUT1 mux and the two surface format words can be cleared with those three
 * intact, and then the pipe scans nothing we chose (black with the address right). Each is
 * compared with the readback taken right after our own write (the base), not with a fixed
 * value: the other bits of these words are not known (rb_pipe1.h, the field layouts note),
 * so a fixed compare could fight the hardware forever. Any word off its base re-applies the
 * bring-up, which restores all of it. RB_PIPE1_PART_MAX re-applies per boot, then it stops
 * and says so (p1_part_cap), so a word that never holds cannot loop the refresh. */
#define RB_P1_MPC_OUT1     0x9584u     /* MPC_OUT1_MUX, written by stage 1 */
#define RB_PIPE1_PART_MAX  8u

#define RB_P1_PART_TOP     0x1u        /* bit in the mask: MPCC1_MPCC_TOP_SEL     */
#define RB_P1_PART_MUX     0x2u        /* bit: MPC_OUT1_MUX                        */
#define RB_P1_PART_FMT     0x4u        /* bit: HUBP1 DCSURF_SURFACE_CONFIG (0x3b81) */
#define RB_P1_PART_FMTDPP  0x8u        /* bit: CNVC surface pixel format (0x42fa)   */

struct rb_pipe1_base {
    uint32_t top, mux, fmt, fmt_dpp;
};

/* The mask of words that differ from their base: 0 when the pipe still holds our writes. */
static inline uint32_t rb_pipe1_part_lost(const struct rb_pipe1_base *base,
                                          const struct rb_pipe1_base *now) {
    uint32_t m = 0u;
    if (now->top != base->top)         m |= RB_P1_PART_TOP;
    if (now->mux != base->mux)         m |= RB_P1_PART_MUX;
    if (now->fmt != base->fmt)         m |= RB_P1_PART_FMT;
    if (now->fmt_dpp != base->fmt_dpp) m |= RB_P1_PART_FMTDPP;
    return m;
}

/* What the refresh does with a mask: 0 nothing, 1 re-apply the bring-up (stage 0, force),
 * 2 the per-boot re-apply cap is used up (stop, report p1_part_cap). */
static inline uint32_t rb_pipe1_part_action(uint32_t mask, uint32_t done) {
    if (mask == 0u) return 0u;
    return done < RB_PIPE1_PART_MAX ? 1u : 2u;
}

#define RB_P1_PUT(d, v) do { if (n >= cap) return 0u; \
                             o[n].dw = (d); o[n].val = (v); n++; } while (0)

/* 3bnd-dx: the DSCL1 and VTG1 words that follow OTG1 directly. Measured on boot 751 (the
 * live readback at 1280x720 50 Hz, htot 1980, vtot 750): OTG1 H blank 0x01040604, V blank
 * 0x001902e9; DSCL1_OTG_H_BLANK = 0x01040604, DSCL1_OTG_V_BLANK = 0x001902e9 and VTG1_CONTROL
 * = 0x82e90000 (ENABLE bit 31, VCOUNT_INIT = the V blank start, rb_otg_hi = 745). The
 * measured stage-1 writes carry the same three values, so this derivation is the control.
 * Not wired into rb_pipe1_plan_stage1: the 1080p stage stays refused (DET1 and request size
 * are not derivable from the headers, journal 3bnd-dx). */
#define RB_P1_VTG_ENABLE  0x80000000u
struct rb_pipe1_otgw {
    uint32_t dscl_hblank, dscl_vblank, vtg_ctrl;
};
static inline void rb_pipe1_derive_otg(uint32_t hblank, uint32_t vblank,
                                       struct rb_pipe1_otgw *o) {
    o->dscl_hblank = hblank;
    o->dscl_vblank = vblank;
    o->vtg_ctrl    = RB_P1_VTG_ENABLE | ((rb_otg_hi(vblank) & 0x1fffu) << 16);
}

/* The bring-up writes, in order (pipe1_up.sh steps 1..4, plane2.sh for the rest).
 * Returns the count; 0 when the mode is not the measured one (refused, not scaled).
 * The HUBP1_CNTL pair is written twice on purpose: the second value is the final one
 * (journal 3bnd-bv). The MPC_OUT1 value is the later step-4 one, 0x4001 (plane2.sh
 * wrote 0x000b9001 first and step 4 overwrote it). */
static inline uint32_t rb_pipe1_plan_stage1(const struct rb_pipe1_geom *g,
                                            struct rb_pipe1_w *o, uint32_t cap) {
    uint32_t n = 0u;
    if (!g->measured) return 0u;
    /* 3bnd-dy: the 1920x1080 blank words come from OTG1 (the derivation above); 720p keeps the
     * measured constants, which the same derivation reproduces for 720p50 (rb_pipe1_derive_otg). */
    struct rb_pipe1_otgw ot;
    uint32_t dsh = 0x01040604u, dsv = 0x001902e9u, vtg = 0x82e90000u;
    if (g->hact != RB_PIPE1_MEAS_W) {
        rb_pipe1_derive_otg(g->hblank, g->vblank, &ot);
        dsh = ot.dscl_hblank; dsv = ot.dscl_vblank; vtg = ot.vtg_ctrl;
    }
    RB_P1_PUT(RB_P1_DET1, 3u);
    RB_P1_PUT(0x4326u, 1u);          RB_P1_PUT(0x4328u, 1u);
    RB_P1_PUT(0x4329u, 0x01110111u); RB_P1_PUT(0x432bu, 0x01000000u);
    RB_P1_PUT(0x432fu, 0x01000000u); RB_P1_PUT(0x4337u, 0x100u);
    RB_P1_PUT(0x433au, dsh); RB_P1_PUT(0x433bu, dsv);
    RB_P1_PUT(0x3b90u, 0x700001u);   RB_P1_PUT(0x42f0u, 0x70000010u);
    RB_P1_PUT(0x3bd1u, 0x3d0000u);   RB_P1_PUT(0x3bd2u, 0x3d07ffu);
    RB_P1_PUT(RB_P1_HUBP1_PITCH, g->pitch_m1);
    RB_P1_PUT(RB_P1_HUBP1_VP, g->viewport);
    RB_P1_PUT(0x433du, g->viewport); RB_P1_PUT(0x433eu, g->viewport);
    RB_P1_PUT(0x3b8du, 0x055d0300u); RB_P1_PUT(0x42fbu, 0x24000000u);
    RB_P1_PUT(0x3b8fu, 0x84001011u); RB_P1_PUT(0x3b8fu, 0x1010u);
    RB_P1_PUT(0x9023u, 0xffff0461u); RB_P1_PUT(0x9584u, 0x4001u);
    RB_P1_PUT(0x39eeu, vtg); RB_P1_PUT(0x4d6eu, 0x40u);
    RB_P1_PUT(0x9022u, 1u);          RB_P1_PUT(RB_P1_MPCC1_TOP, 1u);
    return n;
}
#undef RB_P1_PUT

/* Is this address a surface pipe 1 can scan? Refuses rather than guesses. The frame
 * is hact x vact x 4 bytes, linear, from lo. hi must equal the carve-out high dword
 * the kext reads from pipe 0 (RB_P1_HUBP0_HI): same aperture, same carve-out. */
/* 3bnd-ey: the same checks for a frame of any size (bytes). The geometry form below and the
 * RBLayers resolver (rb_layers.h, every IOSurface size) both use it. */
static inline uint32_t rb_pipe1_addr_frame(uint32_t lo, uint32_t hi, uint32_t carve_hi,
                                           uint64_t size) {
    uint64_t end;
    if (lo == 0u || hi == 0u) return RB_P1_A_ZERO;
    if ((lo & (RB_PIPE1_ALIGN - 1u)) != 0u) return RB_P1_A_ALIGN;
    if (carve_hi == 0u || hi != carve_hi) return RB_P1_A_HI;
    end = (uint64_t)lo + size;
    if (lo >= rb_pipe1_vram_end || end > rb_pipe1_vram_end) return RB_P1_A_RANGE;
    return RB_P1_A_OK;
}

static inline uint32_t rb_pipe1_addr_check(uint32_t lo, uint32_t hi, uint32_t carve_hi,
                                           const struct rb_pipe1_geom *g) {
    if (!g->measured) return RB_P1_A_NONE;
    return rb_pipe1_addr_frame(lo, hi, carve_hi,
                               (uint64_t)g->hact * RB_PIPE1_BPP * (uint64_t)g->vact);
}

/* 1 when the surface must be written now: the source address passed the check and
 * differs from what HUBP1 holds. A failed check never writes. */
static inline uint32_t rb_pipe1_follow(uint32_t addr_code, uint32_t lo, uint32_t hi,
                                       uint32_t cur_lo, uint32_t cur_hi) {
    if (addr_code != RB_P1_A_OK) return 0u;
    return (lo != cur_lo || hi != cur_hi) ? 1u : 0u;
}

/* The surface writes: high dword first, then low (the pipe1_up.sh order). The MPCC1
 * top select is added once, on the first surface write, as in pipe1_up.sh step 7. */
static inline uint32_t rb_pipe1_plan_surface(uint32_t lo, uint32_t hi, uint32_t first,
                                             struct rb_pipe1_w *o, uint32_t cap) {
    uint32_t n = 0u;
    if (cap < 3u) return 0u;
    o[n].dw = RB_P1_HUBP1_HI; o[n].val = hi; n++;
    o[n].dw = RB_P1_HUBP1_LO; o[n].val = lo; n++;
    if (first) { o[n].dw = RB_P1_MPCC1_TOP; o[n].val = 1u; n++; }
    return n;
}

/* 3bnd-dm: the surface format and the source verdict. The format words take 0xa for
 * ARGB2101010 linear (the 3bnd-dh recipe value; NOT yet measured under a pipe-1 surface).
 * Pitch is the HUBP1 pitch word already written by plan_stage1 (pitch_m1). A source is
 * accepted only when every check passes: the pixel format is 'l10r', the tiling is known
 * and linear, the row stride is hact * 4, and the address passes rb_pipe1_addr_check. */
#define RB_P1_FMT_DPP      0x42fau
#define RB_P1_FMT_HUBP     0x3b81u
#define RB_P1_FMT_VAL      0xau        /* ARGB2101010 = 'l10r' (pattern-measured 720p, journal 3bnd-dh/dv) */
#define RB_P1_FMT_BGRA     0x8u        /* ARGB8888 = 'BGRA' (3bnd-eo). Evidence: pipe-0 HUBP0_SURFACE_CONFIG
                                        * 0x08 on macOS's ARGB8888 scanout (journal 2os), and the pipe-1
                                        * readback 8 under the DAL's own 8-bit 1920x1080 scanout (boot 762,
                                        * p1_fmt 8, journal 3bnd-eo). Not a pattern measurement. */
/* 3bnd-ev: the vertical flip OR'd into the HUBP1 format word by the follower. A WindowServer
 * surface is stored bottom-up; ROTATION_ANGLE 180 (bits 9:8 = 2, 0x200) with H_MIRROR_EN (bit 10,
 * 0x400) shows it upright (rotate-180 + horizontal mirror == vertical flip). Live proof: boot 769,
 * HUBP1 DCSURF_SURFACE_CONFIG 0x608 (journal 3bnd-ev). Header: dcn_3_1_2_sh_mask.h. */
#define RB_P1_FMT_VFLIP    0x600u
#define RB_PIPE1_PIXFMT    0x6c313072u   /* 'l10r' IOSurface pixel format (3bnd-dj) */
#define RB_PIPE1_PIXFMT_BGRA 0x42475241u /* 'BGRA' IOSurface pixel format, 8-bit (3bnd-eo) */

enum rb_pipe1_src {
    RB_P1_S_OK     = 0,
    RB_P1_S_FORMAT = 1,   /* not 'l10r'                                   */
    RB_P1_S_TILED  = 2,   /* tiling unknown or not linear                 */
    RB_P1_S_PITCH  = 3,   /* row stride is not hact * 4                   */
    RB_P1_S_ADDR   = 4    /* rb_pipe1_addr_check refused (see its code)   */
};

static inline uint32_t rb_pipe1_src_verdict(uint32_t pixfmt, uint32_t tile_known, uint32_t tiled,
                                            uint32_t bpr, uint32_t lo, uint32_t hi,
                                            uint32_t carve_hi, const struct rb_pipe1_geom *g) {
    if (pixfmt != RB_PIPE1_PIXFMT) return RB_P1_S_FORMAT;
    if (!tile_known || tiled) return RB_P1_S_TILED;
    if (!g->measured || bpr != g->hact * RB_PIPE1_BPP) return RB_P1_S_PITCH;
    if (rb_pipe1_addr_check(lo, hi, carve_hi, g) != RB_P1_A_OK) return RB_P1_S_ADDR;
    return RB_P1_S_OK;
}

/* The two format writes, in order. Returns the count (2), or 0 when the cap is short. */
static inline uint32_t rb_pipe1_plan_fmt(struct rb_pipe1_w *o, uint32_t cap) {
    if (cap < 2u) return 0u;
    o[0].dw = RB_P1_FMT_DPP;  o[0].val = RB_P1_FMT_VAL;
    o[1].dw = RB_P1_FMT_HUBP; o[1].val = RB_P1_FMT_VAL;
    return 2u;
}

/* Only the readbacks that are exact are verified. The rest are published (rule 20)
 * and not checked: HUBP1_CNTL and DET1 read back with other bits set (0x303, 0xf1012). */
static inline int rb_pipe1_exact(uint32_t dw) {
    return dw == RB_P1_HUBP1_VP || dw == RB_P1_HUBP1_PITCH ||
           dw == RB_P1_HUBP1_LO || dw == RB_P1_HUBP1_HI;
}


#endif /* RB_PIPE1_H */
