/* 3bnd-db: -rbgputxlog per-transaction step recorder (src/common/rb_txlog.h).
 *
 * Checks the pure logic: the arm decision, the entry-prologue guard, the pointer
 * floors, the executeTransaction return classes, the current flag, the panel
 * (framebufferIndex 0) exclusion, the (fbix,id) ring with completed-first eviction,
 * the stuck evidence and episode rules, the class note gap and cap, the independence
 * of the two note budgets, and the change-only line rule.
 *
 * Break-it guards (rule 48), each mutated in a copy of the header and caught (journal 3bnd-db):
 *   T1  prologue refuses a branch in the first five bytes.
 *   T2  pointer below its floor is refused for a heap object.
 *   T3  arm needs the boot-arg AND not stock.
 *   T4  gate-A code stays distinct from the framebuffer raw class.
 *   T5  current flag needs a non-NULL txn equal to the pipe's current one.
 *   T6  panel (fbix 0) only counts: never enters the ring, the lines or the state.
 *   T7  an unreadable framebufferIndex is recorded, not dropped.
 *   T8  the ring is keyed by (fbix, id): the same ID on two pipes is two entries.
 *   T9  eviction takes a completed entry before an incomplete one.
 *   T10 a stuck candidate needs age >= STUCK_MS.
 *   T11 a submitted transaction nobody checked is not stuck.
 *   T12 one stuck note per episode; a repeating stall writes one.
 *   T13 an external completion ends the episode.
 *   T14 the class signature ignores last_id (healthy traffic does not re-note).
 *   T15 class notes are at least CLASS_GAP_MS apart.
 *   T16 class notes are capped at CLASS_CAP (40 s of flapping cannot exceed it).
 *   T17 the stuck note does not depend on the class budget.
 *   T18 the line rule: panel and seen-0 events never log; change-only after FIRST.
 *   T19 counters saturate.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>

#include "../../src/common/rb_txlog.h"

static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL txlog: %s (line %d)\n", #c, __LINE__); fails++; } } while (0)

int txlog_tests(void);

#define HEAP_FLOOR 0xffffff8000000000ULL
#define KEXT_FLOOR 0xffffff7f80000000ULL
#define PIPE1 1u
#define PIPE2 2u

static rb_txlog_ent_t *find_ent(rb_txlog_t *st, uint32_t fbix, uint32_t id)
{
    uint32_t i;
    for (i = 0u; i < RB_TXLOG_RING; i++) {
        if (st->ring[i].seq != 0u && st->ring[i].fbix == fbix && st->ring[i].id == id)
            return &st->ring[i];
    }
    return NULL;
}

static uint32_t count_ents(rb_txlog_t *st)
{
    uint32_t i, n = 0u;
    for (i = 0u; i < RB_TXLOG_RING; i++)
        if (st->ring[i].seq != 0u) n++;
    return n;
}

/* One complete external transaction on fbix: submit, perform, exec, completion=1. */
static void txn_ok(rb_txlog_t *st, uint32_t fbix, uint32_t id, uint32_t now)
{
    rb_txlog_enter(st, RB_TXLOG_SUBMIT, 1, id, fbix, 0u, now);
    rb_txlog_leave(st, RB_TXLOG_SUBMIT, 1, id, fbix, 0u, now);
    rb_txlog_enter(st, RB_TXLOG_EXEC, 1, id, fbix, RB_TXLOG_F_FLAG, now);
    rb_txlog_leave(st, RB_TXLOG_EXEC, 1, id, fbix, 0u, now);
    rb_txlog_enter(st, RB_TXLOG_CMP, 1, id, fbix, 0u, now);
    rb_txlog_leave(st, RB_TXLOG_CMP, 1, id, fbix, 1u, now);
}

/* One checked-and-incomplete external transaction: exec NOTREADY, completion 0. */
static void txn_stuck_check(rb_txlog_t *st, uint32_t fbix, uint32_t id, uint32_t now)
{
    rb_txlog_enter(st, RB_TXLOG_EXEC, 1, id, fbix, RB_TXLOG_F_FLAG, now);
    rb_txlog_leave(st, RB_TXLOG_EXEC, 1, id, fbix, RB_TXLOG_RC_NOTREADY, now);
    rb_txlog_enter(st, RB_TXLOG_CMP, 1, id, fbix, 0u, now);
    rb_txlog_leave(st, RB_TXLOG_CMP, 1, id, fbix, 0u, now);
}

