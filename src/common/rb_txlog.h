/* SPDX-License-Identifier: MIT */
/* rb_txlog.h - 3bnd-db: -rbgputxlog, per-transaction step recorder (recording only).
 *
 * Question: for a pipe transaction that never completes (3bnd-cs, cr, cz:
 * "isTransactionComplete()=0", then the stamp timeout), which step was reached and
 * what each completion check returned. Static reading at 25G342 (AMDRadeonX6000
 * UUID 1540D089-EE2D-3339-B5A8-2024F9E38581, IOAcceleratorFamily2 from
 * SystemKernelExtensions.kc), journal 3bnd-db:
 *
 *   submitTransaction   (AMD)  counter, optional channel flush, tail call to a global.
 *   performTransaction  (AMD)  calls executeTransaction(pipe, txn, 1).
 *   executeTransaction  (AMD)  gate A: (pipe+0x330)->vt[0x190](fbIdx) true, else 0xe00002c7
 *                              (txn non-NULL) or 0xe00002c2 (txn NULL).
 *                              gate B: fb(pipe+0x98)->vt[0xa30](fb,'amtr') must be 0,
 *                              else its raw code is returned.
 *                              gate C: (pipe+0x330)->vt[0x198](fbIdx, txn, ...) true,
 *                              else 0xe00002bc.
 *                              then the stamp path (fb->vt[0xa28]).
 *   isTransactionComplete (AMD) gate 1: (pipe+0x328)->vt[0x2a0] false -> complete.
 *                              gate 2: (pipe+0x330)->vt[0x190](fbIdx) false -> not.
 *                              gate 3: txn == pipe+0x248 (current): 'amtr' == 0 -> complete;
 *                              non-current txn: a global's vt[0x8c0] (unresolved).
 *
 * The hooks never call a virtual gate (those may have side effects), so gate VALUES
 * are not recorded; the exec return, the completion bool and the entered/left hooks
 * are. A hook entered and never left is a result (stuck inside the original).
 *
 * FRAMEBUFFER INDEX (3bnd-db, revised after the control boot). framebufferIndex 0 is
 * the internal panel. Its ~1100 transactions per boot would fill every budget, so
 * index 0 is COUNTED ONLY (one total, st->panel). It never enters the ring, the line
 * budget, the last_* state, or the note signature. Every other index, and an
 * unreadable one (RB_TXLOG_FBIX_NONE), is recorded. The ring is keyed by (fbix, id):
 * txn IDs repeat across pipes.
 *
 * NOTES (NVRAM, the only record that survives a hard reset, rule 10). Two variables,
 * two budgets, so neither can use up the other:
 *   rbgpu-txlog   CLASS note, on a change of the last external state (fbix, exec
 *                 class, completion bool). At most RB_TXLOG_CLASS_CAP per boot and at
 *                 least RB_TXLOG_CLASS_GAP_MS apart. Healthy traffic changes the state
 *                 only occasionally, and 20 s can write at most 10 of the 16.
 *   rbgpu-txstuck STUCK note, one per EPISODE: a transaction on a non-panel pipe with
 *                 completion checked and returning 0 (or entered execute and never
 *                 returned) for RB_TXLOG_STUCK_MS. An episode ends only when an
 *                 external completion returns 1. A repeating stall therefore writes
 *                 one stuck note, and cannot touch the class budget. At most
 *                 RB_TXLOG_STUCK_CAP per boot.
 * A transaction that is submitted but never checked is NOT stuck: the completion
 * check is the evidence, and an unchecked transaction has none.
 *
 * Refusal codes (rule 14), published as txlog_why:
 *   0 routed      1 disarmed (no -rbgputxlog, or stock)
 *   2 solve or prologue refused      3 routeMultiple refused
 *
 * Pointer floors (rule 19): the pipe and the txn are kalloc objects (at or above
 * RB_FBSTUBS_HEAP_FLOOR). Offsets are the 25G342 reads, not portable.
 *
 * Pure logic, shared by the plugin and tools/hosttest/txlog_test.c. Freestanding.
 */
#ifndef RB_TXLOG_H
#define RB_TXLOG_H

#include <stdint.h>

