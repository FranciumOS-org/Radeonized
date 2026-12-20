/* follow_test.c: 3bnd-dr - the HUBP1 newest-buffer follow, pure logic (src/common/rb_follow.h).
 *
 * Each guard has a case in which that guard is the only one failing, so a break of that guard
 * flips exactly that case (rule 48). The chain values are the 3bnd-dp measurements: segment
 * 0xf4_10385000, alloc 0x384000, mask 0xfff, carve-out high 0xf4. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_follow.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL follow: %s\n", what); fails++; }
}

static struct rb_fo_fmt ffm(uint32_t val, uint32_t cur, uint32_t need) {
    struct rb_fo_fmt f;
    f.val = val; f.cur = cur; f.need = need;
    return f;
}

static struct rb_pipe1_geom measured(void) {
    struct rb_pipe1_geom g;
    g.hact = 1280u; g.vact = 720u; g.viewport = 0x02d00500u; g.pitch_m1 = 0x4ffu; g.measured = 1u;
    return g;
}

static void case_stage_note_newest(void) {
    struct rb_fo_cand c[RB_FO_N];
    uint64_t gseq = 0;
    uint32_t sa, sb, k;
    memset(c, 0, sizeof c);
    sa = rb_fo_stage(c, RB_FO_N, 0xffffff9043b3f500ull, 0xffffff7fa9213618ull, RB_FO_PIXFMT, 5120u, 1280u, 720u);
    sb = rb_fo_stage(c, RB_FO_N, 0xffffff9043b3fb00ull, 0xffffff7fa9213618ull, RB_FO_PIXFMT, 5120u, 1280u, 720u);
    ck(sa == 0u && sb == 1u, "stage: first two candidates take slots 0 and 1");
    ck(rb_fo_stage(c, RB_FO_N, 0, 0, RB_FO_PIXFMT, 5120u, 1280u, 720u) == RB_FO_N, "stage: res 0 is never staged");
    ck(rb_fo_newest(c, RB_FO_N) == 0u || c[0].seq == c[1].seq, "newest: nothing completed yet (both 0)");
    ck(rb_fo_note(c, RB_FO_N, &gseq, 0xffffff9043b3f500ull) == 1u, "note: held candidate A is noted");
    ck(rb_fo_note(c, RB_FO_N, &gseq, 0xffffff9043b3fb00ull) == 1u, "note: held candidate B is noted");
    ck(rb_fo_newest(c, RB_FO_N) == 1u, "newest: the later completion (B) wins");
    ck(rb_fo_note(c, RB_FO_N, &gseq, 0xffffff9043b3f500ull) == 1u, "note: A again");
    ck(rb_fo_newest(c, RB_FO_N) == 0u, "newest: A completed last, so A wins");
    ck(rb_fo_note(c, RB_FO_N, &gseq, 0xffffff9043b40000ull) == 0u, "note: a non-candidate is not counted");
    ck(gseq == 3u, "note: a non-candidate does not advance the sequence");
    ck(c[0].ncomp == 2u && c[1].ncomp == 1u, "note: per-candidate counts");
    /* restaging the same pointer is a new resource: its sequence restarts */
    k = rb_fo_stage(c, RB_FO_N, 0xffffff9043b3f500ull, 0xffffff7fa9213618ull, RB_FO_PIXFMT, 5120u, 1280u, 720u);
    ck(k == 0u && c[0].seq == 0u && c[0].ncomp == 0u, "stage: a reused pointer restarts its sequence");
    ck(rb_fo_newest(c, RB_FO_N) == 1u, "newest: after a restage the other candidate (B) is newest");
}

static void case_ring_full(void) {
    struct rb_fo_cand c[RB_FO_N];
    uint64_t gseq = 0, r;
    uint32_t i;
    memset(c, 0, sizeof c);
    for (i = 0u; i < RB_FO_N; i++) {
        r = 0x1000ull * (i + 1u);
        rb_fo_stage(c, RB_FO_N, r, 1u, RB_FO_PIXFMT, 5120u, 1280u, 720u);
        rb_fo_note(c, RB_FO_N, &gseq, r);
    }
    /* all slots held, seq 1..8. A ninth staged pointer replaces the least recent (slot 0, seq 1). */
    ck(rb_fo_stage(c, RB_FO_N, 0x9000ull, 1u, RB_FO_PIXFMT, 5120u, 1280u, 720u) == 0u,
       "ring: a full list replaces the least recently completed slot");
    ck(c[0].res == 0x9000ull, "ring: the replaced slot holds the new pointer");
    ck(rb_fo_newest(c, RB_FO_N) == 7u, "ring: newest is still the last completed (slot 7)");
}