int txlog_tests(void)
{
    static rb_txlog_t st;
    static const uint8_t good[6]    = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    static const uint8_t branch4[6] = { 0x55, 0x48, 0x89, 0xe5, 0x74, 0x0a };
    static const uint8_t branch0[6] = { 0xe9, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    static const uint8_t wrong4[6]  = { 0x55, 0x48, 0x89, 0xe5, 0x40, 0x57 };
    uint32_t i, n, sig0, t;
    int idx;

    /* ---- layout ---- */
    CK(sizeof(rb_txlog_ent_t) == 36);
    CK(offsetof(rb_txlog_t, ring) == 148);
    CK(sizeof(rb_txlog_t) == 148 + RB_TXLOG_RING * 36);
    CK(RB_TXLOG_OFF_TXN_ID == 0x54u && RB_TXLOG_OFF_PIPE_CUR == 0x248u && RB_TXLOG_OFF_PIPE_FBIX == 0x284u);

    /* ---- T1 prologue ---- */
    CK(rb_txlog_prologue_ok(good, 6) == 1);
    CK(rb_txlog_prologue_ok(branch4, 6) == 0);
    CK(rb_txlog_prologue_ok(branch0, 6) == 0);
    CK(rb_txlog_prologue_ok(wrong4, 6) == 0);
    CK(rb_txlog_prologue_ok(good, 4) == 0);
    CK(rb_txlog_prologue_ok(NULL, 6) == 0);

    /* ---- T2 floors ---- */
    CK(rb_txlog_ptr_ok(0u, HEAP_FLOOR) == 0);
    CK(rb_txlog_ptr_ok(0xffffff7f80100000ULL, HEAP_FLOOR) == 0);
    CK(rb_txlog_ptr_ok(0xffffff8000001000ULL, HEAP_FLOOR) == 1);
    CK(rb_txlog_ptr_ok(0xffffff7f80100000ULL, KEXT_FLOOR) == 1);

    /* ---- T3 arm ---- */
    CK(rb_txlog_armed(1, 0) == 1u);
    CK(rb_txlog_armed(0, 0) == 0u);
    CK(rb_txlog_armed(1, 1) == 0u);
    CK(rb_txlog_armed(0, 1) == 0u);

    /* ---- T4 exec classes ---- */
    CK(rb_txlog_exec_class(0u) == RB_TXLOG_X_PASS);
    CK(rb_txlog_exec_class(0xe00002c2u) == RB_TXLOG_X_NULLTXN);
    CK(rb_txlog_exec_class(0xe00002c7u) == RB_TXLOG_X_NOTREADY);
    CK(rb_txlog_exec_class(0xe00002bcu) == RB_TXLOG_X_VT198);
    CK(rb_txlog_exec_class(0xe00002d6u) == RB_TXLOG_X_FBRAW);
    CK(rb_txlog_exec_class(0xe00002d8u) == RB_TXLOG_X_FBRAW);
    CK(rb_txlog_exec_class(0xe0014042u) == RB_TXLOG_X_OTHER);
    CK(rb_txlog_exec_class(0x12345678u) == RB_TXLOG_X_OTHER);

    /* ---- T5 current flag ---- */
    CK(rb_txlog_cur_flag(0u, 0u) == 0u);
    CK(rb_txlog_cur_flag(0x1000u, 0x2000u) == 0u);
    CK(rb_txlog_cur_flag(0x2000u, 0x2000u) == RB_TXLOG_F_CUR);

    /* ---- T6 panel only counts ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    sig0 = rb_txlog_class_sig(&st);
    for (i = 0u; i < 1100u; i++) {
        rb_txlog_enter(&st, RB_TXLOG_CMP, 1, 7u, RB_TXLOG_PANEL_FBIX, 0u, i);
        rb_txlog_leave(&st, RB_TXLOG_CMP, 1, 7u, RB_TXLOG_PANEL_FBIX, 0u, i);
    }
    CK(st.panel == 2200u);                              /* T6: both directions counted */
    CK(count_ents(&st) == 0u);                          /* never in the ring */
    CK(st.total[RB_TXLOG_CMP] == 0u && st.out[RB_TXLOG_CMP] == 0u);
    CK(st.lines == 0u && st.last_fbix == RB_TXLOG_FBIX_NONE);
    CK(rb_txlog_class_sig(&st) == sig0);
    CK(rb_txlog_stuck_scan(&st, 100000u) == -1);         /* panel never stuck */
    CK(rb_txlog_class_due(&st, 0u) == 0);                /* panel never a class change */

    /* ---- T7 unreadable index is recorded ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    rb_txlog_enter(&st, RB_TXLOG_SUBMIT, 0, RB_TXLOG_ID_NONE, RB_TXLOG_FBIX_NONE, 0u, 0u);
    CK(st.total[RB_TXLOG_SUBMIT] == 1u);                 /* T7 */
    CK(find_ent(&st, RB_TXLOG_FBIX_NONE, RB_TXLOG_ID_NONE) != NULL);

    /* ---- T8 ring keyed by (fbix, id) ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    txn_ok(&st, PIPE1, 1u, 0u);
    txn_ok(&st, PIPE2, 1u, 0u);
    CK(find_ent(&st, PIPE1, 1u) != NULL && find_ent(&st, PIPE2, 1u) != NULL);  /* T8 */
    CK(count_ents(&st) == 2u);
    CK(st.last_fbix == PIPE2 && st.last_id == 1u);

    /* ---- T9 eviction: completed before incomplete ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    txn_stuck_check(&st, PIPE1, 100u, 0u);               /* incomplete, the oldest */
    for (i = 0u; i < RB_TXLOG_RING - 1u; i++)
        txn_ok(&st, PIPE1, 200u + i, 1u + i);            /* completed */
    CK(count_ents(&st) == RB_TXLOG_RING);
    txn_ok(&st, PIPE1, 999u, 50u);                       /* needs a slot */
    CK(find_ent(&st, PIPE1, 100u) != NULL);              /* T9: the incomplete one survives */
    CK(find_ent(&st, PIPE1, 999u) != NULL);
    CK(find_ent(&st, PIPE1, 200u) == NULL);              /* the oldest completed went */

    /* ---- T10, T11 stuck evidence ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    txn_stuck_check(&st, PIPE1, 5u, 0u);
    CK(rb_txlog_stuck_scan(&st, 999u) == -1);            /* T10: not yet 1 s */
    CK(rb_txlog_stuck_scan(&st, 1000u) >= 0);
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    rb_txlog_enter(&st, RB_TXLOG_SUBMIT, 1, 6u, PIPE1, 0u, 0u);
    rb_txlog_leave(&st, RB_TXLOG_SUBMIT, 1, 6u, PIPE1, 0u, 0u);
    rb_txlog_enter(&st, RB_TXLOG_PERFORM, 1, 6u, PIPE1, 0u, 0u);
    CK(rb_txlog_stuck_scan(&st, 60000u) == -1);          /* T11: submitted, never checked */
    rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 6u, PIPE1, RB_TXLOG_F_FLAG, 0u);
    CK(rb_txlog_stuck_scan(&st, 1000u) >= 0);            /* entered execute, never returned */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    txn_ok(&st, PIPE1, 7u, 0u);
    CK(rb_txlog_stuck_scan(&st, 60000u) == -1);          /* completed: not stuck */

    /* ---- T12, T13 one note per episode; completion ends it ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    txn_stuck_check(&st, PIPE1, 42u, 0u);
    idx = rb_txlog_stuck_due(&st, 2000u);
    CK(idx >= 0);
    rb_txlog_stuck_done(&st, idx, 1);
    CK(st.stuck_notes == 1u && st.episode_open == 1u);
    /* a repeating stall: the same txn, 1 hour of checks, then new stuck txns */
    for (t = 0u; t < 3600u; t++) {
        txn_stuck_check(&st, PIPE1, 42u, 2000u + t * 1000u);
        CK(rb_txlog_stuck_due(&st, 2000u + t * 1000u) == -1);
        if (t % 300u == 0u) {
            txn_stuck_check(&st, PIPE1, 1000u + t, 2000u + t * 1000u);
            CK(rb_txlog_stuck_due(&st, 2000u + t * 1000u + 1500u) == -1);  /* T12: still the episode */
        }
    }
    CK(st.stuck_notes == 1u);                            /* T12 */
    txn_ok(&st, PIPE1, 77u, 4000000u);                   /* an external completion */
    CK(st.episode_open == 0u);                           /* T13 */
    txn_stuck_check(&st, PIPE1, 88u, 4000000u);
    idx = rb_txlog_stuck_due(&st, 4005000u);
    CK(idx >= 0);                                        /* a new episode after completion */
    CK(st.ring[idx].id == 88u);                          /* the newest stuck txn is the one named */
    rb_txlog_stuck_done(&st, idx, 1);
    CK(st.stuck_notes == 2u);
    CK(rb_txlog_stuck_due(&st, 4010000u) == -1);
    /* a noted txn is never noted again: one stuck txn, one episode, then completion */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    txn_stuck_check(&st, PIPE1, 7u, 0u);
    idx = rb_txlog_stuck_due(&st, 2000u);
    CK(idx >= 0);
    rb_txlog_stuck_done(&st, idx, 1);
    txn_ok(&st, PIPE1, 8u, 3000u);                       /* episode closes; txn 7 still checked-0 */
    CK(rb_txlog_stuck_due(&st, 5000u) == -1);            /* NOTED guard: 7 is not re-noted */

    /* ---- T14, T15, T16 class notes ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    txn_ok(&st, PIPE1, 1u, 0u);
    CK(rb_txlog_class_due(&st, 0u) == 1);                /* first state */
    rb_txlog_class_done(&st, 0u, 1);
    CK(st.class_notes == 1u);
    for (i = 2u; i < 500u; i++)                          /* healthy, new IDs every txn */
        txn_ok(&st, PIPE1, i, i);
    CK(rb_txlog_class_due(&st, 9000u) == 0);             /* T14: same class, new IDs: not due */
    /* 60 s of worst-case flapping: exec class alternates every second */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    for (t = 0u; t < 60u; t++) {
        uint32_t ret = (t & 1u) ? RB_TXLOG_RC_NOTREADY : 0u;
        rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 3u, PIPE1, 0u, t * 1000u);
        rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 3u, PIPE1, ret, t * 1000u);
        if (rb_txlog_class_due(&st, t * 1000u)) rb_txlog_class_done(&st, t * 1000u, 1);
        if (t == 19u) CK(st.class_notes <= 10u);        /* T15: 20 s at most 10 */
    }
    CK(st.class_notes == RB_TXLOG_CLASS_CAP);            /* T16: 60 s of flapping stops at the cap */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 3u, PIPE1, 0u, 0u);
    rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 3u, PIPE1, 0u, 0u);
    rb_txlog_class_done(&st, 0u, 1);
    rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 3u, PIPE1, 0u, 0u);
    rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 3u, PIPE1, RB_TXLOG_RC_NOTREADY, 0u);
    CK(rb_txlog_class_due(&st, 500u) == 0);              /* T15: within the gap */
    CK(rb_txlog_class_due(&st, 2000u) == 1);

    /* ---- T17 budgets independent ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    st.class_notes = RB_TXLOG_CLASS_CAP;                 /* class budget gone */
    txn_stuck_check(&st, PIPE1, 9u, 0u);
    CK(rb_txlog_stuck_due(&st, 5000u) >= 0);             /* T17: the stuck note still due */
    CK(rb_txlog_class_due(&st, 5000u) == 0);

    /* ---- T18 line rule ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    CK(rb_txlog_want_line(&st, RB_TXLOG_CMP, 0u, 0, 0u) == 0);   /* T18: seen 0 never logs */
    CK(rb_txlog_want_line(&st, RB_TXLOG_CMP, 0u, 1, 1u) == 0);
    {
        int first = 0, after = 0, change = 0;
        for (i = 1u; i <= 200u; i++) {
            uint32_t seen = rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, PIPE1, 0u, i);
            int w = rb_txlog_want_line(&st, RB_TXLOG_EXEC, seen, 0, 0u);
            rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, PIPE1, 0xe00002c7u, i);
            int lw = rb_txlog_want_line(&st, RB_TXLOG_EXEC, st.out[RB_TXLOG_EXEC], 1, 0xe00002c7u);
            if (i <= RB_TXLOG_FIRST) { if (w) first++; }
            else if (w || lw) after++;
        }
        CK(first == (int)RB_TXLOG_FIRST);
        CK(after == 0);
        rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, PIPE1, 0xe00002bcu, 300u);
        change = rb_txlog_want_line(&st, RB_TXLOG_EXEC, st.out[RB_TXLOG_EXEC], 1, 0xe00002bcu);
        CK(change == 1);
    }
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    for (i = 0u; i < RB_TXLOG_LINE_CAP + 50u; i++)
        (void)rb_txlog_want_line(&st, RB_TXLOG_CMP, 1u, 1, i & 1u);
    CK(st.lines == RB_TXLOG_LINE_CAP);
    CK(st.lines_dropped >= 1u);

    /* ---- T19 saturation ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    st.total[RB_TXLOG_SUBMIT] = 0xffffffffu;
    st.seq = 0xffffffffu;
    n = rb_txlog_enter(&st, RB_TXLOG_SUBMIT, 0, 0u, PIPE1, 0u, 0u);
    CK(n == 0xffffffffu && st.total[RB_TXLOG_SUBMIT] == 0xffffffffu && st.seq == 0xffffffffu);

    printf("txlog: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails;
}