#define RB_TXLOG_VER            2u
#define RB_TXLOG_RING           16u     /* transactions kept, keyed by (fbix, id) */
#define RB_TXLOG_FIRST          16u     /* events per step logged before change-only */
#define RB_TXLOG_LINE_CAP       160u    /* staged log lines per boot */
#define RB_TXLOG_CLASS_CAP      16u     /* NVRAM class notes per boot (rbgpu-txlog) */
#define RB_TXLOG_STUCK_CAP      8u      /* NVRAM stuck notes per boot (rbgpu-txstuck) */
#define RB_TXLOG_CLASS_GAP_MS   2000u   /* minimum spacing of class notes */
#define RB_TXLOG_STUCK_MS       1000u   /* age before a checked-and-incomplete txn is stuck */
#define RB_TXLOG_PANEL_FBIX     0u      /* the internal panel: counted only */
#define RB_TXLOG_FBIX_NONE      0xffffffffu  /* pipe pointer refused: unreadable index */
#define RB_TXLOG_PUB_BIT        10u     /* rbgpu_pub_run mask bit (9 PIPELOG, 8 WRANGLER) */
#define RB_TXLOG_PRO_N          5u
#define RB_TXLOG_ID_NONE        0xffffffffu

/* 25G342 offsets. */
#define RB_TXLOG_OFF_TXN_ID     0x54u   /* txn->ID (getter 0x14bb256a) */
#define RB_TXLOG_OFF_PIPE_CUR   0x248u  /* pipe->current transaction */
#define RB_TXLOG_OFF_PIPE_FBIX  0x284u  /* pipe->framebufferIndex (getter 0x14baf0fa) */

/* Steps. */
#define RB_TXLOG_SUBMIT         0u
#define RB_TXLOG_PERFORM        1u
#define RB_TXLOG_EXEC           2u
#define RB_TXLOG_CMP            3u
#define RB_TXLOG_STEPS          4u

/* Flags. Enter and leave bit per step: step*2 (enter), step*2+1 (leave). */
#define RB_TXLOG_F_IN(s)        (1u << ((s) * 2u))
#define RB_TXLOG_F_OUT(s)       (1u << ((s) * 2u + 1u))
#define RB_TXLOG_F_CUR          (1u << 8)   /* completion check: txn is the current one */
#define RB_TXLOG_F_FLAG         (1u << 9)   /* executeTransaction's bool argument was set */
#define RB_TXLOG_F_TXN          (1u << 10)  /* txn pointer checked and its ID read */
#define RB_TXLOG_F_PIPE         (1u << 11)  /* pipe pointer checked and fbIdx read */
#define RB_TXLOG_F_CMPOK        (1u << 12)  /* last completion check returned 1 */
#define RB_TXLOG_F_CMPZ         (1u << 13)  /* last completion check returned 0 */
#define RB_TXLOG_F_NOTED        (1u << 14)  /* a stuck note was taken for this entry */

/* executeTransaction return classes. */
#define RB_TXLOG_X_NONE         0u          /* never left */
#define RB_TXLOG_X_PASS         1u          /* returned 0 */
#define RB_TXLOG_X_NULLTXN      2u          /* gate A, txn NULL: 0xe00002c2 */
#define RB_TXLOG_X_NOTREADY     3u          /* gate A, (pipe+0x330)->vt[0x190] false: 0xe00002c7 */
#define RB_TXLOG_X_VT198        4u          /* gate C, (pipe+0x330)->vt[0x198] false: 0xe00002bc */
#define RB_TXLOG_X_FBRAW        5u          /* other 0xe00002xx: framebuffer raw code (gate B or D) */
#define RB_TXLOG_X_OTHER        6u          /* anything else */

#define RB_TXLOG_RC_NULLTXN     0xe00002c2u
#define RB_TXLOG_RC_NOTREADY    0xe00002c7u
#define RB_TXLOG_RC_VT198       0xe00002bcu

#define RB_TXLOG_WHY_OK         0u
#define RB_TXLOG_WHY_DISARMED   1u
#define RB_TXLOG_WHY_REFUSED    2u          /* solve or prologue */
#define RB_TXLOG_WHY_ROUTE      3u          /* routeMultiple */

