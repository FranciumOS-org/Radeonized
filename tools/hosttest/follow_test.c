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
    f.val = val; f.cur = cur; f.need = need; f.flip = 0u;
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
    /* 3bnd-ht: 2560x1440 at its own size only; a smaller want refuses it */
    ck(rb_fo_shape(RB_FO_PIXFMT, 10240u, 2560u, 1440u, 2560u, 1440u) == RB_FO_OK, "shape: l10r 2560x1440 passes");
    ck(rb_fo_shape(RB_FO_PIXFMT_BGRA, 10240u, 2560u, 1440u, 2560u, 1440u) == RB_FO_OK, "shape: BGRA 1440p passes");
    ck(rb_fo_shape(RB_FO_PIXFMT, 10240u, 2560u, 1440u, 1920u, 1080u) == RB_FO_W_SIZE, "shape: 1440p refused on a 1080p want");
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
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0x8u, 0u, 0u, 0u }) == 1u, "eo stale: never written is stale");
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0x8u, 0x8u, 0u, 0u }) == 0u, "eo stale: the same word is not stale");
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0x8u, 0x8u, 1u, 0u }) == 1u, "eo stale: a forced pair is stale");
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0x8u, 0xau, 0u, 0u }) == 1u, "eo stale: another candidate's word is stale");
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

/* 3bnd-ep: the selection dials. Slots: 0 A (l10r, seq 1, addr X), 1 B (BGRA, seq 2, addr Y),
 * 2 C (l10r, seq 3, addr Z), 3 D (BGRA, seq 4, addr X: the same buffer as A), 4 G (l10r, seq 7,
 * addr Z: the same buffer as C), 5 E (l10r, seq 9, chain refused: W_SEG), 6 F (l10r 720p, seq 10).
 * Each expected value is worked out by hand in the comments. */
static void sel_put(struct rb_fo_cand *c, uint32_t i, uint32_t fmt, uint32_t w, uint32_t h, uint64_t seq) {
    memset(&c[i], 0, sizeof c[i]);
    c[i].used = 1u;
    c[i].res = 0x1000ull * (i + 1u);
    c[i].vt = 1u;
    c[i].fmt = fmt;
    c[i].w = w;
    c[i].h = h;
    c[i].bpr = w * 4u;
    c[i].seq = seq;
    c[i].ncomp = 1u;
}

