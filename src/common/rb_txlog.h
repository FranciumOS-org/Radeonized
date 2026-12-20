/* SPDX-License-Identifier: MIT */
/* rb_txlog.h - 3bnd-db: -rbgputxlog, per-transaction step recorder (recording only).
 *
 * Question it answers: for a pipe transaction that never completes (3bnd-cs, cr,
 * cz: "isTransactionComplete()=0", then "sent 0x0"), which step was reached and what
 * each completion check returned. Static reading at 25G342 (AMDRadeonX6000 UUID
 * 1540D089-EE2D-3339-B5A8-2024F9E38581, IOAcceleratorFamily2 from
 * SystemKernelExtensions.kc), journal 3bnd-db:
 *
 *   submitTransaction   (AMD)  counter, optional channel flush, then a tail call
 *                              through a global (unresolved) to the base submit.
 *   performTransaction  (AMD)  calls executeTransaction(pipe, txn, 1).
 *   executeTransaction  (AMD)  gate A: (pipe+0x330)->vt[0x190](fbIdx) must be true.
 *                              gate B: flag set, so fb(pipe+0x98)->vt[0xa30](fb,'amtr')
 *                                      must return 0 (any other return leaves at once).
 *                              gate C: (pipe+0x330)->vt[0x198](fbIdx, txn, ...) must
 *                                      be true, else 0xe00002bc.
 *                              then fb->vt[0xa28] and the stamp path.
 *   isTransactionComplete (AMD) gate 1: (pipe+0x328)->vt[0x2a0] false -> complete.
 *                              gate 2: (pipe+0x330)->vt[0x190](fbIdx) false -> NOT.
 *                              gate 3: txn == pipe+0x248 (current): fb 'amtr' == 0
 *                                      means complete; a non-current txn goes through
 *                                      a global's vt[0x8c0] (unresolved).
 *
 * The hooks are pure readers of their own arguments and of two pipe fields. They
 * never call a virtual gate (those may have side effects), so the gate VALUES are
 * not recorded directly. What is recorded: which hook was entered and returned, the
 * exec return code (classified below, gates A and C have distinct codes), the
 * completion bool and whether the txn was the current one. A hook entered and never
 * left is a result too (the call is stuck inside the original).
 *
 * Refusal codes (rule 14), published as txlog_why:
 *   0 routed      1 disarmed (no -rbgputxlog, or stock)
 *   2 solve or prologue refused      3 routeMultiple refused
 *
 * Pointer floors (rule 19): the pipe and the txn are kalloc objects (at or above
 * RB_FBSTUBS_HEAP_FLOOR). Offsets below are the 25G342 reads, not portable.
 *
 * Pure logic, shared by the plugin and tools/hosttest/txlog_test.c. Freestanding.
 */
#ifndef RB_TXLOG_H
#define RB_TXLOG_H

#include <stdint.h>

#define RB_TXLOG_VER           1u
#define RB_TXLOG_RING          16u     /* transactions kept by ID; oldest replaced */
#define RB_TXLOG_FIRST         16u     /* events per step logged before change-only */
#define RB_TXLOG_LINE_CAP      160u    /* staged log lines per boot (4 steps x FIRST fit) */
#define RB_TXLOG_NOTE_CAP      40u     /* NVRAM notes per boot (each is a flash write) */
#define RB_TXLOG_PUB_BIT       10u     /* rbgpu_pub_run mask bit (9 PIPELOG, 8 WRANGLER) */
#define RB_TXLOG_PRO_N         5u
#define RB_TXLOG_ID_NONE       0xffffffffu

/* 25G342 offsets, AMDRadeonX6000 AMDAccelDisplayPipe and IOAccelDisplayPipeTransaction2. */
#define RB_TXLOG_OFF_TXN_ID    0x54u   /* txn->ID (getter 0x14bb256a) */
#define RB_TXLOG_OFF_PIPE_CUR  0x248u  /* pipe->current transaction */
#define RB_TXLOG_OFF_PIPE_FBIX 0x284u  /* pipe->framebufferIndex (getter 0x14baf0fa) */

/* Steps. */
#define RB_TXLOG_SUBMIT        0u
#define RB_TXLOG_PERFORM       1u
#define RB_TXLOG_EXEC          2u
#define RB_TXLOG_CMP           3u
#define RB_TXLOG_STEPS         4u

/* Flags. Enter and leave bit per step: step*2 (enter), step*2+1 (leave). */
#define RB_TXLOG_F_IN(s)       (1u << ((s) * 2u))
#define RB_TXLOG_F_OUT(s)      (1u << ((s) * 2u + 1u))
#define RB_TXLOG_F_CUR         (1u << 8)   /* completion check: txn is the current one */
#define RB_TXLOG_F_FLAG        (1u << 9)   /* executeTransaction's bool argument was set */
#define RB_TXLOG_F_TXN         (1u << 10)  /* txn pointer checked and its ID read */
#define RB_TXLOG_F_PIPE        (1u << 11)  /* pipe pointer checked and fbIdx read */

