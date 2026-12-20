/* dpstream_test.c: 3bnd-dt - the -rbgpupipe1 DIG2 stream restart (src/common/rb_dpstream.h).
 *
 * Every guard has a case in which that guard is the only one failing, so a break of that
 * guard flips exactly that case (rule 48). The targets are the dpstream_try.sh values
 * (boot 750 measured the green fix with them). The simulation at the end drives the same
 * decide / plan / note steps the kext runs, against a fake register file, for ten refreshes:
 * a word that verifies is left alone, and a word that never verifies stops at the cap. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dpstream.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dpstream: %s\n", what); fails++; }
}

static void case_policy(void) {
    static const uint32_t ours[5] = { RB_DPS_PIXFMT_DW, RB_DPS_COLOR_DW, RB_DPS_VID_DW,
                                      RB_DPS_FIFO_DW, RB_DPS_MISC_DW };
    static const uint32_t refused[] = {
        0x57c8u,   /* DP2_DP_LINK_CNTL: in the DIG2 table, not one of ours          */
        0x57cbu,   /* DP2_DP_CONFIG: same                                           */
        0x5771u,   /* DIG2_DIG_BE_EN_CNTL: DIG2, not ours (digen owns it)            */
        0x3ba6u,   /* HUBPREQ1 surface address: pipe 1, not DIG2                     */
        0x9020u,   /* MPCC1 top select                                              */
        0x398du,   /* DCHUBBUB_DET1_CTRL                                            */
        0x0u, 0xffffffffu
    };
    uint32_t i;
    for (i = 0u; i < 5u; i++) {
        ck(rb_dig2_allowed(ours[i]) == 1, "policy: each of the five words is in the DIG2 allowlist");
        ck(rb_dps_dw_ok(ours[i]) == 1, "policy: each of the five words is accepted");
    }
    for (i = 0u; i < (uint32_t)(sizeof(refused) / sizeof(refused[0])); i++)
        ck(rb_dps_dw_ok(refused[i]) == 0, "policy: a word outside the five is refused");
}

static void case_mask(void) {
    ck(rb_dps_mask(RB_DPS_PIXFMT_VAL, RB_DPS_COLOR_VAL, RB_DPS_MISC_VAL) == 0u,
       "mask: the targets give 0");
    ck(rb_dps_mask(0x1000002u, RB_DPS_COLOR_VAL, RB_DPS_MISC_VAL) == RB_DPS_M_PIXFMT,
       "mask: pixel format 0x1000002 (the bad boot-750 value) is bit PIXFMT");
    ck(rb_dps_mask(RB_DPS_PIXFMT_VAL, 0x3c000000u, RB_DPS_MISC_VAL) == RB_DPS_M_COLOR,
       "mask: colorimetry 0x3c000000 is bit COLOR");
    ck(rb_dps_mask(RB_DPS_PIXFMT_VAL, RB_DPS_COLOR_VAL, 0x40u) == RB_DPS_M_MISC,
       "mask: MSA_MISC 0x40 is bit MISC");
    ck(rb_dps_mask(0u, 0u, 1u) == (RB_DPS_M_PIXFMT | RB_DPS_M_COLOR | RB_DPS_M_MISC),
       "mask: all three wrong gives all three bits");
}

static void case_decide(void) {
    struct rb_dps_st st;
    memset(&st, 0, sizeof(st));
    ck(rb_dps_decide(&st, 0u, 0u) == RB_DPS_NONE, "decide: clean mask does nothing");
    ck(rb_dps_decide(&st, 1u, 0u) == RB_DPS_RUN, "decide: dirty mask runs");
    st.consec = RB_DPS_RETRY_MAX - 1u;
    ck(rb_dps_decide(&st, 1u, 0u) == RB_DPS_RUN, "decide: one run short of the cap still runs");
    st.consec = RB_DPS_RETRY_MAX;
    ck(rb_dps_decide(&st, 1u, 0u) == RB_DPS_CAPPED, "decide: RB_DPS_RETRY_MAX failures cap");
    st.consec = 0u;
    ck(rb_dps_decide(&st, 1u, 1u) == RB_DPS_OFF, "decide: the dial beats a dirty mask");
    ck(rb_dps_decide(&st, 0u, 1u) == RB_DPS_OFF, "decide: the dial beats a clean mask");
}