static void case_sel(void) {
    struct rb_fo_cand c[RB_FO_N], c2[RB_FO_N], c3[RB_FO_N];
    uint32_t vc[RB_FO_N], vlo[RB_FO_N], vhi[RB_FO_N];
    uint32_t why = 99u, i;
    const uint32_t A = RB_FO_FMT_AUTO, L = RB_FO_FMT_L10R, B = RB_FO_FMT_BGRA;
    const uint32_t X = 0x10000000u, Y = 0x20000000u, Z = 0x30000000u;

    memset(c, 0, sizeof c);
    sel_put(c, 0, RB_FO_PIXFMT, 1920, 1080, 1);
    sel_put(c, 1, RB_FO_PIXFMT_BGRA, 1920, 1080, 2);
    sel_put(c, 2, RB_FO_PIXFMT, 1920, 1080, 3);
    sel_put(c, 3, RB_FO_PIXFMT_BGRA, 1920, 1080, 4);
    sel_put(c, 4, RB_FO_PIXFMT, 1920, 1080, 7);
    sel_put(c, 5, RB_FO_PIXFMT, 1920, 1080, 9);
    sel_put(c, 6, RB_FO_PIXFMT, 1280, 720, 10);
    for (i = 0u; i < RB_FO_N; i++) { vc[i] = RB_FO_OK; vlo[i] = 0u; vhi[i] = 0xf4u; }
    vlo[0] = X; vlo[1] = Y; vlo[2] = Z; vlo[3] = X; vlo[4] = Z; vlo[5] = 0x50000000u; vlo[6] = 0x60000000u;
    vc[5] = RB_FO_W_SEG;

    /* dials: 0..8 stored, 9 and up refused with the sel and fmt left as they were */
    {
        uint32_t s = 3u, f = 1u;
        ck(rb_fo_sel_dial(&s, 8u) == 0u && s == 8u, "sel dial: 8 (the ring size) is stored");
        ck(rb_fo_sel_dial(&s, 9u) == 1u && s == 8u, "sel dial: 9 is refused and sel stays 8");
        ck(rb_fo_fmt_dial(&f, 2u) == 0u && f == 2u, "fmt dial: 2 (bgra) is stored");
        ck(rb_fo_fmt_dial(&f, 3u) == 1u && f == 2u, "fmt dial: 3 is refused and fmt stays 2");
    }
    /* counts (distinct accepted segment addresses at 1920x1080): l10r A, C/G, not E: 2; BGRA B, D: 2 */
    ck(rb_fo_count_distinct(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, L) == 2u, "count: distinct l10r at 1080 is 2 (E refused, C and G share Z)");
    ck(rb_fo_count_distinct(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, B) == 2u, "count: distinct BGRA at 1080 is 2 (D shares X with A, but is BGRA)");
    ck(rb_fo_count_distinct(c, RB_FO_N, vc, vlo, vhi, 1280u, 720u, L) == 1u, "count: the 720p l10r F is 1 at the 720 size");
    ck(rb_fo_count_distinct(c, RB_FO_N, vc, vlo, vhi, 1280u, 720u, B) == 0u, "count: no BGRA at 720");

    /* sel 0, auto, 1080: the newest accepted l10r (G, seq 7) beats the newer BGRA D (seq 4) */
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 0u, &why) == 4u && why == RB_FO_OK,
       "sel0 auto 1080: the newest accepted l10r (G) is chosen over BGRA D");
    ck(vlo[4] == Z, "sel0 auto 1080: G's address is the segment Z");
    /* sel 0, bgra: the newest BGRA is D (seq 4), no preference */
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, B, 0u, &why) == 3u && why == RB_FO_OK,
       "sel0 bgra: the newest BGRA (D) is chosen");
    /* sel 0, l10r: the newest l10r is E (seq 9) and its chain verdict refuses: no fallback to G */
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, L, 0u, &why) == RB_FO_N && why == RB_FO_W_SEG,
       "sel0 l10r: the newest l10r (E) refuses on its own verdict, no fallback");
    /* sel k, auto, 1080: ranked G(7), D(4), B(2). C and A are not ranks (G and D are newer on their
     * addresses), E is not accepted. */
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 1u, &why) == 4u && why == RB_FO_OK,
       "sel1 auto 1080: the newest distinct accepted (G) is rank 1");
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 2u, &why) == 3u && why == RB_FO_OK,
       "sel2 auto 1080: rank 2 is D (C is the same buffer as G, so it is not a rank)");
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 3u, &why) == 1u && why == RB_FO_OK,
       "sel3 auto 1080: rank 3 is B (BGRA)");
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 4u, &why) == RB_FO_N && why == RB_FO_W_SELOOB,
       "sel4 auto 1080: only 3 distinct accepted, so rank 4 is refused (SELOOB)");
    /* fmt filter: l10r ranks G(7), A(1); C is G's buffer, E refused, D and B are not l10r */
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, L, 1u, &why) == 4u && why == RB_FO_OK,
       "sel1 l10r: rank 1 is G");
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, L, 2u, &why) == 0u && why == RB_FO_OK,
       "sel2 l10r: rank 2 is A (D is BGRA and does not hide A)");
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, L, 3u, &why) == RB_FO_N && why == RB_FO_W_SELOOB,
       "sel3 l10r: rank 3 is refused (two distinct l10r buffers)");
    /* fmt filter: bgra ranks D(4), B(2) */
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, B, 1u, &why) == 3u && why == RB_FO_OK,
       "sel1 bgra: rank 1 is D");
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, B, 2u, &why) == 1u && why == RB_FO_OK,
       "sel2 bgra: rank 2 is B");
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, B, 3u, &why) == RB_FO_N && why == RB_FO_W_SELOOB,
       "sel3 bgra: rank 3 is refused");
    /* a sel above the ring is refused without any index */
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 9u, &why) == RB_FO_N && why == RB_FO_W_SELOOB,
       "sel9: above the ring is refused (SELOOB), nothing chosen");
    /* 720p: the auto dial with sel 0 is the old rule, the newest 720p l10r (F) */
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1280u, 720u, A, 0u, &why) == 6u && why == RB_FO_OK,
       "sel0 auto 720: the newest 720p candidate (F) as before, no l10r preference");
    ck(rb_fo_select(c, RB_FO_N, vc, vlo, vhi, 1280u, 720u, A, 1u, &why) == 6u && why == RB_FO_OK,
       "sel1 auto 720: rank 1 is F");
    /* no accepted l10r at 1080: auto sel 0 falls back to the newest BGRA (D) */
    memset(c2, 0, sizeof c2);
    sel_put(c2, 1, RB_FO_PIXFMT_BGRA, 1920, 1080, 2);
    sel_put(c2, 3, RB_FO_PIXFMT_BGRA, 1920, 1080, 4);
    for (i = 0u; i < RB_FO_N; i++) vc[i] = RB_FO_OK;
    ck(rb_fo_select(c2, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 0u, &why) == 3u && why == RB_FO_OK,
       "sel0 auto 1080, BGRA only: no accepted l10r, so BGRA D is the newest as before");
    /* an l10r that never completed (seq 0) is not preferred and not ranked */
    memset(c3, 0, sizeof c3);
    sel_put(c3, 0, RB_FO_PIXFMT, 1920, 1080, 0);
    sel_put(c3, 1, RB_FO_PIXFMT_BGRA, 1920, 1080, 2);
    c3[0].seq = 0u;
    /* 3bnd-eq: no l10r has completed, so the newest-staged l10r (slot 0) is used although it
     * never completed (the unseen rule), ahead of the completed BGRA B. */
    ck(rb_fo_select(c3, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 0u, &why) == 0u && why == RB_FO_OK,
       "sel0 auto 1080: with no completed l10r, the never-completed l10r (slot 0) is used before BGRA B (3bnd-eq)");
    ck(rb_fo_select(c3, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, A, 2u, &why) == RB_FO_N && why == RB_FO_W_SELOOB,
       "sel2: a never-completed candidate is not ranked (refused)");
    /* the fmt dial with nothing of that format held: NOCAND */
    ck(rb_fo_select(c2, RB_FO_N, vc, vlo, vhi, 1920u, 1080u, L, 0u, &why) == RB_FO_N && why == RB_FO_W_NOCAND,
       "sel0 l10r with no l10r held: NOCAND");
}


