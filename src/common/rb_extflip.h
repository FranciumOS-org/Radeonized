/* SPDX-License-Identifier: MIT */
/* rb_extflip.h - 3bnd-dm: -rbgpuextflip, completion for the external (non-panel) pipes.
 *
 * The decision logic only. The kext (kern_start.cpp) calls rb_extflip_cmp from the
 * isTransactionComplete hook, rb_extflip_tick from a thread_call, and
 * rb_extflip_dial from setProperties. tools/hosttest/extflip_test.c runs every
 * function here on the host.
 *
 * WHY. On the external pipe (framebufferIndex 1 on boot 735, journal 3bnd-dd) execute
 * passes its gates and the transaction never retires. AMD isTransactionComplete (25G342,
 * AMDRadeonX6000 0xbdd1cdc) has three gates for the current transaction:
 *   1. pipe+0x328->vt[0x2a0]()          false -> complete
 *   2. pipe+0x330->vt[0x190](fbIdx)     false -> not complete, no framebuffer call
 *   3. framebuffer getAttribute('amtr') == 0 -> complete
 * Boot 735 passed gate 2 (execute gate A uses the same call for the same index), so
 * gate 3 is the one left: the external framebuffer answers NotReady and the DAL
 * presenter's vblank that would clear it does not arrive for this pipe (3bnd-da).
 *
 * WHAT IT DOES. For fbIdx != 0 only, while armed, a transaction that is the pipe's current
 * one and is still pending after RB_EXTFLIP_HOLD ticks of our own pacing timer is reported
 * complete. Ticks come from a thread_call (RB_EXTFLIP_TICK_MS). Each tick, while a
 * transaction is pending and pipe+0x248 is still active, calls
 * IOAccelDisplayPipe::signalTransactionInterrupt(pipe, nullptr) (25G342 0x14bafd20) so the
 * accelerator re-checks completion on transaction_interrupt_gated -> completeTransaction ->
 * signalTransactionComplete. (3bnd-fg: signalVBLInterrupt at 0x14baf886 gates on pipe+0x281,
 * which stays 0 on ATY,Belknap because AMDAccelDisplayPipe::enableTransactionInterrupt at
 * 0xbdd0ece returns early when setInterruptState(0x390, 1) returns 0; signalTransactionInterrupt
 * gates on pipe+0x2a4, which event_interrupt_gated at 0x14bb19ff sets unconditionally.)
 * Panel (fbIdx 0) answers are the original's, always.
 *
 * TIMEOUT RACE (3bnd-fg). rb_extflip_cmp leaves pend_valid set when returning 1 so that if
 * IOAccelDisplayPipe::transaction_timeout_timer_fired (0x14bb1e62) calls isTransactionComplete
 * before transaction_interrupt_gated (and returns without calling completeTransaction), the
 * pacing timer still calls signalTransactionInterrupt until completeTransaction clears
 * pipe+0x248 (observed as cur_active == 0 in rb_extflip_tick).
 *
 * WATCHDOG. A pending transaction older than RB_EXTFLIP_STALL ticks means the re-check
 * stopped. The override then disarms for the boot (armed 0, why STALLED), the original
 * answer returns, and one NVRAM note is requested. The runtime dial re-arms it on request.
 *
 * NOT DONE HERE. No picture is shown by this. Completing a transaction does not program
 * HUBP1: the external shows whatever pipe 1 holds (3bnd-cy, 3bnd-dh). The plane address
 * source is separate (rb_pipe1.h). Every override is counted, so a result cannot pass for
 * a picture (journal 3bnd-da, "Would still NOT work").
 */
#ifndef RB_EXTFLIP_H
#define RB_EXTFLIP_H

#include <stdint.h>

#define RB_EXTFLIP_PUB_BIT     13u     /* rbgpu_pub_run mask bit (12 SURFRES) */
#define RB_EXTFLIP_TICK_MS     20u     /* pacing period, about 50 Hz (the MSI is 720p50) */
#define RB_EXTFLIP_HOLD        1u      /* ticks a transaction stays pending before it is ready */
#define RB_EXTFLIP_STALL       100u    /* pending ticks with no re-check: watchdog disarms (2 s) */
#define RB_EXTFLIP_PANEL       0u      /* framebufferIndex of the panel pipe: never answered here */
#define RB_EXTFLIP_FBIX_NONE   0xffffffffu
#define RB_EXTFLIP_FREE_PRO_N  5u      /* 3bnd-ff: AMDAccelDisplayPipe::free prologue length */