/* Entry bytes, checked before the route (rule 2): push rbp; mov rbp,rsp; 0x41 (REX.B). */
static inline int rb_txlog_prologue_ok(const uint8_t *p, uint32_t n)
{
    static const uint8_t want[RB_TXLOG_PRO_N] = { 0x55u, 0x48u, 0x89u, 0xe5u, 0x41u };
    uint32_t i;
    if (p == 0 || n < RB_TXLOG_PRO_N)
        return 0;
    for (i = 0u; i < RB_TXLOG_PRO_N; i++) {
        if (p[i] != want[i])
            return 0;
    }
    return 1;
}

/* A pointer is usable only when non-zero and at or above its floor. */
static inline int rb_txlog_ptr_ok(uint64_t p, uint64_t floor)
{
    return (p != 0u && p >= floor) ? 1 : 0;
}

/* Arm decision: opt-in boot-arg, never on a stock boot. */
static inline uint32_t rb_txlog_armed(int argset, int stock)
{
    return (argset && !stock) ? 1u : 0u;
}

/* executeTransaction's return, classified. A code equal to a gate code is read as that
 * gate; the framebuffer's raw codes (gate B, D) are otherwise RB_TXLOG_X_FBRAW. */
static inline uint32_t rb_txlog_exec_class(uint32_t ret)
{
    if (ret == 0u)                    return RB_TXLOG_X_PASS;
    if (ret == RB_TXLOG_RC_NULLTXN)   return RB_TXLOG_X_NULLTXN;
    if (ret == RB_TXLOG_RC_NOTREADY)  return RB_TXLOG_X_NOTREADY;
    if (ret == RB_TXLOG_RC_VT198)     return RB_TXLOG_X_VT198;
    if ((ret & 0xffffff00u) == 0xe0000200u) return RB_TXLOG_X_FBRAW;
    return RB_TXLOG_X_OTHER;
}

/* F_CUR when a non-NULL txn is the pipe's current transaction. */
static inline uint32_t rb_txlog_cur_flag(uint64_t txn, uint64_t cur)
{
    return (txn != 0u && txn == cur) ? RB_TXLOG_F_CUR : 0u;
}

/* One transaction, keyed by (fbix, id). 9 uint32s: 36 bytes. seq 0 = empty slot. */
typedef struct {
    uint32_t id;          /* txn->ID, or RB_TXLOG_ID_NONE when the pointer was refused */
    uint32_t fbix;        /* framebufferIndex, or RB_TXLOG_FBIX_NONE */
    uint32_t flags;       /* RB_TXLOG_F_* */
    uint32_t sub_ret;     /* submitTransaction's return (leave) */
    uint32_t perf_ret;    /* performTransaction's return (leave) */
    uint32_t exec_ret;    /* executeTransaction's return (leave) */
    uint32_t cmp_ret;     /* isTransactionComplete's bool (leave) */
    uint32_t t_first;     /* uptime ms when the entry was taken */
    uint32_t seq;         /* event number of the last touch; 0 = empty */
} rb_txlog_ent_t;

/* The record the refresh thread publishes as blob RBTxLog. All fields uint32. */
typedef struct {
    uint32_t ver;
    uint32_t armed;
    uint32_t routed;
    uint32_t why;
    uint32_t total[RB_TXLOG_STEPS];     /* external (non-panel) enter events per step */
    uint32_t out[RB_TXLOG_STEPS];       /* external leave events per step */
    uint32_t prev_ret[RB_TXLOG_STEPS];  /* last external leave return per step */
    uint32_t prev_ok[RB_TXLOG_STEPS];
    uint32_t panel;                     /* panel (index 0) events, both directions, saturating */
    uint32_t lines;                     /* staged log lines, <= LINE_CAP */
    uint32_t lines_dropped;
    uint32_t seq;                       /* external events, saturating */
    uint32_t ring_next;
    uint32_t last_fbix;                 /* last external event's index */
    uint32_t last_id;
    uint32_t last_exec_ret;
    uint32_t last_exec_cls;
    uint32_t last_cmp_ret;
    uint32_t class_sig;                 /* signature of the last class note */
    uint32_t class_notes;               /* class notes written, <= CLASS_CAP */
    uint32_t class_ms;                  /* uptime of the last class note */
    uint32_t stuck_notes;               /* stuck notes written, <= STUCK_CAP */
    uint32_t stuck_blocked;             /* stuck candidates not noted (episode open or cap) */
    uint32_t episode_open;              /* 1 from a stuck note until an external completion */
    uint32_t dropped_notes;             /* note writes the caller reported as refused */
    rb_txlog_ent_t ring[RB_TXLOG_RING];
} rb_txlog_t;