/* 3bnd-eq: the 'l10r' ring. Slots RB_FO_N..RB_FO_ALL-1 hold 'l10r' only; BGRA is staged into the
 * first RB_FO_N slots only. Every expected value is worked out in the comments. */
static void eq_vals(const struct rb_fo_cand *c, uint32_t *vc, uint32_t *vlo, uint32_t *vhi) {
    uint32_t i;
    for (i = 0u; i < RB_FO_ALL; i++) {
        vc[i] = RB_FO_OK;
        vlo[i] = (uint32_t)c[i].res;
        vhi[i] = 0xf4u;
    }
}

/* A flood of 600 BGRA completions must not evict two completed l10r (the 3bnd-ep boot: 528 BGRA
 * against 2 l10r). The l10r ring is only written by rb_fo_l10r_stage and rb_fo_drop_res. */
static void case_l10r_flood(void) {
    struct rb_fo_cand c[RB_FO_ALL];
    uint32_t vc[RB_FO_ALL], vlo[RB_FO_ALL], vhi[RB_FO_ALL];
    uint64_t gseq = 0u, stg = 0u, r;
    uint32_t ev = 0u, why = 99u, unseen = 9u, j, sa, sb, b;
    const uint64_t A = 0xffffff9043b40000ull, B = 0xffffff9043b50000ull;
    memset(c, 0, sizeof c);
    sa = rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, A, 1u, 7680u, 1920u, 1080u, &ev);
    rb_fo_note(c, RB_FO_ALL, &gseq, A);
    sb = rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, B, 1u, 7680u, 1920u, 1080u, &ev);
    rb_fo_note(c, RB_FO_ALL, &gseq, B);
    ck(sa == 0u && sb == 1u && ev == 0u, "eq stage: the first two l10r take ring slots 0 and 1, no eviction");
    ck(c[RB_FO_N].seq == 1u && c[RB_FO_N + 1u].seq == 2u, "eq stage: both l10r completed, A then B");
    for (j = 0u; j < 600u; j++) {
        r = 0xffffff9044000000ull + 0x10000ull * j;
        ck(rb_fo_stage(c, RB_FO_N, r, 1u, RB_FO_PIXFMT_BGRA, 7680u, 1920u, 1080u) < RB_FO_N,
           "eq flood: a BGRA candidate is staged in the BGRA ring");
        rb_fo_note(c, RB_FO_ALL, &gseq, r);
    }
    ck(rb_fo_find(c + RB_FO_N, RB_FO_L10R_N, A) == 0u && rb_fo_find(c + RB_FO_N, RB_FO_L10R_N, B) == 1u,
       "eq flood: 600 BGRA completions leave both l10r held at their slots");
    ck(c[RB_FO_N].seq == 1u && c[RB_FO_N + 1u].seq == 2u, "eq flood: the l10r sequences are untouched");
    eq_vals(c, vc, vlo, vhi);
    ck(rb_fo_count_distinct(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_L10R) == 2u,
       "eq count: two distinct l10r at 1080 after the flood");
    ck(rb_fo_count_distinct(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_BGRA) == RB_FO_N,
       "eq count: the BGRA ring holds its own eight");
    b = rb_fo_newest(c, RB_FO_N);
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_AUTO, 0u, &why, &unseen) == RB_FO_N + 1u
       && why == RB_FO_OK && unseen == 0u,
       "eq sel0 auto: the newest l10r (B) is chosen over every BGRA");
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_AUTO, 1u, &why, &unseen) == RB_FO_N + 1u
       && why == RB_FO_OK, "eq sel1 auto: rank 1 is B (l10r first)");
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_AUTO, 2u, &why, &unseen) == RB_FO_N
       && why == RB_FO_OK, "eq sel2 auto: rank 2 is A (the second l10r, before any BGRA)");
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_AUTO, 3u, &why, &unseen) == b
       && why == RB_FO_OK, "eq sel3 auto: rank 3 is the newest BGRA");
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_L10R, 0u, &why, &unseen) == RB_FO_N + 1u
       && why == RB_FO_OK, "eq fmt l10r sel0: B, the l10r ring only");
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_L10R, 3u, &why, &unseen) == RB_FO_ALL
       && why == RB_FO_W_SELOOB, "eq fmt l10r sel3: refused, the BGRA ring is not in the l10r filter");
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_BGRA, 0u, &why, &unseen) == b
       && why == RB_FO_OK, "eq fmt bgra sel0: the newest BGRA");
}

