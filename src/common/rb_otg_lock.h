/* SPDX-License-Identifier: MIT */
/* B3-pre3: the OTG master update lock, as a read-only map and a pure state
 * machine. There is no write function in this header.
 *
 * Source (Linux v6.6, read from the real tree):
 *   dcn30_optc.c:119-133       optc3_lock()
 *   dcn10_optc.c:682-690       optc1_unlock()
 *   dcn31_optc.c:261-262       DCN31 tg funcs .lock/.unlock
 *   dcn31_init.c:62            DCN31 .pipe_control_lock
 *   dcn20_hwseq.c:1575         dpp_set_scaler under that lock
 *   dcn_3_1_2_offset.h:8917-8932, 8813
 *   dcn_3_1_2_sh_mask.h:29976-30039, 29538-29539
 *
 * DCN 3.1.2 does not use optc1_lock(): dcn31_tg_funcs binds .lock =
 * optc3_lock, and optc3_lock selects through OTG_GLOBAL_CONTROL2, not
 * OTG_GLOBAL_CONTROL0. This is the rule-46 grouping.
 *
 * The state machine performs no I/O. A caller may use it to decide what to
 * write and when, but every store remains the caller's responsibility.
 */
#ifndef RB_OTG_LOCK_H
#define RB_OTG_LOCK_H

#include <stdint.h>

/* Every register below has BASE_IDX 2 in dcn_3_1_2_offset.h. */
#define RB_OTG_LOCK_SEG             2u
#define RB_OTG_LOCK_OTGS            4u
#define RB_OTG_LOCK_STRIDE          0x80u

#define RB_OTG_LOCK_REG_GLOBAL_CONTROL2(i) \
    (0x1b92u + (i) * RB_OTG_LOCK_STRIDE)
#define RB_OTG_LOCK_REG_MASTER_UPDATE_LOCK(i) \
    (0x1b8bu + (i) * RB_OTG_LOCK_STRIDE)
#define RB_OTG_LOCK_REG_STATUS_FRAME_COUNT(i) \
    (0x1b4cu + (i) * RB_OTG_LOCK_STRIDE)

/* OTG0_OTG_GLOBAL_CONTROL2__OTG_MASTER_UPDATE_LOCK_SEL */
#define RB_OTG_LOCK__SELECT_SHIFT   25u
#define RB_OTG_LOCK__SELECT_MASK    0x0e000000u

/* OTG0_OTG_MASTER_UPDATE_LOCK */
#define RB_OTG_LOCK__LOCK_SHIFT     0u
#define RB_OTG_LOCK__LOCK_MASK      0x00000001u
#define RB_OTG_LOCK__STATUS_SHIFT   8u
#define RB_OTG_LOCK__STATUS_MASK    0x00000100u

/* OTG0_OTG_STATUS_FRAME_COUNT */
#define RB_OTG_LOCK__FRAME_SHIFT    0u
#define RB_OTG_LOCK__FRAME_MASK     0x00ffffffu

/* Linux v6.6 optc3_lock(): REG_WAIT(..., 1, 10) - ten polls, 1 us apart. */
#define RB_OTG_LOCK_POLL_LIMIT        10u
#define RB_OTG_LOCK_POLL_INTERVAL_US  1u

/* Two frame-counter increments after unlock prove at least one complete
 * VUPDATE happened after the unlock, independent of where in the frame the
 * unlock landed. */
#define RB_OTG_LOCK_FRAME_WAIT        2u

enum rb_otg_lock_state {
    RB_OTG_LOCK_IDLE = 0,
    RB_OTG_LOCK_LOCK_REQUEST,
    RB_OTG_LOCK_WAIT_STATUS,
    RB_OTG_LOCK_PROGRAM,
    RB_OTG_LOCK_UNLOCK,
    RB_OTG_LOCK_READBACK,
    RB_OTG_LOCK_DONE,
    RB_OTG_LOCK_ABORTED
};

enum rb_otg_lock_err {
    RB_OTG_LOCK_OK = 0,
    RB_OTG_LOCK_E_ARGS = 1,
    RB_OTG_LOCK_E_STATE = 2,
    RB_OTG_LOCK_E_RANGE = 3,
    RB_OTG_LOCK_E_TIMEOUT = 4,
    RB_OTG_LOCK_E_PROGRAM = 5,
    RB_OTG_LOCK_E_UNLOCK = 6,
    RB_OTG_LOCK_E_READBACK = 7
};

struct rb_otg_lock_sm {
    enum rb_otg_lock_state state;
    uint32_t polls;
    uint32_t frame_start;
    uint8_t lock_held;
    uint8_t frame_valid;
};

struct rb_otg_lock_words {
    uint32_t global_control2;
    uint32_t lock;
    uint32_t unlock;
};

static inline void rb_otg_lock_sm_init(struct rb_otg_lock_sm *sm)
{
    if (!sm)
        return;
    sm->state = RB_OTG_LOCK_IDLE;
    sm->polls = 0;
    sm->frame_start = 0;
    sm->lock_held = 0;
    sm->frame_valid = 0;
}

static inline int rb_otg_lock_begin(struct rb_otg_lock_sm *sm)
{
    if (!sm)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state != RB_OTG_LOCK_IDLE)
        return RB_OTG_LOCK_E_STATE;

    sm->polls = 0;
    sm->frame_start = 0;
    sm->lock_held = 0;
    sm->frame_valid = 0;
    sm->state = RB_OTG_LOCK_LOCK_REQUEST;
    return RB_OTG_LOCK_OK;
}

