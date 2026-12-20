/* 3bnd-db: -rbgputxlog per-transaction step recorder (src/common/rb_txlog.h).
 *
 * Checks the pure logic only: the arm decision, the entry-prologue guard, the pointer
 * floors, the executeTransaction return classes, the current-transaction flag, the
 * enter and leave records (ring by ID, saturation), the change-only log rule with its
 * cap, and the NVRAM note rule (one note per change of the last state, capped). The
 * hooks, the route and the publish are in the plugin and are checked by the build.
 *
 * Break-it guards (rule 48), one per guard, labels cited in the test:
 *   T1  the prologue refuses a branch in the first five bytes.
 *   T2  a pointer below its floor (a kext address) is refused for a heap object.
 *   T3  a NULL txn never sets F_TXN and never reads an ID.
 *   T4  the arm needs the boot-arg AND not stock.
 *   T5  gate-A and gate-C return codes stay distinct from the framebuffer raw class.
 *   T6  the current flag needs a non-NULL txn equal to the pipe's current one.
 *   T7  the ring holds RB_TXLOG_RING IDs; the pending ID does not take a new slot.
 *   T8  the log line cap holds, and an unchanged return is not logged after FIRST.
 *   T9  the NVRAM note is not due while the last state is unchanged.
 *   T10 counters saturate instead of wrapping.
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

int txlog_tests(void)
{
    static rb_txlog_t st;
    static const uint8_t good[6]    = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    static const uint8_t branch4[6] = { 0x55, 0x48, 0x89, 0xe5, 0x74, 0x0a };
    static const uint8_t branch0[6] = { 0xe9, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    static const uint8_t wrong4[6]  = { 0x55, 0x48, 0x89, 0xe5, 0x40, 0x57 };
    uint32_t i, n, before;
    rb_txlog_ent_t *e;

    /* ---- layout: the blob the refresh thread publishes ---- */
    CK(sizeof(rb_txlog_ent_t) == 28);
    CK(offsetof(rb_txlog_t, ring) == 128);
    CK(sizeof(rb_txlog_t) == 128 + RB_TXLOG_RING * 28);
    CK(RB_TXLOG_OFF_TXN_ID == 0x54u);
    CK(RB_TXLOG_OFF_PIPE_CUR == 0x248u);
    CK(RB_TXLOG_OFF_PIPE_FBIX == 0x284u);

    /* ---- T1: prologue ---- */
    CK(rb_txlog_prologue_ok(good, 6) == 1);
    CK(rb_txlog_prologue_ok(branch4, 6) == 0);   /* T1: a branch at byte 4 is refused */
    CK(rb_txlog_prologue_ok(branch0, 6) == 0);
    CK(rb_txlog_prologue_ok(wrong4, 6) == 0);
    CK(rb_txlog_prologue_ok(good, 4) == 0);      /* too few bytes */
    CK(rb_txlog_prologue_ok(NULL, 6) == 0);

    /* ---- T2: pointer floors ---- */
    CK(rb_txlog_ptr_ok(0u, HEAP_FLOOR) == 0);
    CK(rb_txlog_ptr_ok(0xffffff7f80100000ULL, HEAP_FLOOR) == 0);  /* T2: a kext address is not a heap object */
    CK(rb_txlog_ptr_ok(0xffffff8000001000ULL, HEAP_FLOOR) == 1);
    CK(rb_txlog_ptr_ok(0xffffff7f80100000ULL, KEXT_FLOOR) == 1);

    /* ---- T4: arm decision ---- */
    CK(rb_txlog_armed(1, 0) == 1u);
    CK(rb_txlog_armed(0, 0) == 0u);
    CK(rb_txlog_armed(1, 1) == 0u);              /* T4: stock refuses even with the arg */
    CK(rb_txlog_armed(0, 1) == 0u);

    /* ---- T5: executeTransaction return classes ---- */
    CK(rb_txlog_exec_class(0u) == RB_TXLOG_X_PASS);
    CK(rb_txlog_exec_class(0xe00002c2u) == RB_TXLOG_X_NULLTXN);
    CK(rb_txlog_exec_class(0xe00002c7u) == RB_TXLOG_X_NOTREADY);
    CK(rb_txlog_exec_class(0xe00002bcu) == RB_TXLOG_X_VT198);
    CK(rb_txlog_exec_class(0xe00002d6u) == RB_TXLOG_X_FBRAW);   /* timeout-class raw */
    CK(rb_txlog_exec_class(0xe00002d8u) == RB_TXLOG_X_FBRAW);   /* NotReady-class raw */
    CK(rb_txlog_exec_class(0xe0014042u) == RB_TXLOG_X_OTHER);   /* sub_iokit_graphics, not e00002xx */
    CK(rb_txlog_exec_class(0x12345678u) == RB_TXLOG_X_OTHER);
    CK(RB_TXLOG_X_PASS != RB_TXLOG_X_NONE && RB_TXLOG_X_NOTREADY != RB_TXLOG_X_FBRAW);

    /* ---- T6: current flag ---- */
    CK(rb_txlog_cur_flag(0u, 0u) == 0u);         /* T6: a NULL txn is never current */
    CK(rb_txlog_cur_flag(0x1000u, 0x2000u) == 0u);
    CK(rb_txlog_cur_flag(0x2000u, 0x2000u) == RB_TXLOG_F_CUR);

    /* ---- init and one leave/enter pair ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    CK(st.ver == RB_TXLOG_VER && st.armed == 1u && st.routed == 1u && st.why == 0u);
    CK(st.last_id == RB_TXLOG_ID_NONE && st.lines == 0u && st.notes == 0u);
    CK(rb_txlog_sig(&st) != 0u);
    n = rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, RB_TXLOG_F_FLAG | rb_txlog_cur_flag(0x10u, 0x10u));
    CK(n == 1u && st.total[RB_TXLOG_EXEC] == 1u);
    rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002c7u);
    CK(st.out[RB_TXLOG_EXEC] == 1u);
    CK(st.last_exec_cls == RB_TXLOG_X_NOTREADY && st.last_exec_ret == 0xe00002c7u);
    e = NULL;
    for (i = 0u; i < RB_TXLOG_RING; i++) {
        if (st.ring[i].id == 1u) e = &st.ring[i];
    }
    CK(e != NULL);
    if (e) {
        CK((e->flags & RB_TXLOG_F_IN(RB_TXLOG_EXEC)) != 0u);
        CK((e->flags & RB_TXLOG_F_OUT(RB_TXLOG_EXEC)) != 0u);
        CK((e->flags & RB_TXLOG_F_FLAG) != 0u);
        CK((e->flags & RB_TXLOG_F_TXN) != 0u);
        CK((e->flags & RB_TXLOG_F_CUR) != 0u);
        CK(e->exec_ret == 0xe00002c7u);
    }

    /* T3: a refused txn pointer never reads an ID and never sets F_TXN */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    rb_txlog_enter(&st, RB_TXLOG_CMP, 0, 0xdeadu, 0u);
    CK(st.last_id == RB_TXLOG_ID_NONE);          /* T3 */
    for (i = 0u; i < RB_TXLOG_RING; i++)
        CK((st.ring[i].flags & RB_TXLOG_F_TXN) == 0u);

    /* ---- T7: ring by ID ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    for (i = 0u; i < 1000u; i++) {                   /* the pending ID repeats */
        rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, 0u);
        rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002c7u);
    }
    n = 0u;
    for (i = 0u; i < RB_TXLOG_RING; i++) if (st.ring[i].id == 1u) n++;
    CK(n == 1u);                                     /* T7: one slot for one ID */
    for (i = 2u; i < 2u + 40u; i++)                  /* 40 more IDs wrap the ring */
        rb_txlog_enter(&st, RB_TXLOG_SUBMIT, 1, i, 0u);
    CK(st.ring_next < RB_TXLOG_RING);
    n = 0u;
    for (i = 0u; i < RB_TXLOG_RING; i++) if (st.ring[i].id != RB_TXLOG_ID_NONE) n++;
    CK(n <= RB_TXLOG_RING);

    /* ---- T10: saturation ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    st.total[RB_TXLOG_SUBMIT] = 0xffffffffu;
    st.seq = 0xffffffffu;
    before = rb_txlog_enter(&st, RB_TXLOG_SUBMIT, 0, 0u, 0u);
    CK(before == 0xffffffffu && st.total[RB_TXLOG_SUBMIT] == 0xffffffffu);   /* T10 */
    CK(st.seq == 0xffffffffu);

    /* ---- T8: change-only log rule and its cap ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    {
        int logged_first = 0, logged_same_after = 0, logged_change = 0;
        for (i = 1u; i <= 200u; i++) {
            uint32_t seen = rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, 0u);
            int w = rb_txlog_want_line(&st, RB_TXLOG_EXEC, seen, 0, 0u);
            rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002c7u);
            int lw = rb_txlog_want_line(&st, RB_TXLOG_EXEC, st.out[RB_TXLOG_EXEC], 1, 0xe00002c7u);
            if (i <= RB_TXLOG_FIRST) {
                if (w) logged_first++;
            } else {
                if (w || lw) logged_same_after++;
            }
        }
        CK(logged_first == (int)RB_TXLOG_FIRST);
        CK(logged_same_after == 0);               /* T8: unchanged return is quiet after FIRST */
        CK(st.lines <= RB_TXLOG_LINE_CAP);
        /* a change in the return logs once */
        {
            uint32_t seen = rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, 0u);
            (void)rb_txlog_want_line(&st, RB_TXLOG_EXEC, seen, 0, 0u);
            rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002bcu);
            logged_change = rb_txlog_want_line(&st, RB_TXLOG_EXEC, st.out[RB_TXLOG_EXEC], 1, 0xe00002bcu);
        }
        CK(logged_change == 1);
    }
    /* the cap: no more than LINE_CAP lines, the rest counted as dropped */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    for (i = 0u; i < RB_TXLOG_LINE_CAP + 50u; i++) {
        /* a different return each time, so every event would be a change */
        (void)rb_txlog_want_line(&st, RB_TXLOG_CMP, 1u, 1, i & 1u);
    }
    CK(st.lines == RB_TXLOG_LINE_CAP);
    CK(st.lines_dropped >= 1u);
    CK(st.lines + st.lines_dropped >= RB_TXLOG_LINE_CAP + 1u);

    /* a stuck boot: the same return forever writes FIRST lines and no more */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    for (i = 0u; i < 5000u; i++) {
        uint32_t seen = rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, 0u);
        (void)rb_txlog_want_line(&st, RB_TXLOG_EXEC, seen, 0, 0u);
        rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002c7u);
        (void)rb_txlog_want_line(&st, RB_TXLOG_EXEC, st.out[RB_TXLOG_EXEC], 1, 0xe00002c7u);
    }
    CK(st.lines <= RB_TXLOG_FIRST * 2u + 1u);

    /* ---- T9: NVRAM note due only when the last state moved, capped ---- */
    rb_txlog_init(&st, 1u, 1u, RB_TXLOG_WHY_OK);
    rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, 0u);
    rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002c7u);
    CK(rb_txlog_note_due(&st) == 1);                 /* first state: due */
    rb_txlog_note_done(&st, 1);
    CK(st.notes == 1u && rb_txlog_note_due(&st) == 0);
    rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, 0u);
    rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002c7u);
    CK(rb_txlog_note_due(&st) == 0);                 /* T9: same ID, same return: still not due */
    for (i = 0u; i < 100u; i++) {
        rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, 0u);
        rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002c7u);
    }
    CK(rb_txlog_note_due(&st) == 0);
    rb_txlog_enter(&st, RB_TXLOG_EXEC, 1, 1u, 0u);
    rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002d8u);
    CK(rb_txlog_note_due(&st) == 1);                 /* the return moved: due */
    rb_txlog_note_done(&st, 0);                      /* refused write: sig taken, not retried */
    CK(rb_txlog_note_due(&st) == 0 && st.notes == 1u && st.notes_dropped == 1u);
    for (i = 0u; i < RB_TXLOG_NOTE_CAP + 5u; i++) {
        rb_txlog_leave(&st, RB_TXLOG_EXEC, 1, 1u, 0xe00002c2u + (i & 1u) * 5u);
        if (rb_txlog_note_due(&st)) rb_txlog_note_done(&st, 1);
    }
    CK(st.notes <= RB_TXLOG_NOTE_CAP);               /* T9: capped */

    printf("txlog: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails;
}