static void case_shape(void) {
    ck(rb_fo_shape(RB_FO_PIXFMT, 5120u, 1280u, 720u, 1280u, 720u) == RB_FO_OK, "shape: l10r 1280x720 pitch 5120 passes");
    ck(rb_fo_shape(0x42475241u, 5120u, 1280u, 720u, 1280u, 720u) == RB_FO_W_FMT, "shape: ARGB8 is refused (format)");
    ck(rb_fo_shape(RB_FO_PIXFMT, 7680u, 1920u, 1080u, 1280u, 720u) == RB_FO_W_SIZE, "shape: laptop size refused");
    ck(rb_fo_shape(RB_FO_PIXFMT, 5376u, 1280u, 720u, 1280u, 720u) == RB_FO_W_PITCH, "shape: padded pitch refused");
    ck(rb_fo_shape(RB_FO_PIXFMT_BGRA, 5120u, 1280u, 720u, 1280u, 720u) == RB_FO_W_FMT, "shape eo: BGRA 1280x720 is refused (720p stays l10r)");
    ck(rb_fo_shape(RB_FO_PIXFMT_BGRA, 4096u, 1024u, 768u, 1024u, 768u) == RB_FO_W_FMT, "shape eo: BGRA at 1024x768 is refused");
    ck(rb_fo_shape(0x31323334u, 5120u, 1280u, 720u, 1280u, 720u) == RB_FO_W_FMT, "shape eo: an unknown format is refused");
}

/* 3bnd-eo: 'BGRA' (8-bit, ARGB8888 in DCN) is a candidate at 1920x1080 only. The format word
 * is 0xa for l10r and 0x8 for BGRA (rb_fo_fmt_val); any other format has none. */