static inline void rb_txlog_init(rb_txlog_t *st, uint32_t armed, uint32_t routed, uint32_t why)
{
    uint32_t i;
    if (st == 0)
        return;
    st->ver = RB_TXLOG_VER;
    st->armed = armed ? 1u : 0u;
    st->routed = routed ? 1u : 0u;
    st->why = why;
    for (i = 0u; i < RB_TXLOG_STEPS; i++) {
        st->total[i] = 0u;
        st->out[i] = 0u;
        st->prev_ret[i] = 0u;
        st->prev_ok[i] = 0u;
    }
    st->panel = 0u;
    st->lines = 0u;
    st->lines_dropped = 0u;
    st->seq = 0u;
    st->ring_next = 0u;
    st->last_fbix = RB_TXLOG_FBIX_NONE;
    st->last_id = RB_TXLOG_ID_NONE;
    st->last_exec_ret = 0u;
    st->last_exec_cls = RB_TXLOG_X_NONE;
    st->last_cmp_ret = 0u;
    st->class_sig = 0u;
    st->class_notes = 0u;
    st->class_ms = 0u;
    st->stuck_notes = 0u;
    st->stuck_blocked = 0u;
    st->episode_open = 0u;
    st->dropped_notes = 0u;
    for (i = 0u; i < RB_TXLOG_RING; i++) {
        st->ring[i].id = RB_TXLOG_ID_NONE;
        st->ring[i].fbix = RB_TXLOG_FBIX_NONE;
        st->ring[i].flags = 0u;
        st->ring[i].sub_ret = 0u;
        st->ring[i].perf_ret = 0u;
        st->ring[i].exec_ret = 0u;
        st->ring[i].cmp_ret = 0u;
        st->ring[i].t_first = 0u;
        st->ring[i].seq = 0u;
    }
}

static inline uint32_t rb_txlog_sat_inc(uint32_t v)
{
    return (v == 0xffffffffu) ? v : v + 1u;
}

/* The ring slot for (fbix, id), or the victim for a new one. Victim order: an empty
 * slot; then a COMPLETED entry (oldest first); then an entry without a stuck note
 * (oldest first); then the oldest of all. A stuck entry is kept while anything else
 * can go, so healthy traffic does not overwrite the evidence. */
static inline rb_txlog_ent_t *rb_txlog_slot(rb_txlog_t *st, uint32_t fbix, uint32_t id, uint32_t now)
{
    uint32_t i, best = RB_TXLOG_RING, bestCls = 99u, bestSeq = 0u, cls;
    rb_txlog_ent_t *e;
    for (i = 0u; i < RB_TXLOG_RING; i++) {
        if (st->ring[i].seq != 0u && st->ring[i].fbix == fbix && st->ring[i].id == id)
            return &st->ring[i];
    }
    for (i = 0u; i < RB_TXLOG_RING; i++) {
        if (st->ring[i].seq == 0u)
            cls = 0u;
        else if (st->ring[i].flags & RB_TXLOG_F_CMPOK)
            cls = 1u;
        else if (!(st->ring[i].flags & RB_TXLOG_F_NOTED))
            cls = 2u;
        else
            cls = 3u;
        if (best == RB_TXLOG_RING || cls < bestCls ||
            (cls == bestCls && st->ring[i].seq < bestSeq)) {
            best = i;
            bestCls = cls;
            bestSeq = st->ring[i].seq;
        }
    }
    e = &st->ring[best];
    e->id = id;
    e->fbix = fbix;
    e->flags = 0u;
    e->sub_ret = 0u;
    e->perf_ret = 0u;
    e->exec_ret = 0u;
    e->cmp_ret = 0u;
    e->t_first = now;
    e->seq = 0u;
    st->ring_next = (st->ring_next + 1u) % RB_TXLOG_RING;
    return e;
}

/* Enter event. Index 0 (panel) only counts. Returns the external step count after this
 * event (1-based, saturating), or 0 for the panel. */