/* 3bnd-eq: an l10r leaves its ring only when its resource is gone (freed or reused at its address,
 * or stale: vtable or allocation changed), or a newer l10r takes its address (sequence restarts). */
static void case_l10r_lifecycle(void) {
    struct rb_fo_cand c[RB_FO_ALL], cc;
    uint64_t gseq = 0u, stg = 0u;
    uint32_t ev = 0u, s, s2;
    const uint64_t A = 0xffffff9043b40000ull;
    memset(c, 0, sizeof c);
    s = rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, A, 1u, 7680u, 1920u, 1080u, &ev);
    rb_fo_note(c, RB_FO_ALL, &gseq, A);
    ck(s == 0u && c[RB_FO_N].seq == 1u, "eq life: the l10r is held and completed");
    ck(rb_fo_drop_res(c + RB_FO_N, RB_FO_L10R_N, A) == 1u && !c[RB_FO_N].used,
       "eq destroy: a freed l10r is removed (one entry)");
    ck(rb_fo_drop_res(c + RB_FO_N, RB_FO_L10R_N, A) == 0u, "eq destroy: a second drop finds nothing");
    /* replace: a newer l10r at the same address takes the slot, its sequence restarts */
    s = rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, A, 1u, 7680u, 1920u, 1080u, &ev);
    rb_fo_note(c, RB_FO_ALL, &gseq, A);
    s2 = rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, A, 2u, 7680u, 1920u, 1080u, &ev);
    ck(s == 0u && s2 == 0u && ev == 0u, "eq replace: a newer l10r at the same address keeps its slot, no eviction");
    ck(c[RB_FO_N].seq == 0u && c[RB_FO_N].ncomp == 0u && c[RB_FO_N].stg == 3u && c[RB_FO_N].vt == 2u,
       "eq replace: the new resource has no completion yet and the newest staging order");
    ck(rb_fo_find(c + RB_FO_N, RB_FO_L10R_N, A) == 0u, "eq replace: one entry for the address");
    /* stale against its own frame: a changed vtable, or an allocation that is not the frame */
    memset(&cc, 0, sizeof cc);
    cc.vt = 1u; cc.w = 1920u; cc.h = 1080u;
    ck(rb_fo_stale_cand(&cc, 2u, 1920u * 1080u * 4u) == 1u, "eq gone: a changed vtable is stale (freed and reused)");
    ck(rb_fo_stale_cand(&cc, 1u, 1920u * 1080u * 4u) == 0u, "eq gone: the same vtable and frame size is kept");
    ck(rb_fo_stale_cand(&cc, 1u, 1280u * 720u * 4u) == 1u, "eq gone: a reused allocation of another size is stale");
    /* a new resource at the BGRA pointer: an l10r entry at that address is gone */
    ck(rb_fo_drop_res(c + RB_FO_N, RB_FO_L10R_N, A) == 1u && rb_fo_find(c + RB_FO_N, RB_FO_L10R_N, A) == RB_FO_L10R_N,
       "eq reuse: a BGRA at the l10r pointer removes that l10r");
}