static void case_fmt(void) {
    struct rb_pipe1_geom g = measured();
    struct rb_fo_fmt f;
    struct rb_pipe1_w o[RB_PIPE1_MAX];
    uint32_t n, lo = 0, hi = 0;
    const uint64_t f1080 = 1920ull * 1080ull * 4ull;
    ck(rb_fo_fmt_val(RB_FO_PIXFMT) == 0xau, "eo val: l10r is word 0xa");
    ck(rb_fo_fmt_val(RB_FO_PIXFMT_BGRA) == 0x8u, "eo val: BGRA is word 0x8");
    ck(rb_fo_fmt_val(0x31323334u) == 0u, "eo val: an unknown format has no word");
    /* shape: BGRA 1920x1080 passes at 1080p; wrong pitch and wrong OTG1 size are still refused */
    ck(rb_fo_shape(RB_FO_PIXFMT_BGRA, 7680u, 1920u, 1080u, 1920u, 1080u) == RB_FO_OK,
       "eo shape: BGRA 1920x1080 pitch 7680 passes when OTG1 is 1920x1080");
    ck(rb_fo_shape(RB_FO_PIXFMT_BGRA, 7680u, 1920u, 1080u, 1280u, 720u) == RB_FO_W_FMT,
       "eo shape: BGRA 1920x1080 is refused when OTG1 is 1280x720");
    ck(rb_fo_shape(RB_FO_PIXFMT_BGRA, 8192u, 1920u, 1080u, 1920u, 1080u) == RB_FO_W_PITCH,
       "eo shape: BGRA with a padded pitch is refused");
    /* chain: a BGRA candidate at 1080p with the frame size and a carve-out segment passes */
    memset(&g, 0, sizeof g);
    g.hact = 1920u; g.vact = 1080u; g.measured = 1u;
    ck(rb_fo_chain(f1080, 0xfffull, 0xf400100000ull, 0xf4u, &g, RB_FO_PIXFMT_BGRA, 7680u, 1920u, 1080u, &lo, &hi) == RB_FO_OK,
       "eo chain: BGRA 1920x1080 passes at OTG1 1080p");
    ck(rb_fo_chain(f1080, 0xfffull, 0xf400100000ull, 0xf4u, &g, RB_FO_PIXFMT_BGRA, 7680u, 1920u, 1080u, &lo, &hi) == RB_FO_OK
       && lo == 0x00100000u && hi == 0xf4u, "eo chain: BGRA keeps the segment address");
    g.hact = 1280u; g.vact = 720u;
    ck(rb_fo_chain(0x384000ull, 0xfffull, 0xf400100000ull, 0xf4u, &g, RB_FO_PIXFMT_BGRA, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_FMT,
       "eo chain: BGRA at OTG1 720p is refused");
    /* the format pair: a BGRA candidate at the same address after an l10r one is rewritten */
    f = ffm(0x8u, 0xau, 0u);
    n = rb_fo_plan(0x12ffa000u, 0xf4u, 0x12ffa000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX);
    ck(n == 2u && o[0].dw == 0x42fau && o[0].val == 0x8u && o[1].dw == 0x3b81u && o[1].val == 0x8u,
       "eo plan: a switch to BGRA at the same address rewrites both format words to 8");
    f = ffm(0x8u, 0x8u, 0u);
    ck(rb_fo_plan(0x12ffa000u, 0xf4u, 0x12ffa000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX) == 0u,
       "eo plan: BGRA already written at the same address writes nothing");
    f = ffm(0xau, 0x8u, 0u);
    n = rb_fo_plan(0x12ffa000u, 0xf4u, 0x12ffa000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX);
    ck(n == 2u && o[0].val == 0xau && o[1].val == 0xau, "eo plan: a switch back to l10r rewrites both words to 0xa");
    f = ffm(0x8u, 0x8u, 0u);
    n = rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX);
    ck(n == 4u && o[0].val == 0x8u && o[1].val == 0x8u && o[2].dw == 0x3ba7u,
       "eo plan: a new BGRA segment writes the pair with the surface (format, format, hi, lo)");
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0x8u, 0u, 0u }) == 1u, "eo stale: never written is stale");
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0x8u, 0x8u, 0u }) == 0u, "eo stale: the same word is not stale");
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0x8u, 0x8u, 1u }) == 1u, "eo stale: a forced pair is stale");
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0x8u, 0xau, 0u }) == 1u, "eo stale: another candidate's word is stale");
    ck(rb_fo_plan_word(o, n, 0x3b81u) == 0x8u && rb_fo_plan_word(o, n, 0x42fau) == 0x8u
       && rb_fo_plan_word(o, n, 0x9020u) == 0u, "eo plan word: reads the format words, 0 when absent");
}