static inline uint32_t rb_txlog_enter(rb_txlog_t *st, uint32_t step, int id_ok, uint32_t id,
                                      uint32_t fbix, uint32_t extra, uint32_t now)
{
    rb_txlog_ent_t *e;
    uint32_t fl = RB_TXLOG_F_IN(step) | extra;
    if (st == 0 || step >= RB_TXLOG_STEPS)
        return 0u;
    if (fbix == RB_TXLOG_PANEL_FBIX) {
        st->panel = rb_txlog_sat_inc(st->panel);
        return 0u;
    }
    st->total[step] = rb_txlog_sat_inc(st->total[step]);
    st->seq = rb_txlog_sat_inc(st->seq);
    if (id_ok)
        fl |= RB_TXLOG_F_TXN;
    e = rb_txlog_slot(st, fbix, id_ok ? id : RB_TXLOG_ID_NONE, now);
    e->flags |= fl;
    e->seq = st->seq;
    st->last_fbix = fbix;
    if (id_ok)
        st->last_id = id;
    return st->total[step];
}

/* Leave event: the original returned ret. Index 0 only counts. Returns the external
 * step count after this event, or 0 for the panel. */
static inline uint32_t rb_txlog_leave(rb_txlog_t *st, uint32_t step, int id_ok, uint32_t id,
                                      uint32_t fbix, uint32_t ret, uint32_t now)
{
    rb_txlog_ent_t *e;
    if (st == 0 || step >= RB_TXLOG_STEPS)
        return 0u;
    if (fbix == RB_TXLOG_PANEL_FBIX) {
        st->panel = rb_txlog_sat_inc(st->panel);
        return 0u;
    }
    st->out[step] = rb_txlog_sat_inc(st->out[step]);
    st->seq = rb_txlog_sat_inc(st->seq);
    e = rb_txlog_slot(st, fbix, id_ok ? id : RB_TXLOG_ID_NONE, now);
    e->flags |= RB_TXLOG_F_OUT(step);
    e->seq = st->seq;
    switch (step) {
    case RB_TXLOG_SUBMIT:  e->sub_ret = ret;  break;
    case RB_TXLOG_PERFORM: e->perf_ret = ret; break;
    case RB_TXLOG_EXEC:
        e->exec_ret = ret;
        st->last_exec_ret = ret;
        st->last_exec_cls = rb_txlog_exec_class(ret);
        break;
    case RB_TXLOG_CMP:
        e->cmp_ret = ret;
        st->last_cmp_ret = ret;
        if (ret) {
            e->flags = (e->flags | RB_TXLOG_F_CMPOK) & ~RB_TXLOG_F_CMPZ;
            st->episode_open = 0u;            /* an external completion ends the episode */
        } else {
            e->flags = (e->flags | RB_TXLOG_F_CMPZ) & ~RB_TXLOG_F_CMPOK;
        }
        break;
    default:
        break;
    }
    st->last_fbix = fbix;
    if (id_ok)
        st->last_id = id;
    return st->out[step];
}

/* Which events become a log line (rbgpu_log, staged). Panel events (seen 0) never do.
 * The first RB_TXLOG_FIRST events of a step always log; after that a line is written
 * only when the step's leave return differs from the previous external one. */
static inline int rb_txlog_want_line(rb_txlog_t *st, uint32_t step, uint32_t seen,
                                     int has_ret, uint32_t ret)
{
    int want = 0;
    if (st == 0 || step >= RB_TXLOG_STEPS || seen == 0u)
        return 0;
    if (has_ret) {
        if (!st->prev_ok[step] || st->prev_ret[step] != ret)
            want = 1;
        st->prev_ret[step] = ret;
        st->prev_ok[step] = 1u;
    }
    if (seen <= RB_TXLOG_FIRST)
        want = 1;
    if (!want)
        return 0;
    if (st->lines >= RB_TXLOG_LINE_CAP) {
        if (st->lines_dropped != 0xffffffffu)
            st->lines_dropped++;
        return 0;
    }
    st->lines++;
    return 1;
}

/* CLASS notes: signature of the last external state. The counters and last_id are not
 * in it, so healthy traffic with new transaction IDs does not change it. */