static void case_note(void) {
    struct rb_dps_st st;
    memset(&st, 0, sizeof(st));
    rb_dps_note(&st, 1u);
    ck(st.fail == 1u && st.consec == 1u && st.capped == 0u, "note: one failure counts");
    rb_dps_note(&st, 0u);
    ck(st.ok == 1u && st.consec == 0u, "note: a verified run clears the streak");
    rb_dps_note(&st, 2u); rb_dps_note(&st, 2u);
    ck(st.consec == 2u && st.capped == 0u, "note: two failures in a row do not cap");
    rb_dps_note(&st, 2u);
    ck(st.consec == RB_DPS_RETRY_MAX && st.capped == 1u, "note: the third failure in a row caps");
    ck(st.runs == 5u, "note: every run counts");
    rb_dps_note(&st, 0u);
    ck(st.capped == 1u, "note: capped stays set for the boot");
}

static void case_plan(void) {
    struct rb_dps_step p[RB_DPS_PLAN_MAX];
    uint32_t n, i, writes = 0u;
    n = rb_dps_plan(p, RB_DPS_PLAN_MAX);
    ck(n == RB_DPS_PLAN_N, "plan: nine steps");
    ck(rb_dps_plan(p, RB_DPS_PLAN_N - 1u) == 0u, "plan: a short buffer runs nothing");
    if (n != RB_DPS_PLAN_N) return;
    ck(p[0].kind == RB_DPS_K_WRITE && p[0].dw == RB_DPS_VID_DW && p[0].val == RB_DPS_VID_OFF,
       "plan: the stream is stopped first (0x200)");
    ck(p[1].kind == RB_DPS_K_DELAY && p[1].val == RB_DPS_DLY_STOP_US, "plan: 0.1 s after the stop");
    ck(p[2].dw == RB_DPS_PIXFMT_DW && p[2].val == 0x01000000u, "plan: pixel format 0x01000000");
    ck(p[3].dw == RB_DPS_COLOR_DW && p[3].val == 0x20000000u, "plan: colorimetry 0x20000000");
    ck(p[4].dw == RB_DPS_MISC_DW && p[4].val == 0u, "plan: MSA_MISC 0");
    ck(p[5].dw == RB_DPS_FIFO_DW && p[5].val == 1u, "plan: FIFO reset set");
    ck(p[6].kind == RB_DPS_K_DELAY && p[6].val == RB_DPS_DLY_FIFO_US, "plan: 0.05 s between FIFO writes");
    ck(p[7].dw == RB_DPS_FIFO_DW && p[7].val == 0u, "plan: FIFO reset clear");
    ck(p[8].dw == RB_DPS_VID_DW && p[8].val == RB_DPS_VID_ON, "plan: the stream is started last (0x201)");
    for (i = 0u; i < n; i++) {
        if (p[i].kind == RB_DPS_K_WRITE) {
            writes++;
            ck(rb_dps_dw_ok(p[i].dw) == 1, "plan: every write passes the policy");
        }
    }
    ck(writes == 7u, "plan: seven writes");
}

static void case_dial(void) {
    uint32_t d = 0u;
    ck(rb_dps_dial(&d, 0u) == 0u && d == 1u, "dial: 0 disarms");
    ck(rb_dps_dial(&d, 1u) == 0u && d == 0u, "dial: 1 re-arms");
    ck(rb_dps_dial(&d, 2u) == 1u && d == 0u, "dial: 2 is refused and keeps the state");
    d = 1u;
    ck(rb_dps_dial(&d, 2u) == 1u && d == 1u, "dial: 2 is refused while disarmed too");
}

/* Fake register file for the DIG2 words. The stuck variant keeps bit 1 of the pixel format
 * set on every read, so its readback never equals the target. */
struct fake { uint32_t pf, col, misc, vid, fifo; uint32_t stuck; uint32_t writes, refused; };

static void fake_write(struct fake *f, uint32_t dw, uint32_t v) {
    if (!rb_dps_dw_ok(dw)) { f->refused++; return; }
    f->writes++;
    if (dw == RB_DPS_PIXFMT_DW) f->pf = v;
    else if (dw == RB_DPS_COLOR_DW) f->col = v;
    else if (dw == RB_DPS_MISC_DW) f->misc = v;
    else if (dw == RB_DPS_VID_DW) f->vid = v;
    else if (dw == RB_DPS_FIFO_DW) f->fifo = v;
}