static void case_chain(void) {
    struct rb_pipe1_geom g = measured();
    uint32_t lo = 0, hi = 0;
    const uint64_t frame = 0x384000ull, mask = 0xfffull, seg = 0xf410385000ull;
    ck(rb_fo_chain(frame, mask, seg, 0xf4u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_OK,
       "chain: the measured segment passes");
    ck(lo == 0x10385000u && hi == 0xf4u, "chain: lo and hi are the segment address");
    ck(rb_fo_chain(0x383000ull, mask, seg, 0xf4u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_SIZE,
       "guard size: a short allocation is refused");
    ck(rb_fo_chain(frame, 0xffull, seg, 0xf4u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_SEG,
       "guard mask: a non-page segment is refused");
    ck(rb_fo_chain(frame, mask, 0ull, 0xf4u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_SEG,
       "guard seg zero: no segment is refused");
    ck(rb_fo_chain(frame, mask, 0xf510385000ull, 0xf4u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_SEG,
       "guard seg hi: a high dword other than the carve-out is refused");
    ck(rb_fo_chain(frame, mask, seg, 0u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_SEG,
       "guard carve: an unknown carve-out high dword is refused");
    ck(rb_fo_chain(frame, mask, 0xf410385100ull, 0xf4u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_ADDR,
       "guard align: an unaligned segment is refused");
    ck(rb_fo_chain(frame, mask, 0xf41fff0000ull, 0xf4u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_ADDR,
       "guard range: a frame past the carve-out end is refused");
    ck(rb_fo_chain(frame, mask, seg, 0xf4u, &g, 0x42475241u, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_FMT,
       "guard fmt: a non-l10r candidate is refused");
    {
        struct rb_pipe1_geom off = g;
        off.measured = 0u;
        ck(rb_fo_chain(frame, mask, seg, 0xf4u, &off, RB_FO_PIXFMT, 5120u, 1280u, 720u, &lo, &hi) == RB_FO_W_NOPIPE,
           "guard measured: an unmeasured mode is refused");
    }
}

static void case_stale(void) {
    ck(rb_fo_stale(1u, 2u, 0x384000ull, 0x384000ull) == 1u, "stale: a changed vtable drops the candidate");
    ck(rb_fo_stale(1u, 1u, 0x380000ull, 0x384000ull) == 1u, "stale: a reused allocation drops the candidate");
    ck(rb_fo_stale(1u, 1u, 0x384000ull, 0x384000ull) == 0u, "stale: the same class and frame size is kept");
}

static void case_plan(void) {
    struct rb_pipe1_w o[RB_PIPE1_MAX];
    struct rb_fo_fmt L, L_need;
    uint32_t n, i;
    L = ffm(RB_P1_FMT_VAL, RB_P1_FMT_VAL, 0u);
    L_need = ffm(RB_P1_FMT_VAL, RB_P1_FMT_VAL, 1u);
    /* no change, no pitch fault, no format need: nothing written */
    ck(rb_fo_plan(0x10385000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &L, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX) == 0u,
       "plan: a segment already on HUBP1 writes nothing");
    /* a new segment: format pair, pitch unchanged (not written), hi then lo */
    n = rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &L, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX);
    ck(n == 4u, "plan: a new segment writes format, hi and lo");
    ck(n == 4u && o[0].dw == 0x42fau && o[1].dw == 0x3b81u && o[2].dw == 0x3ba7u && o[3].dw == 0x3ba6u,
       "plan: the order is format, format, hi, lo");
    ck(n == 4u && o[3].val == 0x12ffa000u && o[2].val == 0xf4u, "plan: the values are the segment");
    /* the first surface write adds the MPCC top, as pipe1_up.sh step 7 */
    n = rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 1u, &L, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX);
    ck(n == 5u && o[4].dw == 0x9020u && o[4].val == 1u, "plan: the first surface write adds MPCC top");
    /* pitch lost after sleep: pitch only */
    n = rb_fo_plan(0x10385000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &L, 0x4ffu, 0x77fu, o, RB_PIPE1_MAX);
    ck(n == 1u && o[0].dw == 0x3ba3u && o[0].val == 0x4ffu, "plan: a reset pitch is restored alone");
    /* format marked lost, surface unchanged: format pair only */
    n = rb_fo_plan(0x10385000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &L_need, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX);
    ck(n == 2u && o[0].dw == 0x42fau && o[1].dw == 0x3b81u, "plan: a lost format is restored alone");
    /* cap short: nothing written rather than a partial sequence */
    ck(rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 1u, &L, 0x4ffu, 0x4ffu, o, 3u) == 0u,
       "plan: a short buffer writes nothing");
    /* every planned dword is in the pipe-1 table, and no pipe-0 dword is planned */
    n = rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 1u, &L_need, 0x4ffu, 0x77fu, o, RB_PIPE1_MAX);
    for (i = 0u; i < n; i++) {
        ck(rb_pipe1_dw_ok(o[i].dw) == 1, "plan: every planned dword is in the pipe-1 table");
        ck(o[i].dw != 0x3aca && o[i].dw != 0x3acb && o[i].dw != 0x3ac8u, "plan: no pipe-0 dword is planned");
    }
    ck(rb_pipe1_dw_ok(0x3acbu) == 0 && rb_pipe1_dw_ok(0x3aca) == 0, "plan: pipe-0 address dwords are not in the table");
}

static void case_arm(void) {
    ck(rb_fo_arm(0u, 1u, 0u, 1u) == RB_FO_W_DISARMED, "arm: no -rbgpufollow is disarmed");
    ck(rb_fo_arm(1u, 0u, 0u, 1u) == RB_FO_W_DISARMED, "arm: no -rbgpupipe1 is disarmed");
    ck(rb_fo_arm(1u, 1u, 1u, 1u) == RB_FO_W_DISARMED, "arm: a stock boot is disarmed");
    ck(rb_fo_arm(1u, 1u, 0u, 0u) == RB_FO_W_NOROUTE, "arm: no complete route is reported as such");
    ck(rb_fo_arm(1u, 1u, 0u, 1u) == RB_FO_OK, "arm: all conditions met");
}

static void case_dial(void) {
    uint32_t disarm = 0u;
    ck(rb_fo_dial(&disarm, 1u, 0u) == 0u && disarm == 1u, "dial: 0 disarms");
    ck(rb_fo_dial(&disarm, 1u, 1u) == 0u && disarm == 0u, "dial: 1 re-arms when routed");
    disarm = 1u;
    ck(rb_fo_dial(&disarm, 0u, 1u) == 1u && disarm == 1u, "dial: 1 is refused when not routed");
    ck(rb_fo_dial(&disarm, 1u, 7u) == 1u, "dial: other values are refused");
}

static void case_prologue(void) {
    static const uint8_t good[5] = { 0x55u, 0x48u, 0x89u, 0xe5u, 0x53u };
    static const uint8_t bad[5] = { 0x55u, 0x48u, 0x89u, 0xe4u, 0x53u };
    ck(rb_fo_prologue_ok(good) == 1, "prologue: push rbp; mov rbp,rsp passes");
    ck(rb_fo_prologue_ok(bad) == 0, "prologue: a different mov is refused");
    ck(rb_fo_prologue_ok(0) == 0, "prologue: NULL is refused");
}

static void case_newest_empty(void) {
    struct rb_fo_cand c[RB_FO_N];
    memset(c, 0, sizeof c);
    ck(rb_fo_newest(c, RB_FO_N) == RB_FO_N, "newest: no candidate gives none");
}


/* 3bnd-dy: the 1920x1080 follow. Want = OTG1 size; the candidate must match it, and a size
 * outside {1280x720, 1920x1080} is refused whatever the want. */
static void case_big(void) {
    const uint64_t f1080 = 1920ull * 1080ull * 4ull;   /* 0x7e9000 */
    struct rb_pipe1_geom g;
    ck(rb_fo_shape(RB_FO_PIXFMT, 7680u, 1920u, 1080u, 1920u, 1080u) == RB_FO_OK,
       "big shape: l10r 1920x1080 pitch 7680 passes when OTG1 is 1920x1080");
    ck(rb_fo_shape(RB_FO_PIXFMT, 7680u, 1920u, 1080u, 1280u, 720u) == RB_FO_W_SIZE,
       "big shape: 1920x1080 candidate refused when OTG1 is 1280x720");
    ck(rb_fo_shape(RB_FO_PIXFMT, 5120u, 1280u, 720u, 1920u, 1080u) == RB_FO_W_SIZE,
       "big shape: 1280x720 candidate refused when OTG1 is 1920x1080");
    ck(rb_fo_shape(RB_FO_PIXFMT, 5376u, 1920u, 1080u, 1920u, 1080u) == RB_FO_W_PITCH,
       "big shape: padded pitch refused at 1920");
    ck(rb_fo_shape(RB_FO_PIXFMT, 4096u, 1024u, 768u, 1024u, 768u) == RB_FO_W_SIZE,
       "big shape: 1024x768 is not a supported size");
    ck(rb_fo_stale(1u, 1u, f1080, f1080) == 0u, "big stale: 1920x1080 frame kept");
    ck(rb_fo_stale(1u, 1u, 0x384000ull, f1080) == 1u, "big stale: 720p allocation dropped at 1080");
    /* chain: a 1920x1080 candidate against a 1920x1080 geometry (measured via the big gate) */
    memset(&g, 0, sizeof g);
    g.hact = 1920u; g.vact = 1080u; g.measured = 1u;
    ck(rb_fo_chain(f1080, 0xfffull, 0xf400100000ull, 0xf4u, &g, RB_FO_PIXFMT, 7680u, 1920u, 1080u,
                   &(uint32_t){0}, &(uint32_t){0}) == RB_FO_OK,
       "big chain: 1920x1080 candidate with the frame size passes");
    ck(rb_fo_chain(0x384000ull, 0xfffull, 0xf400100000ull, 0xf4u, &g, RB_FO_PIXFMT, 5120u, 1280u, 720u,
                   &(uint32_t){0}, &(uint32_t){0}) == RB_FO_W_SIZE,
       "big chain: 720p candidate refused against a 1080p OTG1");
}

/* 3bnd-el: a 1920x1080 candidate is staged while the OTG1 size is 720p, is kept (not dropped as
 * stale) and is followed only when the OTG1 size is 1920x1080. */
static void case_el(void) {
    const uint64_t f1080 = 1920ull * 1080ull * 4ull;
    const uint64_t f720 = 1280ull * 720ull * 4ull;
    struct rb_fo_cand c[RB_FO_N];
    uint64_t gseq = 0;
    uint32_t s1080, s720, best;
    memset(c, 0, sizeof c);
    /* staged without any want: the shape is judged against the candidate's own size */
    ck(rb_fo_shape(RB_FO_PIXFMT, 7680u, 1920u, 1080u, 1920u, 1080u) == RB_FO_OK,
       "el shape: 1920x1080 l10r pitch 7680 is a candidate at its own size");
    s1080 = rb_fo_stage(c, RB_FO_N, 0xffffff9043b40000ull, 0xffffff7fa9213618ull, RB_FO_PIXFMT, 7680u, 1920u, 1080u);
    s720 = rb_fo_stage(c, RB_FO_N, 0xffffff9043b3f500ull, 0xffffff7fa9213618ull, RB_FO_PIXFMT, 5120u, 1280u, 720u);
    ck(s1080 < RB_FO_N && s720 < RB_FO_N && s1080 != s720, "el stage: both sizes take slots");
    rb_fo_note(c, RB_FO_N, &gseq, 0xffffff9043b40000ull);   /* 1080p completes first */
    rb_fo_note(c, RB_FO_N, &gseq, 0xffffff9043b3f500ull);   /* then 720p, so 720p is newest */
    ck(rb_fo_count_size(c, RB_FO_N, 1920u, 1080u) == 1u, "el count: one held 1920x1080 candidate");
    ck(rb_fo_count_size(c, RB_FO_N, 1280u, 720u) == 1u, "el count: one held 1280x720 candidate");
    /* at OTG1 720p the newest 720p candidate is followed; the newer 1080p one is not */
    best = rb_fo_newest_want(c, RB_FO_N, 1280u, 720u);
    ck(best == s720, "el newest: at 720p the 720p candidate is followed");
    ck(rb_fo_newest(c, RB_FO_N) == s720, "el newest: the unfiltered newest is the 720p one here");
    /* make the 1080p candidate the newest: at OTG1 720p it must still not be followed */
    rb_fo_note(c, RB_FO_N, &gseq, 0xffffff9043b40000ull);
    ck(rb_fo_newest(c, RB_FO_N) == s1080, "el newest: 1080p is now the unfiltered newest");
    ck(rb_fo_newest_want(c, RB_FO_N, 1280u, 720u) == s720,
       "el newest: at OTG1 720p a newer 1080p candidate is not followed");
    ck(rb_fo_newest_want(c, RB_FO_N, 1920u, 1080u) == s1080,
       "el newest: at OTG1 1080p the 1080p candidate is followed");
    ck(rb_fo_newest_want(c, RB_FO_N, 2560u, 1440u) == RB_FO_N,
       "el newest: no candidate of an unheld size gives none");
    /* stale is against the candidate's own frame: the 1080p one is kept at any OTG1 size */
    ck(rb_fo_stale_cand(&c[s1080], c[s1080].vt, f1080) == 0u,
       "el stale: a 1080p candidate with its own frame is kept while OTG1 is 720p");
    ck(rb_fo_stale_cand(&c[s720], c[s720].vt, f720) == 0u,
       "el stale: a 720p candidate with its own frame is kept");
    ck(rb_fo_stale_cand(&c[s1080], c[s1080].vt, f720) == 1u,
       "el stale: a 1080p candidate whose allocation is 720p is dropped");
    ck(rb_fo_stale_cand(&c[s1080], c[s1080].vt + 1u, f1080) == 1u,
       "el stale: a changed vtable drops a 1080p candidate");
}

int follow_tests(void) {
    const int before = fails;
    case_big();
    case_el();
    case_stage_note_newest();
    case_ring_full();
    case_newest_empty();
    case_shape();
    case_fmt();
    case_chain();
    case_stale();
    case_plan();
    case_arm();
    case_dial();
    case_prologue();
    if (fails == before) printf("follow: ok\n");
    return fails - before;
}

#ifdef FOLLOW_STANDALONE
int main(void) { return follow_tests() != 0; }
#endif
