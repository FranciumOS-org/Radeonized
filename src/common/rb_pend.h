/* rb_pend.h - 3bnd-af: the bounded FIFO behind hook-safe diag and log staging.
 * Pure logic, shared by the plugin and hosttest (tools/hosttest/pend_test.c).
 *
 * Why it exists: a DAL register hook runs with a spin lock held. The diag and
 * log paths used to take an IOLock there, and an IOLock is a sleeping mutex: if
 * it is contended the thread blocks with preemption disabled, which panics
 * ("thread_invoke: preemption_level 1 ... blocking while holding a spinlock",
 * Kernel-2026-12-18-011653 and -011801). Producers now only claim a slot here
 * under an IOSimpleLock and copy into the plugin's own array; the refresh thread
 * pops the slots and applies them. This header owns the indices and the two
 * counters and nothing else: no storage, no lock, no allocation.
 *
 * Caller contract: every call happens with the same lock held (the plugin's
 * g_pendLock). rb_pend_push() returns the slot to fill, or -1 when full (the
 * drop is counted, so the reader sees it as a number rather than an absence).
 * rb_pend_pop() returns the next slot to apply, or -1 when empty.
 */
#ifndef RB_PEND_H
#define RB_PEND_H

#include <stdint.h>

typedef struct {
    uint32_t head;     /* next slot to fill */
    uint32_t tail;     /* next slot to apply */
    uint32_t count;    /* slots in use */
    uint32_t cap;      /* 0 until rb_pend_init(): a zero-cap queue drops everything */
    uint32_t dropped;  /* pushes refused because the queue was full (cumulative) */
    uint32_t trunc;    /* text values cut to fit (cumulative, set by the caller) */
} rb_pend_t;

static inline void rb_pend_init(rb_pend_t *p, uint32_t cap) {
    p->head = 0u;
    p->tail = 0u;
    p->count = 0u;
    p->cap = cap;
    p->dropped = 0u;
    p->trunc = 0u;
}

/* 3bnd-ak: `reserve` slots are kept back from this caller, so a flood from one
 * producer class (captured lines) cannot fill the queue for the others. */
static inline int32_t rb_pend_push_reserve(rb_pend_t *p, uint32_t reserve) {
    if (p->cap <= reserve || p->count >= p->cap - reserve) {
        p->dropped++;
        return -1;
    }
    const uint32_t slot = p->head;
    p->head = (p->head + 1u) % p->cap;
    p->count++;
    return (int32_t)slot;
}

static inline int32_t rb_pend_push(rb_pend_t *p) {
    return rb_pend_push_reserve(p, 0u);
}

static inline int32_t rb_pend_pop(rb_pend_t *p) {
    if (p->count == 0u)
        return -1;
    const uint32_t slot = p->tail;
    p->tail = (p->tail + 1u) % p->cap;
    p->count--;
    return (int32_t)slot;
}

/* 3bnd-al: the slot of the i-th queued op, oldest first. The caller keeps
 * i < p->count, under the lock that guards push and pop. */
static inline uint32_t rb_pend_at(const rb_pend_t *p, uint32_t i) {
    return (p->tail + i) % p->cap;
}

static inline void rb_pend_note_trunc(rb_pend_t *p) {
    p->trunc++;
}

/* 3bnd-ak: the coalescing number table. One slot per key, holding the newest set
 * value and the increments made since, so repeats of one key cost one slot. It has
 * its own storage, apart from the line queue above, so a flood of captured log
 * lines cannot evict a number. Caller storage, caller lock, no allocation; linear
 * probing, no deletion. */
#define RB_NUMTAB_KEY 32

typedef struct {
    char     key[RB_NUMTAB_KEY];
    uint64_t val;      /* newest set value, meaningful when set != 0 */
    uint64_t delta;    /* increments since that set, or since the last take */
    uint32_t used;     /* the slot holds a key */
    uint32_t set;      /* a set is waiting to be applied */
} rb_numslot_t;