static inline int rb_otg_lock_request_written(struct rb_otg_lock_sm *sm)
{
    if (!sm)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state != RB_OTG_LOCK_LOCK_REQUEST)
        return RB_OTG_LOCK_E_STATE;

    sm->lock_held = 1;
    sm->polls = 0;
    sm->state = RB_OTG_LOCK_WAIT_STATUS;
    return RB_OTG_LOCK_OK;
}

/* One status poll. The caller reads UPDATE_LOCK_STATUS and passes it here.
 * On timeout the state becomes ABORTED and lock_held stays 1: the request was
 * written, so the caller must still clear it. */
static inline int rb_otg_lock_poll(struct rb_otg_lock_sm *sm, int locked)
{
    if (!sm)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state != RB_OTG_LOCK_WAIT_STATUS)
        return RB_OTG_LOCK_E_STATE;
    if (locked) {
        sm->state = RB_OTG_LOCK_PROGRAM;
        return RB_OTG_LOCK_OK;
    }

    sm->polls++;
    if (sm->polls >= RB_OTG_LOCK_POLL_LIMIT) {
        sm->state = RB_OTG_LOCK_ABORTED;
        return RB_OTG_LOCK_E_TIMEOUT;
    }
    return RB_OTG_LOCK_OK;
}

static inline int rb_otg_lock_program_done(struct rb_otg_lock_sm *sm, int ok)
{
    if (!sm)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state != RB_OTG_LOCK_PROGRAM)
        return RB_OTG_LOCK_E_STATE;
    if (!ok) {
        sm->state = RB_OTG_LOCK_ABORTED;
        return RB_OTG_LOCK_E_PROGRAM;
    }
    sm->state = RB_OTG_LOCK_UNLOCK;
    return RB_OTG_LOCK_OK;
}

static inline int rb_otg_lock_unlock_done(struct rb_otg_lock_sm *sm, int ok,
                                          uint32_t frame_count)
{
    if (!sm)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state != RB_OTG_LOCK_UNLOCK)
        return RB_OTG_LOCK_E_STATE;
    if (!ok) {
        sm->state = RB_OTG_LOCK_ABORTED;
        return RB_OTG_LOCK_E_UNLOCK;
    }

    sm->lock_held = 0;
    sm->frame_start = frame_count & RB_OTG_LOCK__FRAME_MASK;
    sm->frame_valid = 1;
    sm->state = RB_OTG_LOCK_READBACK;
    return RB_OTG_LOCK_OK;
}

/* READBACK is entered only after unlock; the caller must not compare the
 * programmed words until the frame counter has advanced twice. */
static inline int rb_otg_lock_readback_ready(const struct rb_otg_lock_sm *sm,
                                             uint32_t frame_count,
                                             int *ready)
{
    uint32_t elapsed;
    uint32_t now;

    if (!sm || !ready)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state != RB_OTG_LOCK_READBACK)
        return RB_OTG_LOCK_E_STATE;

    now = frame_count & RB_OTG_LOCK__FRAME_MASK;
    elapsed = (now - sm->frame_start) & RB_OTG_LOCK__FRAME_MASK;
    *ready = sm->frame_valid && elapsed >= RB_OTG_LOCK_FRAME_WAIT;
    return RB_OTG_LOCK_OK;
}

static inline int rb_otg_lock_readback_done(struct rb_otg_lock_sm *sm, int ok)
{
    if (!sm)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state != RB_OTG_LOCK_READBACK)
        return RB_OTG_LOCK_E_STATE;

    sm->state = ok ? RB_OTG_LOCK_DONE : RB_OTG_LOCK_ABORTED;
    return ok ? RB_OTG_LOCK_OK : RB_OTG_LOCK_E_READBACK;
}

static inline int rb_otg_lock_abort(struct rb_otg_lock_sm *sm)
{
    if (!sm)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state == RB_OTG_LOCK_DONE)
        return RB_OTG_LOCK_E_STATE;
    sm->state = RB_OTG_LOCK_ABORTED;
    return RB_OTG_LOCK_OK;
}

/* Abort cleanup: an aborted transaction that may still hold the lock must
 * clear it before the state is considered safe again. */
static inline int rb_otg_lock_cleared(struct rb_otg_lock_sm *sm, int ok)
{
    if (!sm)
        return RB_OTG_LOCK_E_ARGS;
    if (sm->state != RB_OTG_LOCK_ABORTED)
        return RB_OTG_LOCK_E_STATE;
    if (ok)
        sm->lock_held = 0;
    return ok ? RB_OTG_LOCK_OK : RB_OTG_LOCK_E_UNLOCK;
}

static inline int rb_otg_lock_must_unlock(const struct rb_otg_lock_sm *sm)
{
    return sm && sm->lock_held;
}

static inline int rb_otg_lock_word_locked(uint32_t word)
{
    return (word & RB_OTG_LOCK__STATUS_MASK) != 0u;
}

/* Encode the three stores of the lock protocol. gc2_shadow is the caller's
 * current OTG_GLOBAL_CONTROL2 value; the other fields are preserved. */
static inline int rb_otg_lock_words_build(uint32_t inst, uint32_t gc2_shadow,
                                          struct rb_otg_lock_words *out)
{
    struct rb_otg_lock_words w;

    if (!out)
        return RB_OTG_LOCK_E_ARGS;
    if (inst >= RB_OTG_LOCK_OTGS)
        return RB_OTG_LOCK_E_RANGE;

    w.global_control2 = (gc2_shadow & ~RB_OTG_LOCK__SELECT_MASK) |
                        ((inst << RB_OTG_LOCK__SELECT_SHIFT) &
                         RB_OTG_LOCK__SELECT_MASK);
    w.lock = RB_OTG_LOCK__LOCK_MASK;
    w.unlock = 0u;
    *out = w;
    return RB_OTG_LOCK_OK;
}

#endif /* RB_OTG_LOCK_H */