/* 3bnd-eq: capacity. Four slots; a fifth address overwrites the least recently completed entry,
 * a never-completed entry counts as the least recent. */
static void case_l10r_capacity(void) {
    struct rb_fo_cand c[RB_FO_ALL];
    uint64_t gseq = 0u, stg = 0u, a[6];
    uint32_t ev = 0u, s, i;
    memset(c, 0, sizeof c);
    for (i = 0u; i < 6u; i++) a[i] = 0xffffff9043b40000ull + 0x10000ull * (i + 1u);
    for (i = 0u; i < 4u; i++)
        rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, a[i], 1u, 7680u, 1920u, 1080u, &ev);
    ck(ev == 0u, "eq cap: four l10r fill the ring with no eviction");
    /* completion order A2, A1, A3, A4: A2 (slot 1) is the least recent */
    rb_fo_note(c, RB_FO_ALL, &gseq, a[1]);
    rb_fo_note(c, RB_FO_ALL, &gseq, a[0]);
    rb_fo_note(c, RB_FO_ALL, &gseq, a[2]);
    rb_fo_note(c, RB_FO_ALL, &gseq, a[3]);
    s = rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, a[4], 1u, 7680u, 1920u, 1080u, &ev);
    ck(s == 1u && ev == 1u, "eq cap: a fifth address overwrites the least recent completed l10r (slot 1, A2)");
    ck(rb_fo_find(c + RB_FO_N, RB_FO_L10R_N, a[1]) == RB_FO_L10R_N && rb_fo_find(c + RB_FO_N, RB_FO_L10R_N, a[0]) == 0u,
       "eq cap: A2 is gone and A1 is still held");
    /* A5 never completed: it is the least recent now, so A6 overwrites it */
    s = rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, a[5], 1u, 7680u, 1920u, 1080u, &ev);
    ck(s == 1u && ev == 1u && rb_fo_find(c + RB_FO_N, RB_FO_L10R_N, a[4]) == RB_FO_L10R_N,
       "eq cap: a never-completed l10r is overwritten before a completed one");
}