/* executeTransaction return classes (rb_txlog_exec_class). */
#define RB_TXLOG_X_NONE        0u          /* never left */
#define RB_TXLOG_X_PASS        1u          /* returned 0 */
#define RB_TXLOG_X_NULLTXN     2u          /* gate A, txn NULL: 0xe00002c2 */
#define RB_TXLOG_X_NOTREADY    3u          /* gate A, (pipe+0x330)->vt[0x190] false: 0xe00002c7 */
#define RB_TXLOG_X_VT198       4u          /* gate C, (pipe+0x330)->vt[0x198] false: 0xe00002bc */
#define RB_TXLOG_X_FBRAW       5u          /* framebuffer's raw code: gate B amtr or the vt[0xa28] stage */
#define RB_TXLOG_X_OTHER       6u          /* anything else */

#define RB_TXLOG_RC_NULLTXN    0xe00002c2u
#define RB_TXLOG_RC_NOTREADY   0xe00002c7u
#define RB_TXLOG_RC_VT198      0xe00002bcu

#define RB_TXLOG_WHY_OK        0u
#define RB_TXLOG_WHY_DISARMED  1u
#define RB_TXLOG_WHY_REFUSED   2u          /* solve or prologue */
#define RB_TXLOG_WHY_ROUTE     3u          /* routeMultiple */

/* Entry bytes, checked before the route (rule 2): push rbp; mov rbp,rsp; 0x41 (REX.B).
 * All four routed functions begin with these five bytes at 25G342. */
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

/* Arm decision: opt-in boot-arg, never on a stock boot (the caller passes stock). */
static inline uint32_t rb_txlog_armed(int argset, int stock)
{
    return (argset && !stock) ? 1u : 0u;
}

/* executeTransaction's return, classified. Gate A and gate C have their own codes;
 * the framebuffer's raw codes (gate B, and the vt[0xa28] stage) are not separable
 * from the return alone, so both are RB_TXLOG_X_FBRAW. */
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

/* One transaction, by ID. 7 uint32s: 28 bytes. */
typedef struct {
    uint32_t id;          /* txn->ID, or RB_TXLOG_ID_NONE when the pointer was refused */
    uint32_t flags;       /* RB_TXLOG_F_* */
    uint32_t sub_ret;     /* submitTransaction's return (leave) */
    uint32_t perf_ret;    /* performTransaction's return (leave) */
    uint32_t exec_ret;    /* executeTransaction's return (leave) */
    uint32_t cmp_ret;     /* isTransactionComplete's bool (leave) */
    uint32_t seq;         /* event number of the last touch */
} rb_txlog_ent_t;

/* The record the refresh thread publishes as blob RBTxLog. All fields uint32,
 * no padding. */
typedef struct {
    uint32_t ver;
    uint32_t armed;
    uint32_t routed;
    uint32_t why;
    uint32_t total[RB_TXLOG_STEPS];     /* enter events per step, saturating */
    uint32_t out[RB_TXLOG_STEPS];       /* leave events per step, saturating */
    uint32_t prev_ret[RB_TXLOG_STEPS];  /* last leave return per step (change test) */
    uint32_t prev_ok[RB_TXLOG_STEPS];   /* 1 once prev_ret is set */
    uint32_t last_id;
    uint32_t last_exec_ret;
    uint32_t last_exec_cls;
    uint32_t last_cmp_ret;
    uint32_t lines;                     /* staged log lines, <= LINE_CAP */
    uint32_t lines_dropped;
    uint32_t seq;                       /* all events, saturating */
    uint32_t ring_next;
    uint32_t note_sig;                  /* signature of the last NVRAM note */
    uint32_t notes;                     /* NVRAM notes written, <= NOTE_CAP */
    uint32_t notes_dropped;
    uint32_t pad;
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
    st->last_id = RB_TXLOG_ID_NONE;
    st->last_exec_ret = 0u;
    st->last_exec_cls = RB_TXLOG_X_NONE;
    st->last_cmp_ret = 0u;
    st->lines = 0u;
    st->lines_dropped = 0u;
    st->seq = 0u;
    st->ring_next = 0u;
    st->note_sig = 0u;
    st->notes = 0u;
    st->notes_dropped = 0u;
    st->pad = 0u;
    for (i = 0u; i < RB_TXLOG_RING; i++) {
        st->ring[i].id = RB_TXLOG_ID_NONE;
        st->ring[i].flags = 0u;
        st->ring[i].sub_ret = 0u;
        st->ring[i].perf_ret = 0u;
        st->ring[i].exec_ret = 0u;
        st->ring[i].cmp_ret = 0u;
        st->ring[i].seq = 0u;
    }
}

static inline uint32_t rb_txlog_sat_inc(uint32_t v)
{
    return (v == 0xffffffffu) ? v : v + 1u;
}