static inline uint32_t rb_txlog_class_sig(const rb_txlog_t *st)
{
    uint32_t h = 2166136261u;
    uint32_t v[3];
    uint32_t i, j;
    v[0] = st->last_fbix;
    v[1] = st->last_exec_cls;
    v[2] = st->last_cmp_ret ? 1u : 0u;
    for (i = 0u; i < 3u; i++) {
        for (j = 0u; j < 4u; j++) {
            h ^= (v[i] >> (j * 8u)) & 0xffu;
            h *= 16777619u;
        }
    }
    return h ? h : 1u;     /* 0 means "never noted" */
}

static inline int rb_txlog_class_due(const rb_txlog_t *st, uint32_t now)
{
    if (st->seq == 0u)                       /* no external event yet: nothing to say */
        return 0;
    if (st->class_notes >= RB_TXLOG_CLASS_CAP)
        return 0;
    if (rb_txlog_class_sig(st) == st->class_sig)
        return 0;
    if (st->class_notes != 0u && now - st->class_ms < RB_TXLOG_CLASS_GAP_MS)
        return 0;
    return 1;
}

static inline void rb_txlog_class_done(rb_txlog_t *st, uint32_t now, int wrote)
{
    if (st == 0)
        return;
    st->class_sig = rb_txlog_class_sig(st);
    st->class_ms = now;
    if (wrote)
        st->class_notes++;
    else if (st->dropped_notes != 0xffffffffu)
        st->dropped_notes++;
}

/* STUCK evidence for one entry: external, not completed, aged, and either the
 * completion check returned 0 or execute was entered and never returned. A submitted
 * transaction nobody checked is not stuck. */
static inline int rb_txlog_stuck_entry(const rb_txlog_ent_t *e, uint32_t now)
{
    if (e->seq == 0u || e->fbix == RB_TXLOG_PANEL_FBIX)
        return 0;
    if (e->flags & RB_TXLOG_F_CMPOK)
        return 0;
    if (!(e->flags & RB_TXLOG_F_CMPZ) &&
        !((e->flags & RB_TXLOG_F_IN(RB_TXLOG_EXEC)) && !(e->flags & RB_TXLOG_F_OUT(RB_TXLOG_EXEC))))
        return 0;
    if (now - e->t_first < RB_TXLOG_STUCK_MS)
        return 0;
    return 1;
}

/* Index of the NEWEST stuck entry (largest t_first) not yet noted, or -1. The newest is
 * the one that is current; an older stuck entry from an earlier stall is still stuck
 * evidence but is not what the note should name. */
static inline int rb_txlog_stuck_scan(const rb_txlog_t *st, uint32_t now)
{
    uint32_t i;
    int best = -1;
    for (i = 0u; i < RB_TXLOG_RING; i++) {
        if (!rb_txlog_stuck_entry(&st->ring[i], now) || (st->ring[i].flags & RB_TXLOG_F_NOTED))
            continue;
        if (best < 0 || st->ring[i].t_first > st->ring[best].t_first)
            best = (int)i;
    }
    return best;
}

/* STUCK note due: a candidate exists, no episode is open, and the stuck budget is not
 * used up. The class budget is not consulted: the two budgets are independent. */
static inline int rb_txlog_stuck_due(const rb_txlog_t *st, uint32_t now)
{
    int idx;
    if (st->episode_open || st->stuck_notes >= RB_TXLOG_STUCK_CAP)
        return -1;
    idx = rb_txlog_stuck_scan(st, now);
    return idx;
}

/* The caller reports the note it wrote (or refused). The episode opens either way, so a
 * refused write is not retried on every refresh. */
static inline void rb_txlog_stuck_done(rb_txlog_t *st, int idx, int wrote)
{
    if (st == 0 || idx < 0 || (uint32_t)idx >= RB_TXLOG_RING)
        return;
    st->ring[idx].flags |= RB_TXLOG_F_NOTED;
    st->episode_open = 1u;
    if (wrote)
        st->stuck_notes++;
    else if (st->dropped_notes != 0xffffffffu)
        st->dropped_notes++;
}

/* The hook asks for a publish only when a note is due (so a stall does not request one
 * per call). Pure reads. */
static inline int rb_txlog_pub_wanted(const rb_txlog_t *st, uint32_t now)
{
    return (rb_txlog_class_due(st, now) || rb_txlog_stuck_due(st, now) >= 0) ? 1 : 0;
}

#endif /* RB_TXLOG_H */