/* 3bnd-eq: the unseen rule (item 3). With no completed l10r, the newest-staged l10r is used, and
 * flagged; a completed one always wins; a refused unseen one is not replaced by BGRA. */
static void case_l10r_unseen(void) {
    struct rb_fo_cand c[RB_FO_ALL];
    uint32_t vc[RB_FO_ALL], vlo[RB_FO_ALL], vhi[RB_FO_ALL];
    uint64_t gseq = 0u, stg = 0u;
    uint32_t ev = 0u, why = 99u, unseen = 9u;
    const uint64_t P = 0xffffff9043b40000ull, Q = 0xffffff9043b50000ull;
    const uint64_t U1 = 0xffffff9043b60000ull, U2 = 0xffffff9043b70000ull;
    memset(c, 0, sizeof c);
    rb_fo_stage(c, RB_FO_N, P, 1u, RB_FO_PIXFMT_BGRA, 7680u, 1920u, 1080u);
    rb_fo_note(c, RB_FO_ALL, &gseq, P);
    rb_fo_stage(c, RB_FO_N, Q, 1u, RB_FO_PIXFMT_BGRA, 7680u, 1920u, 1080u);
    rb_fo_note(c, RB_FO_ALL, &gseq, Q);
    rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, U1, 1u, 7680u, 1920u, 1080u, &ev);
    rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, U2, 1u, 7680u, 1920u, 1080u, &ev);
    eq_vals(c, vc, vlo, vhi);
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_AUTO, 0u, &why, &unseen) == RB_FO_N + 1u
       && why == RB_FO_OK && unseen == 1u,
       "eq unseen: no completed l10r, so the newest-staged l10r (U2) is used before completed BGRA Q");
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_L10R, 0u, &why, &unseen) == RB_FO_N + 1u
       && unseen == 1u, "eq unseen: the fmt l10r dial takes the same unseen l10r");
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_BGRA, 0u, &why, &unseen) == 1u
       && unseen == 0u, "eq unseen: the fmt bgra dial is not affected (newest BGRA Q)");
    rb_fo_note(c, RB_FO_ALL, &gseq, U1);
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_AUTO, 0u, &why, &unseen) == RB_FO_N
       && why == RB_FO_OK && unseen == 0u,
       "eq unseen: once U1 completes it wins over the unseen U2 (completed first)");
    /* refused unseen: the chain verdict decides, no fallback to the completed BGRA */
    memset(c, 0, sizeof c);
    gseq = 0u; stg = 0u;
    rb_fo_stage(c, RB_FO_N, P, 1u, RB_FO_PIXFMT_BGRA, 7680u, 1920u, 1080u);
    rb_fo_note(c, RB_FO_ALL, &gseq, P);
    rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, U2, 1u, 7680u, 1920u, 1080u, &ev);
    eq_vals(c, vc, vlo, vhi);
    vc[RB_FO_N] = RB_FO_W_ADDR;
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1920u, 1080u, RB_FO_FMT_AUTO, 0u, &why, &unseen) == RB_FO_ALL
       && why == RB_FO_W_ADDR && unseen == 0u,
       "eq unseen refusal: the unseen l10r's own verdict refuses; BGRA P is not used in its place");
    /* 720p: the unseen rule applies at the 720p size too */
    memset(c, 0, sizeof c);
    stg = 0u;
    rb_fo_l10r_stage(c + RB_FO_N, RB_FO_L10R_N, &stg, U1, 1u, 5120u, 1280u, 720u, &ev);
    eq_vals(c, vc, vlo, vhi);
    ck(rb_fo_select_x(c, RB_FO_ALL, vc, vlo, vhi, 1280u, 720u, RB_FO_FMT_AUTO, 0u, &why, &unseen) == RB_FO_N
       && why == RB_FO_OK && unseen == 1u, "eq unseen 720: the unseen 720p l10r is used and flagged");
}

