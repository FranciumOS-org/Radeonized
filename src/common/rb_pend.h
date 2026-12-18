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

static inline int32_t rb_pend_push(rb_pend_t *p) {
    if (p->cap == 0u || p->count >= p->cap) {
        p->dropped++;
        return -1;
    }
    const uint32_t slot = p->head;
    p->head = (p->head + 1u) % p->cap;
    p->count++;
    return (int32_t)slot;
}

static inline int32_t rb_pend_pop(rb_pend_t *p) {
    if (p->count == 0u)
        return -1;
    const uint32_t slot = p->tail;
    p->tail = (p->tail + 1u) % p->cap;
    p->count--;
    return (int32_t)slot;
}

static inline void rb_pend_note_trunc(rb_pend_t *p) {
    p->trunc++;
}

#endif /* RB_PEND_H */
