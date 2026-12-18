/* 3bnd-t: the AUX2 conversation recorder (src/common/rb_aux2rec.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * The break-it copies are run by hand and recorded in journal 3bnd-t.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_aux2rec.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL aux2rec: %s\n", what); fails++; }
}

static rb_aux2_t *fresh(void) {
    static rb_aux2_t st;
    memset(&st, 0, sizeof st);
    st.cur_first = -1;
    return &st;
}

/* ---- collapse ---------------------------------------------------------- */
static void case_collapse(void) {
    rb_aux2_t *st = fresh();
    uint32_t i;
    for (i = 0u; i < 5u; i++)
        (void)rb_aux2_note(st, RB_AUX2_OP_READ, 0x544cu, 0x0u);   /* status poll */
    ck(st->events == 5u, "collapse: 5 accesses offered");
    ck(st->runs == 1u, "collapse: 5 identical reads are one run");
    ck(st->first_n == 1u && st->first[0].rep == 5u, "collapse: first run repeat is 5");
    ck(st->last_held == 1u && st->last[0].rep == 5u, "collapse: ring run repeat is 5");
    ck(st->first[0].op == RB_AUX2_OP_READ && st->first[0].dw == 0x544cu &&
       st->first[0].val == 0u, "collapse: the run is (read, 0x544c, 0)");

    /* A different value is a new run, even at the same dword. */
    (void)rb_aux2_note(st, RB_AUX2_OP_READ, 0x544cu, 0x1u);
    ck(st->runs == 2u && st->first[1].rep == 1u, "collapse: a new value is a new run");
    /* The same dword and value as a WRITE is also a new run. */
    (void)rb_aux2_note(st, RB_AUX2_OP_WRITE, 0x544cu, 0x1u);
    ck(st->runs == 3u && st->first[2].op == RB_AUX2_OP_WRITE,
       "collapse: a write is never merged into a read");
    /* Back to the first run's signature is a new run, not a merge into run 0. */
    (void)rb_aux2_note(st, RB_AUX2_OP_READ, 0x544cu, 0x0u);
    ck(st->runs == 4u && st->first[3].rep == 1u,
       "collapse: only CONSECUTIVE identical accesses merge");
    ck(st->first[0].rep == 5u, "collapse: run 0 is not touched by a later run");
}

/* ---- order, the first log and the ring --------------------------------- */
static void case_order(void) {
    rb_aux2_t *st = fresh();
    (void)rb_aux2_note(st, RB_AUX2_OP_WRITE, 0x544eu, 0x100u);
    (void)rb_aux2_note(st, RB_AUX2_OP_READ, 0x544cu, 0x1u);
    (void)rb_aux2_note(st, RB_AUX2_OP_WRITE, 0x5449u, 0x2u);
    ck(st->first_n == 3u && st->first[0].dw == 0x544eu && st->first[1].dw == 0x544cu &&
       st->first[2].dw == 0x5449u, "order: first log is in arrival order");
    ck(st->first[0].op == RB_AUX2_OP_WRITE && st->first[1].op == RB_AUX2_OP_READ,
       "order: the op is kept per run");
    ck(st->last_held == 3u && st->last_head == 3u, "order: ring holds the same three");
    ck(rb_aux2_ring_start(st->last_held, st->last_head) == 0u,
       "order: a ring that is not full starts at slot 0");
}

static void case_first_cap(void) {
    rb_aux2_t *st = fresh();
    uint32_t i, n = RB_AUX2_FIRST_CAP + 6u;
    /* Distinct runs: alternate the dword so consecutive accesses never merge. */
    for (i = 0u; i < n; i++)
        (void)rb_aux2_note(st, RB_AUX2_OP_WRITE, 0x5000u + i, i);
    ck(st->runs == n, "first cap: every distinct access is a run");
    ck(st->first_n == RB_AUX2_FIRST_CAP, "first cap: the first log holds exactly FIRST_CAP");
    ck(st->first_over == 6u, "first cap: runs past the cap are counted, not lost");
    ck(st->first[RB_AUX2_FIRST_CAP - 1u].dw == 0x5000u + RB_AUX2_FIRST_CAP - 1u,
       "first cap: the last held first-log run is run FIRST_CAP-1");
    ck(st->last_held == n, "first cap: the ring still holds the newest runs");
}

