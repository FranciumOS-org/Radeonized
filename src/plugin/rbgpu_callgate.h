/* 3bnd-dz: thread-call gate for teardown, public KPI only (no cancel_wait).
 *
 * A thread call is allocated with a RbCallGate as its argument, not the object. The
 * callback enters the gate; the gate returns the object only while its target is set, and
 * holds an in-flight count until Leave. Teardown clears the target, cancels the call, and
 * waits (bounded) for callbacks already inside. A late callback sees a null target and
 * never touches the object, so the object can be released after the wait.
 *
 * The gate is never freed (a few bytes per object; a kext unload already panics here).
 * A thread_call that is still running after the wait is leaked, not freed. Not for use
 * inside a DAL hook: the wait sleeps. */
#ifndef RBGPU_CALLGATE_H
#define RBGPU_CALLGATE_H

#include <IOKit/IOLib.h>
#include <libkern/OSAtomic.h>
#include <kern/thread_call.h>

struct RbCallGate {
    volatile SInt32 inflight;
    void * volatile target;
};

static inline RbCallGate *rbCallGateNew(void *target)
{
    RbCallGate *g = static_cast<RbCallGate *>(IOMalloc(sizeof(RbCallGate)));
    if (!g) { return nullptr; }
    g->inflight = 0;
    g->target = target;
    return g;
}

/* Callback side. Non-null: the object is live and the count is held until Leave. */
static inline void *rbCallGateEnter(RbCallGate *g)
{
    OSIncrementAtomic(&g->inflight);     /* RMW before the target read */
    void *t = g->target;
    if (!t) { OSDecrementAtomic(&g->inflight); }
    return t;
}

static inline void rbCallGateLeave(RbCallGate *g)
{
    OSDecrementAtomic(&g->inflight);
}

/* Teardown step 1: no new work reaches the object; cancel what is pending. */
static inline void rbCallGateDisarm(RbCallGate *g, thread_call_t call)
{
    if (g && g->target) {
        /* A locked compare-and-swap: a full barrier, so the count read in Wait is ordered after it. */
        (void)OSCompareAndSwapPtr(g->target, nullptr, &g->target);
    }
    if (call) { thread_call_cancel(call); }
}

/* Teardown step 2: wait, bounded, for callbacks already inside. Returns the count left. */
static inline SInt32 rbCallGateWait(RbCallGate *g)
{
    if (!g) { return 0; }
    for (int i = 0; i < 2000 && g->inflight > 0; i++) {
        IOSleep(1);
    }
    return g->inflight;
}

/* Teardown step 3: free the call only if it is idle; otherwise leak it (safe: the gate
 * is null, so a late callback does nothing). Returns true if freed. */
static inline bool rbCallGateFreeCall(thread_call_t call)
{
    return call ? thread_call_free(call) : true;
}

#endif /* RBGPU_CALLGATE_H */