/* 3bnd-ev: RBGPUFollowFlip. The HUBP1 word is the format with the vertical flip 0x600 ORed in
 * (0x608 BGRA, 0x60a l10r) when the dial is on; the DPP word stays the bare format. Only the exact
 * words 0x8, 0xa, 0x608, 0x60a are allowed for HUBP1; anything else writes nothing. */
static void case_flip(void) {
    struct rb_fo_fmt f;
    struct rb_pipe1_w o[RB_PIPE1_MAX];
    uint32_t n, v = 7u;
    ck(RB_P1_FMT_VFLIP == 0x600u, "flip: the vertical flip is 0x600 (ROTATION 180 | H_MIRROR)");
    /* the word: flip on ORs 0x600 in, flip off is the bare format */
    f = (struct rb_fo_fmt){ 0x8u, 0u, 0u, 1u };
    ck(rb_fo_fmt_word(&f) == 0x608u, "flip on: BGRA is word 0x608");
    f = (struct rb_fo_fmt){ 0xau, 0u, 0u, 1u };
    ck(rb_fo_fmt_word(&f) == 0x60au, "flip on: l10r is word 0x60a");
    f = (struct rb_fo_fmt){ 0x8u, 0u, 0u, 0u };
    ck(rb_fo_fmt_word(&f) == 0x8u, "flip off: BGRA is unchanged 0x8");
    f = (struct rb_fo_fmt){ 0xau, 0u, 0u, 0u };
    ck(rb_fo_fmt_word(&f) == 0xau, "flip off: l10r is unchanged 0xa");
    f = (struct rb_fo_fmt){ 0u, 0u, 0u, 1u };
    ck(rb_fo_fmt_word(&f) == 0u, "flip on: a candidate with no format has no word");
    /* the plan: a new BGRA segment writes DPP 0x8 and HUBP1 0x608, then hi and lo */
    f = (struct rb_fo_fmt){ 0x8u, 0x8u, 0u, 1u };
    n = rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX);
    ck(n == 4u && o[0].dw == 0x42fau && o[0].val == 0x8u && o[1].dw == 0x3b81u && o[1].val == 0x608u,
       "flip plan: BGRA writes DPP 0x8 and HUBP1 0x608");
    ck(n == 4u && rb_fo_plan_word(o, n, 0x3b81u) == 0x608u && rb_fo_plan_word(o, n, 0x42fau) == 0x8u,
       "flip plan word: HUBP1 reads 0x608, DPP reads 0x8");
    f = (struct rb_fo_fmt){ 0xau, 0xau, 0u, 1u };
    n = rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX);
    ck(n == 4u && o[0].val == 0xau && o[1].val == 0x60au, "flip plan: l10r writes DPP 0xa and HUBP1 0x60a");
    /* flip off: the bare word, and the flip-on word already written is stale (rewritten) */
    f = (struct rb_fo_fmt){ 0x8u, 0x8u, 0u, 0u };
    ck(rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX) == 4u
       && o[1].val == 0x8u, "flip off: a segment writes HUBP1 0x8");
    f = (struct rb_fo_fmt){ 0x8u, 0x608u, 0u, 0u };
    ck(rb_fo_fmt_stale(&f) == 1u, "flip off: a 0x608 left on HUBP1 is stale and rewritten");
    ck(rb_fo_plan(0x10385000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX) == 2u
       && o[1].val == 0x8u, "flip off: the stale 0x608 is restored to 0x8 with no surface change");
    /* flip on: the same word is not stale (no rewrite), a bare word is stale */
    f = (struct rb_fo_fmt){ 0x8u, 0x608u, 0u, 1u };
    ck(rb_fo_fmt_stale(&f) == 0u, "flip on: a 0x608 already on HUBP1 is not stale");
    ck(rb_fo_plan(0x10385000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX) == 0u,
       "flip on: 0x608 already written at the same address writes nothing");
    f = (struct rb_fo_fmt){ 0x8u, 0x8u, 0u, 1u };
    ck(rb_fo_fmt_stale(&f) == 1u, "flip on: a bare 0x8 on HUBP1 is stale");
    /* adoption (3bnd-eo): the readback keeps the flip, so it is the word it is */
    ck(rb_fo_fmt_stale(&(struct rb_fo_fmt){ 0xau, 0x60au, 0u, 1u }) == 0u, "flip adopt: 0x60a is the l10r flip word");
    /* the allowlist: exact words only */
    ck(rb_fo_hubp_word_ok(0x8u) == 1u && rb_fo_hubp_word_ok(0xau) == 1u, "allow: 0x8 and 0xa are allowed");
    ck(rb_fo_hubp_word_ok(0x608u) == 1u && rb_fo_hubp_word_ok(0x60au) == 1u, "allow: 0x608 and 0x60a are allowed");
    ck(rb_fo_hubp_word_ok(0x1608u) == 0u, "allow: 0x1608 is refused");
    ck(rb_fo_hubp_word_ok(0x300u) == 0u, "allow: 0x300 (the rotation alone) is refused");
    ck(rb_fo_hubp_word_ok(0x408u) == 0u && rb_fo_hubp_word_ok(0x208u) == 0u, "allow: 0x408 and 0x208 are refused");
    ck(rb_fo_hubp_word_ok(0x0u) == 0u && rb_fo_hubp_word_ok(0x9u) == 0u, "allow: 0 and 0x9 are refused");
    /* a plan whose HUBP1 word is outside the allowed set writes nothing */
    f = (struct rb_fo_fmt){ 0x300u, 0u, 0u, 0u };
    ck(rb_fo_plan(0x12ffa000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX) == 0u,
       "allow plan: a 0x300 word is refused, nothing written");
    f = (struct rb_fo_fmt){ 0x8u, 0x8u, 1u, 0u };
    ck(rb_fo_plan(0x10385000u, 0xf4u, 0x10385000u, 0xf4u, 0u, &f, 0x4ffu, 0x4ffu, o, RB_PIPE1_MAX) == 2u
       && o[1].val == 0x8u, "allow plan: a forced pair with flip off writes 0x8");
    /* the dial: 0 and 1 are stored, anything else is refused and leaves the value */
    v = 1u;
    ck(rb_fo_flip_dial(&v, 0u) == 0u && v == 0u, "flip dial: 0 stores off");
    ck(rb_fo_flip_dial(&v, 1u) == 0u && v == 1u, "flip dial: 1 stores on");
    ck(rb_fo_flip_dial(&v, 2u) == 1u && v == 1u, "flip dial: 2 is refused and the value stays");
}

int follow_tests(void) {
    const int before = fails;
    case_sel();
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
    case_l10r_flood();
    case_l10r_lifecycle();
    case_l10r_capacity();
    case_l10r_unseen();
    case_flip();
    if (fails == before) printf("follow: ok\n");
    return fails - before;
}

#ifdef FOLLOW_STANDALONE
int main(void) { return follow_tests() != 0; }
#endif