typedef struct {
    rb_numslot_t *slot;   /* caller storage, cap entries */
    uint32_t cap;
    uint32_t used;        /* keys held */
    uint32_t dropped;     /* sets and increments refused: new key, table full (cumulative) */
    uint32_t coalesced;   /* sets and increments that reused a held key (cumulative) */
} rb_numtab_t;

/* Keys are compared over their first RB_NUMTAB_KEY-1 characters, as the diag table
 * compares them: a longer key is cut, and cut keys match. */
static inline uint32_t rb_numtab_eq(const char *a, const char *b) {
    uint32_t i;
    for (i = 0; i < RB_NUMTAB_KEY - 1; i++) {
        if (a[i] != b[i]) { return 0u; }
        if (a[i] == '\0') { return 1u; }
    }
    return 1u;
}

static inline uint32_t rb_numtab_hash(const char *key) {
    uint32_t h = 2166136261u, i;
    for (i = 0; i < RB_NUMTAB_KEY - 1 && key[i] != '\0'; i++) {
        h ^= (uint8_t)key[i];
        h *= 16777619u;
    }
    return h;
}

static inline void rb_numtab_init(rb_numtab_t *t, rb_numslot_t *slot, uint32_t cap) {
    uint32_t i, k;
    t->slot = slot;
    t->cap = cap;
    t->used = 0u;
    t->dropped = 0u;
    t->coalesced = 0u;
    for (i = 0; i < cap; i++) {
        for (k = 0; k < RB_NUMTAB_KEY; k++) { slot[i].key[k] = '\0'; }
        slot[i].val = 0u;
        slot[i].delta = 0u;
        slot[i].used = 0u;
        slot[i].set = 0u;
    }
}

/* The slot for key, claiming a free one for a new key. Null when the table is full
 * (counted in dropped). */
static inline rb_numslot_t *rb_numtab_slot(rb_numtab_t *t, const char *key) {
    uint32_t n, i, start;
    if (!key || t->cap == 0u) { t->dropped++; return 0; }
    start = rb_numtab_hash(key) % t->cap;
    for (n = 0; n < t->cap; n++) {
        rb_numslot_t *s = &t->slot[(start + n) % t->cap];
        if (s->used && rb_numtab_eq(s->key, key)) {
            t->coalesced++;
            return s;
        }
        if (!s->used) {
            for (i = 0; i < RB_NUMTAB_KEY - 1 && key[i] != '\0'; i++) { s->key[i] = key[i]; }
            s->key[i] = '\0';
            s->used = 1u;
            t->used++;
            return s;
        }
    }
    t->dropped++;
    return 0;
}

/* Returns 1 when the value is held, 0 when refused. */
static inline int rb_numtab_put(rb_numtab_t *t, const char *key, uint64_t val) {
    rb_numslot_t *s = rb_numtab_slot(t, key);
    if (!s) { return 0; }
    s->val = val;
    s->delta = 0u;
    s->set = 1u;
    return 1;
}

static inline int rb_numtab_inc(rb_numtab_t *t, const char *key) {
    rb_numslot_t *s = rb_numtab_slot(t, key);
    if (!s) { return 0; }
    s->delta++;
    return 1;
}

/* The next slot at or after *cursor with something to apply, or -1. *out gets a
 * copy (set, val, delta, key) and the slot is cleared, so each change is applied
 * once. Start a pass with *cursor = 0; one pass ends even if producers keep
 * writing. The caller holds the lock that guards put and inc. */
static inline int32_t rb_numtab_take(rb_numtab_t *t, uint32_t *cursor, rb_numslot_t *out) {
    while (*cursor < t->cap) {
        const uint32_t i = (*cursor)++;
        rb_numslot_t *s = &t->slot[i];
        if (s->used && (s->set || s->delta)) {
            *out = *s;
            s->set = 0u;
            s->delta = 0u;
            return (int32_t)i;
        }
    }
    return -1;
}

#endif /* RB_PEND_H */