/* 3bnd-ff: prologue check for AMDRadeonX6000_AMDAccelDisplayPipe::freeEv (25G342 0xbdd066c):
 *   55             pushq %rbp
 *   48 89 e5       movq  %rsp, %rbp
 *   53             pushq %rbx
 *   50             pushq %rax
 *   48 89 fb       movq  %rdi, %rbx
 * Byte 4 is 0x53 (push rbx), not 0x41 (REX.B) like submit/perform/execute/isTransactionComplete,
 * so reusing rb_txlog_prologue_ok() always refused the route (boot 774: ext_routed=0, ext_why=4). */
static inline int rb_extflip_free_prologue_ok(const uint8_t *p, uint32_t n) {
    static const uint8_t want[RB_EXTFLIP_FREE_PRO_N] = { 0x55u, 0x48u, 0x89u, 0xe5u, 0x53u };
    uint32_t i;
    if (p == 0 || n < RB_EXTFLIP_FREE_PRO_N)
        return 0;
    for (i = 0u; i < RB_EXTFLIP_FREE_PRO_N; i++) {
        if (p[i] != want[i])
            return 0;
    }
    return 1;
}

enum rb_extflip_why {
    RB_EXTFLIP_OK       = 0,
    RB_EXTFLIP_DISARMED = 1,  /* no -rbgpuextflip, or stock boot                   */
    RB_EXTFLIP_NOAGDC   = 2,  /* needs -rbgpuagdcext                               */
    RB_EXTFLIP_NOPIPE1  = 3,  /* needs -rbgpupipe1                                 */
    RB_EXTFLIP_REFUSED  = 4,  /* a solve or prologue refused (kern side)           */
    RB_EXTFLIP_ROUTE    = 5,  /* routeMultiple refused (kern side)                 */
    RB_EXTFLIP_STALLED  = 6,  /* watchdog: re-checks stopped, disarmed for the boot */
    RB_EXTFLIP_DIAL_OFF = 7   /* runtime dial off                                  */
};

struct rb_extflip_st {
    uint32_t armed;          /* 1 while the override may answer                   */
    uint32_t routed;         /* 1 when the kern side routed the hook              */
    uint32_t why;
    uint32_t tick;           /* pacing ticks since start                          */
    uint32_t pend_valid;     /* a non-panel current transaction is pending        */
    uint32_t pend_id;
    uint32_t pend_tick;      /* tick at which pend_id was first seen pending      */
    uint32_t calls;          /* completion checks on non-panel pipes              */
    uint32_t done_orig;      /* the original already said complete                */
    uint32_t ready;          /* overrides: complete after HOLD ticks              */
    uint32_t held;           /* overrides: still pending                          */
    uint32_t not_cur;        /* non-panel, not the current transaction            */
    uint32_t panel_skip;     /* panel answers, untouched                          */
    uint32_t unreadable;     /* framebufferIndex unreadable: original answer      */
    uint32_t vbl_called;     /* signalVBLInterrupt calls made by the tick         */
    uint32_t vbl_skip;       /* ticks with nothing pending, or no pipe            */
    uint32_t stall_disarm;   /* watchdog disarms (0 or 1 per boot)                */
    uint32_t note_due;       /* 1 when the refresh thread should write the note   */
};

static inline uint32_t rb_extflip_sat(uint32_t v) {
    return v == 0xffffffffu ? v : v + 1u;
}

/* The arm decision. Needs the flag, a non-stock boot, the accelerator path and pipe 1. */
static inline uint32_t rb_extflip_arm(int flag, int stock, int agdcext, int pipe1) {
    if (!flag || stock) return RB_EXTFLIP_DISARMED;
    if (!agdcext) return RB_EXTFLIP_NOAGDC;
    if (!pipe1) return RB_EXTFLIP_NOPIPE1;
    return RB_EXTFLIP_OK;
}

static inline void rb_extflip_init(struct rb_extflip_st *s, uint32_t why) {
    s->armed = (why == RB_EXTFLIP_OK) ? 1u : 0u;
    s->routed = 0u;
    s->why = why;
    s->tick = 0u;
    s->pend_valid = 0u;
    s->pend_id = 0u;
    s->pend_tick = 0u;
    s->calls = 0u; s->done_orig = 0u; s->ready = 0u; s->held = 0u; s->not_cur = 0u;
    s->panel_skip = 0u; s->unreadable = 0u; s->vbl_called = 0u; s->vbl_skip = 0u;
    s->stall_disarm = 0u; s->note_due = 0u;
}