static uint32_t fake_mask(const struct fake *f) {
    uint32_t pf = f->stuck ? (f->pf | 0x2u) : f->pf;
    return rb_dps_mask(pf, f->col, f->misc);
}

/* The kext's rbgpu_dps_step, with the same calls in the same order. */
static void sim_refresh(struct fake *f, struct rb_dps_st *st, uint32_t disarm) {
    struct rb_dps_step p[RB_DPS_PLAN_MAX];
    uint32_t pre, act, n, i, ok = 1u, after;
    pre = fake_mask(f);
    act = rb_dps_decide(st, pre, disarm);
    if (act != RB_DPS_RUN) return;
    n = rb_dps_plan(p, RB_DPS_PLAN_MAX);
    for (i = 0u; i < n && ok; i++) {
        if (p[i].kind == RB_DPS_K_DELAY) continue;
        if (!rb_dps_dw_ok(p[i].dw)) { st->refuse++; ok = 0u; break; }
        fake_write(f, p[i].dw, p[i].val);
        st->writes++;
    }
    after = ok ? fake_mask(f) : RB_DPS_M_ABORT;
    rb_dps_note(st, after);
}

static void case_sim(void) {
    struct fake f;
    struct rb_dps_st st;
    uint32_t r;

    /* Good: the boot-750 values. One run, verified, then the step is quiet. */
    memset(&f, 0, sizeof(f)); memset(&st, 0, sizeof(st));
    f.pf = 0x1000002u; f.col = 0x3c000000u; f.misc = 0x40u; f.vid = 0x201u;
    for (r = 0u; r < 10u; r++) sim_refresh(&f, &st, 0u);
    ck(st.runs == 1u && st.ok == 1u && st.capped == 0u, "sim good: one verified run");
    ck(f.pf == RB_DPS_PIXFMT_VAL && f.col == RB_DPS_COLOR_VAL && f.misc == RB_DPS_MISC_VAL,
       "sim good: the three words hold their targets");
    ck(f.fifo == RB_DPS_FIFO_CLR && f.vid == RB_DPS_VID_ON, "sim good: FIFO cleared, stream on");
    ck(f.refused == 0u && st.refuse == 0u, "sim good: no refused writes");
    ck(f.writes == 7u, "sim good: seven writes, one sequence");

    /* A sleep resets the words after the good run: the step runs again, once. */
    f.pf = 0x1000002u;
    sim_refresh(&f, &st, 0u);
    ck(st.runs == 2u && st.ok == 2u, "sim resleep: a reset is re-applied once");

    /* Stuck: a word that never verifies. Three runs, then the cap holds for the rest. */
    memset(&f, 0, sizeof(f)); memset(&st, 0, sizeof(st));
    f.stuck = 1u; f.pf = 0x1000002u; f.col = RB_DPS_COLOR_VAL; f.misc = RB_DPS_MISC_VAL;
    for (r = 0u; r < 10u; r++) sim_refresh(&f, &st, 0u);
    ck(st.runs == RB_DPS_RETRY_MAX, "sim stuck: exactly RB_DPS_RETRY_MAX runs, then no more");
    ck(st.capped == 1u && st.fail == RB_DPS_RETRY_MAX, "sim stuck: capped and counted");
    ck(f.writes == 7u * RB_DPS_RETRY_MAX, "sim stuck: writes bounded by the cap");
    ck(rb_dps_decide(&st, fake_mask(&f), 0u) == RB_DPS_CAPPED, "sim stuck: decide says capped");

    /* Dial off: nothing runs even on a dirty mask. */
    memset(&f, 0, sizeof(f)); memset(&st, 0, sizeof(st));
    f.pf = 0x1000002u; f.col = 0x3c000000u;
    for (r = 0u; r < 5u; r++) sim_refresh(&f, &st, 1u);
    ck(st.runs == 0u && f.writes == 0u, "sim dial off: no writes at all");
}

int dpstream_tests(void) {
    int before = fails;
    case_policy();
    case_mask();
    case_decide();
    case_note();
    case_plan();
    case_dial();
    case_sim();
    if (fails == before) { printf("dpstream: ok\n"); }
    return fails - before;
}

#ifdef DPSTREAM_STANDALONE
int main(void) {
    int f = dpstream_tests();
    return f ? 1 : 0;
}
#endif