static void case_ring_wrap(void) {
    rb_aux2_t *st = fresh();
    uint32_t i, k, n = RB_AUX2_LAST_CAP + 100u, start, dw;
    for (i = 0u; i < n; i++)
        (void)rb_aux2_note(st, RB_AUX2_OP_WRITE, 0x6000u + i, i);
    ck(st->runs == n, "ring: every distinct access is a run");
    ck(st->last_held == RB_AUX2_LAST_CAP, "ring: held is capped at LAST_CAP");
    ck(st->last_head == 100u, "ring: the next slot is run count mod LAST_CAP");
    start = rb_aux2_ring_start(st->last_held, st->last_head);
    ck(start == 100u, "ring: the oldest held run is at the next slot once full");
    /* Walk in chronological order: the oldest held run is run 100. */
    for (k = 0u; k < RB_AUX2_LAST_CAP; k++) {
        dw = st->last[(start + k) % RB_AUX2_LAST_CAP].dw;
        if (dw != 0x6000u + 100u + k) {
            ck(0, "ring: chronological walk from the start is in order");
            break;
        }
    }
    ck(st->last[(st->last_head + RB_AUX2_LAST_CAP - 1u) % RB_AUX2_LAST_CAP].dw ==
       0x6000u + n - 1u, "ring: the newest run is the slot before the next slot");
    /* The first log is unaffected by the ring wrap: it still holds run 0. */
    ck(st->first[0].dw == 0x6000u && st->first_n == RB_AUX2_FIRST_CAP,
       "ring: the first log keeps the first runs after the ring wraps");
}

/* A repeat of the newest run after the first log is full: the ring's copy counts,
 * the first log is not written (its newest run is not in it). */
static void case_repeat_after_full(void) {
    rb_aux2_t *st = fresh();
    uint32_t i, n = RB_AUX2_FIRST_CAP + 2u;
    for (i = 0u; i < n; i++)
        (void)rb_aux2_note(st, RB_AUX2_OP_WRITE, 0x7000u + i, i);
    {
        const uint32_t newest_before = st->first[RB_AUX2_FIRST_CAP - 1u].rep;
        const uint32_t slot = (st->last_head + RB_AUX2_LAST_CAP - 1u) % RB_AUX2_LAST_CAP;
        (void)rb_aux2_note(st, RB_AUX2_OP_WRITE, 0x7000u + n - 1u, n - 1u);
        (void)rb_aux2_note(st, RB_AUX2_OP_WRITE, 0x7000u + n - 1u, n - 1u);
        ck(st->runs == n, "repeat: a repeat is not a new run");
        ck(st->last[slot].rep == 3u, "repeat: the ring copy counts the repeats");
        ck(st->first[RB_AUX2_FIRST_CAP - 1u].rep == newest_before,
           "repeat: a run not held in the first log leaves it alone");
    }
}

/* ---- publish cadence -------------------------------------------------- */
static void case_cadence(void) {
    rb_aux2_t *st = fresh();
    uint32_t i, pub = 0;
    ck(rb_aux2_pub_due(1u) == 1 && rb_aux2_pub_due(128u) == 1 && rb_aux2_pub_due(256u) == 1,
       "cadence: 1, 128, 256 are due");
    ck(rb_aux2_pub_due(2u) == 0 && rb_aux2_pub_due(127u) == 0,
       "cadence: 2 and 127 are not due");
    for (i = 0u; i < 300u; i++)
        pub += (uint32_t)rb_aux2_note(st, RB_AUX2_OP_READ, 0x544cu, 0u);
    ck(pub == 3u, "cadence: 300 repeats publish at 1, 128 and 256 only");
    ck(st->runs == 1u && st->events == 300u, "cadence: a repeat still counts as an access");
}