/* Find the ring slot for id, or take the next slot (reset) when none matches. */
static inline rb_txlog_ent_t *rb_txlog_slot(rb_txlog_t *st, uint32_t id)
{
    uint32_t i;
    rb_txlog_ent_t *e;
    for (i = 0u; i < RB_TXLOG_RING; i++) {
        if (st->ring[i].id == id && id != RB_TXLOG_ID_NONE)
            return &st->ring[i];
    }
    e = &st->ring[st->ring_next % RB_TXLOG_RING];
    st->ring_next = (st->ring_next + 1u) % RB_TXLOG_RING;
    e->id = id;
    e->flags = 0u;
    e->sub_ret = 0u;
    e->perf_ret = 0u;
    e->exec_ret = 0u;
    e->cmp_ret = 0u;
    e->seq = 0u;
    return e;
}

/* Enter event. id_ok says the txn pointer was checked and its ID read (id is then
 * the ID); extra carries F_CUR / F_FLAG / F_PIPE as the hook knows them. Returns the
 * step's enter count after this event (1-based, saturating) for the log rule. */
static inline uint32_t rb_txlog_enter(rb_txlog_t *st, uint32_t step, int id_ok,
                                      uint32_t id, uint32_t extra)
{
    rb_txlog_ent_t *e;
    uint32_t fl = RB_TXLOG_F_IN(step) | extra;
    if (st == 0 || step >= RB_TXLOG_STEPS)
        return 0u;
    st->total[step] = rb_txlog_sat_inc(st->total[step]);
    st->seq = rb_txlog_sat_inc(st->seq);
    if (id_ok)
        fl |= RB_TXLOG_F_TXN;
    e = rb_txlog_slot(st, id_ok ? id : RB_TXLOG_ID_NONE);
    e->flags |= fl;
    e->seq = st->seq;
    if (id_ok)
        st->last_id = id;
    return st->total[step];
}

/* Leave event: the hook's original returned ret. Returns the step's leave count. */
static inline uint32_t rb_txlog_leave(rb_txlog_t *st, uint32_t step, int id_ok,
                                      uint32_t id, uint32_t ret)
{
    rb_txlog_ent_t *e;
    if (st == 0 || step >= RB_TXLOG_STEPS)
        return 0u;
    st->out[step] = rb_txlog_sat_inc(st->out[step]);
    st->seq = rb_txlog_sat_inc(st->seq);
    e = rb_txlog_slot(st, id_ok ? id : RB_TXLOG_ID_NONE);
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
        break;
    default:
        break;
    }
    if (id_ok)
        st->last_id = id;
    return st->out[step];
}

/* Which events become a log line (rbgpu_log, staged; drained on the refresh thread).
 * The first RB_TXLOG_FIRST events of a step always log. After that a line is written
 * only when the step's leave return differs from the previous one. Bounded by
 * RB_TXLOG_LINE_CAP. seen is the step's count after the event; has_ret says ret is
 * a leave return (enter events pass 0). */
static inline int rb_txlog_want_line(rb_txlog_t *st, uint32_t step, uint32_t seen,
                                     int has_ret, uint32_t ret)
{
    int want = 0;
    if (st == 0 || step >= RB_TXLOG_STEPS)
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

/* Signature of what the NVRAM note says. It is unchanged while the stall repeats, so
 * a stuck boot writes one note, not one per second. Counters are not in it. */
static inline uint32_t rb_txlog_sig(const rb_txlog_t *st)
{
    uint32_t h = 2166136261u;
    uint32_t v[5];
    uint32_t i, j;
    v[0] = st->last_id;
    v[1] = st->last_exec_ret;
    v[2] = st->last_exec_cls;
    v[3] = st->last_cmp_ret;
    v[4] = st->ring_next;
    for (i = 0u; i < 5u; i++) {
        for (j = 0u; j < 4u; j++) {
            h ^= (v[i] >> (j * 8u)) & 0xffu;
            h *= 16777619u;
        }
    }
    return h ? h : 1u;     /* 0 means "never noted" */
}

/* Due when the signature moved and the boot has NVRAM notes left. Writes nothing. */
static inline int rb_txlog_note_due(const rb_txlog_t *st)
{
    return (rb_txlog_sig(st) != st->note_sig && st->notes < RB_TXLOG_NOTE_CAP) ? 1 : 0;
}

/* The refresh thread calls this after it tries the note. The signature is taken
 * either way, so a refused write is not retried on every refresh. */
static inline void rb_txlog_note_done(rb_txlog_t *st, int wrote)
{
    if (st == 0)
        return;
    st->note_sig = rb_txlog_sig(st);
    if (wrote) {
        st->notes++;
    } else if (st->notes_dropped != 0xffffffffu) {
        st->notes_dropped++;
    }
}

#endif /* RB_TXLOG_H */