/* The completion answer. orig is the original's bool (0 or 1). fbix is pipe+0x284.
 * is_cur: the transaction is the pipe's current one (pipe+0x248 == txn). idOk and id
 * come from the txn ID read. Returns the answer the hook must return. Hook-safe: no
 * allocation, no lock, no log; only integer state. */
static inline uint32_t rb_extflip_cmp(struct rb_extflip_st *s, uint32_t orig, uint32_t fbix,
                                      uint32_t is_cur, uint32_t idOk, uint32_t id) {
    if (!s->armed) return orig;
    if (fbix == RB_EXTFLIP_FBIX_NONE) { s->unreadable = rb_extflip_sat(s->unreadable); return orig; }
    if (fbix == RB_EXTFLIP_PANEL) { s->panel_skip = rb_extflip_sat(s->panel_skip); return orig; }
    s->calls = rb_extflip_sat(s->calls);
    if (orig) {
        s->done_orig = rb_extflip_sat(s->done_orig);
        s->pend_valid = 0u;
        return 1u;
    }
    if (!is_cur || !idOk) {
        s->not_cur = rb_extflip_sat(s->not_cur);
        return 0u;
    }
    if (!s->pend_valid || s->pend_id != id) {
        s->pend_valid = 1u;
        s->pend_id = id;
        s->pend_tick = s->tick;
    }
    if (s->tick - s->pend_tick >= RB_EXTFLIP_HOLD) {
        s->ready = rb_extflip_sat(s->ready);
        /* 3bnd-fg: keep pend_valid set until rb_extflip_tick sees cur_active == 0
         * (pipe+0x248 cleared by completeTransaction), so transaction_timeout_timer_fired
         * racing ahead cannot strand the transaction. */
        return 1u;
    }
    s->held = rb_extflip_sat(s->held);
    return 0u;
}

/* One pacing tick (the thread_call). pipe_ok: the kern side holds a validated pipe pointer
 * and the signal function. cur_active: pipe+0x248 is non-null (a transaction is live).
 * Returns 1 when the kern side must call signalTransactionInterrupt on the pipe.
 * When cur_active drops to 0 after a pending transaction, pend_valid clears cleanly without
 * signaling an idle pipe or tripping the stall watchdog. The watchdog runs here: a pending
 * transaction still active past RB_EXTFLIP_STALL ticks disarms the override for the boot
 * and requests the note. */
static inline uint32_t rb_extflip_tick(struct rb_extflip_st *s, uint32_t pipe_ok,
                                       uint32_t cur_active) {
    s->tick++;
    if (!s->armed) return 0u;
    if (s->pend_valid && !cur_active) {
        s->pend_valid = 0u;
        s->vbl_skip = rb_extflip_sat(s->vbl_skip);
        return 0u;
    }
    if (s->pend_valid && (s->tick - s->pend_tick) > RB_EXTFLIP_STALL) {
        s->armed = 0u;
        s->why = RB_EXTFLIP_STALLED;
        s->stall_disarm = rb_extflip_sat(s->stall_disarm);
        s->pend_valid = 0u;
        s->note_due = 1u;
        return 0u;
    }
    if (!s->pend_valid || !pipe_ok) {
        s->vbl_skip = rb_extflip_sat(s->vbl_skip);
        return 0u;
    }
    s->vbl_called = rb_extflip_sat(s->vbl_called);
    return 1u;
}

/* Runtime dial. 0 disarms (why DIAL_OFF); 1 re-arms only a routed hook that is not
 * disarmed by the watchdog for this boot. Returns 0 on success, 1 when refused. */
static inline uint32_t rb_extflip_dial(struct rb_extflip_st *s, uint32_t v) {
    if (v == 0u) {
        s->armed = 0u;
        s->why = RB_EXTFLIP_DIAL_OFF;
        s->pend_valid = 0u;
        return 0u;
    }
    if (v != 1u) return 1u;
    if (!s->routed || s->why == RB_EXTFLIP_STALLED) return 1u;
    s->armed = 1u;
    s->why = RB_EXTFLIP_OK;
    return 0u;
}

#endif /* RB_EXTFLIP_H */