/* ---- saturation and NULL ---------------------------------------------- */
static void case_saturation(void) {
    rb_aux2_t *st = fresh();
    (void)rb_aux2_note(st, RB_AUX2_OP_READ, 0x544cu, 0u);
    st->cur.rep = 0xffffffffu;
    st->last[0].rep = 0xffffffffu;
    st->first[0].rep = 0xffffffffu;
    (void)rb_aux2_note(st, RB_AUX2_OP_READ, 0x544cu, 0u);
    ck(st->first[0].rep == 0xffffffffu && st->last[0].rep == 0xffffffffu,
       "saturation: a repeat count stops at 0xffffffff");
    st->events = 0xffffffffu;
    (void)rb_aux2_note(st, RB_AUX2_OP_READ, 0x544cu, 0u);
    ck(st->events == 0xffffffffu, "saturation: the access count stops at 0xffffffff");
    ck(rb_aux2_note(NULL, RB_AUX2_OP_READ, 0x544cu, 0u) == 0, "NULL state is a no-op");
}

/* ---- packing and the blob layout -------------------------------------- */
static void case_pack(void) {
    static rb_aux2_t st;
    static uint32_t wf[RB_AUX2_FIRST_DW], wl[RB_AUX2_LAST_DW];
    uint32_t i;
    memset(&st, 0, sizeof st);
    st.cur_first = -1;
    for (i = 0u; i < RB_AUX2_LAST_CAP + 3u; i++)
        (void)rb_aux2_note(&st, (i & 1u) ? RB_AUX2_OP_READ : RB_AUX2_OP_WRITE,
                           0x8000u + i, 0x100u + i);
    rb_aux2_pack_first(&st, wf);
    ck(wf[0] == st.events && wf[1] == RB_AUX2_FIRST_CAP && wf[2] == st.first_over &&
       wf[3] == st.runs, "pack first: header");
    ck(wf[RB_AUX2_HDR_DW + 0u] == RB_AUX2_OP_WRITE && wf[RB_AUX2_HDR_DW + 1u] == 0x8000u &&
       wf[RB_AUX2_HDR_DW + 2u] == 0x100u && wf[RB_AUX2_HDR_DW + 3u] == 1u,
       "pack first: run 0 (op, dw, val, rep)");
    rb_aux2_pack_last(&st, wl);
    ck(wl[1] == RB_AUX2_LAST_CAP && wl[2] == 3u && wl[3] == st.runs, "pack last: header");
    /* Slot 3 holds run 3 (slots are stored in slot order). */
    ck(wl[RB_AUX2_HDR_DW + 4u * 3u + 1u] == 0x8000u + 3u &&
       wl[RB_AUX2_HDR_DW + 4u * 3u + 2u] == 0x100u + 3u, "pack last: slot 3 is run 3");
    ck(RB_AUX2_FIRST_DW == 4u + 4u * 1024u && RB_AUX2_LAST_DW == 4u + 4u * 4096u,
       "pack: blob sizes are 1024 and 4096 runs");
    ck(rb_aux2_ring_start(RB_AUX2_LAST_CAP, 3u) == 3u, "start: a full ring starts at head");
    ck(rb_aux2_ring_start(5u, 3u) == 0u, "start: a partly filled ring starts at 0");
}

int aux2rec_tests(void) {
    int before = fails;
    case_collapse();
    case_order();
    case_first_cap();
    case_ring_wrap();
    case_repeat_after_full();
    case_cadence();
    case_saturation();
    case_pack();
    printf("aux2rec: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef AUX2REC_TEST_MAIN
int main(void) {
    int n = aux2rec_tests();
    return n ? 1 : 0;
}
#endif
