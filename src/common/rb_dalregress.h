/* rb_dalregress.h - 3dre: which DAL register read is the one that kills a block.
 *
 * WHY. After powerUp, DCN register blocks read 0xFFFFFFFF (BL_PWM_CNTL,
 * BL_PWM_GRP1_REG_LOCK and a HUBP register in the framebuffer kext's own
 * reads, while OTG0_CONTROL still reads fine). Reads are passed through and
 * counted, but nothing says WHEN a register went from valid to dead. This file
 * finds the first read that returns DEAD for a register that previously read a
 * valid value (a REGRESSION) and keeps the ops just before it.
 *
 * WHAT IS A REGRESSION. A read that returns RB_DRE_DEAD for a register whose
 * table slot has ever held a value other than RB_DRE_DEAD. A register that is
 * DEAD from its first read is NOT a regression; it is counted in `always`.
 * A register that is never seen is not in the table until its first read, so
 * a first read of DEAD inserts it with valid=0.
 *
 * WHAT IS CAPTURED. The first regression only: the 1-based read index, the
 * register, the last valid value it held, and the RB_DRE_CTX ops before it,
 * oldest first. The regression op itself is NOT in its own context (R8).
 *
 * PURE. No kernel calls, no allocation, no locks. The kext supplies the state
 * and the publish; everything that decides is here, so hosttest decides it too
 * (rule 14: every refusal is a code, never a silent bool). Each op costs a
 * bounded probe of at most RB_DRE_TABLE slots, one ring write and a branch.
 *
 * CONCURRENCY. Same caveat as rb_dalring.h: the state is written from a DAL
 * hook that may run on more than one thread. Indices are masked, so no race
 * can index out of range; a lost update or a double capture is possible. The
 * kext counts the reads it can see, and the reads counter is the control.
 *
 * KEYS. `reg` is the register the DAL ASKED FOR (before any rbgpu_dal_rd_off
 * remap), the same value the ring in rb_dalring.h records.
 *
 * BREAK-IT GUARDS (rule 48), one per guard, labels cited in the test:
 *   R1  idx counts the read being classified (1-based), not the one before it.
 *   R2  DEAD on a register that was never valid is `always`, not a regression.
 *   R3  a valid read sets valid AND last_valid.
 *   R4  the first regression is the only capture; a second does not overwrite.
 *   R5  regregs counts each register once, not each regression.
 *   R6  the probe visits every slot, so the last free slot is reachable.
 *   R7  the ring index wraps by mask, never past RB_DRE_RING.
 *   R8  the capture reads the ring BEFORE the regression op is pushed.
 *   R9  ctx_n is min(ring_n, RB_DRE_CTX), not a constant.
 *   R10 `always` counts only registers that were never valid.
 *   R11 the formatter refuses to write past outlen (never silent truncation).
 *   R12 the formatter refuses a range beyond ctx_n (never stale ops).
 *   R13 the hex writer prints 0 as "0", not as nothing.
 */
#ifndef RB_DALREGRESS_H
#define RB_DALREGRESS_H

#include <stdint.h>

#define RB_DRE_TABLE       128u          /* register slots, power of two       */
#define RB_DRE_HASH_SHIFT   25u          /* 32 - log2(RB_DRE_TABLE)            */
#define RB_DRE_RING          8u          /* ops kept, power of two             */
#define RB_DRE_CTX           6u          /* ops copied into a capture          */
#define RB_DRE_DEAD   0xffffffffu        /* what a block that did not answer reads */
#define RB_DRE_BUFSZ        63u          /* string buffer, NUL included: the ioreg print truncates at 63 */

enum {
    RB_DRE_OK          = 0,
    RB_DRE_NULL        = 1,
    RB_DRE_FMT_OK      = 0,
    RB_DRE_FMT_NULL    = 1,
    RB_DRE_FMT_OVERFLOW = 2,   /* would not fit outlen-1 chars: out is ""  */
    RB_DRE_FMT_RANGE   = 3,    /* first+count runs past ctx_n: out is ""    */
};

typedef struct {
    uint32_t reg;
    uint32_t val;
} rb_dre_op_t;

typedef struct {
    uint32_t reg;
    uint32_t last_valid;   /* the last value != RB_DRE_DEAD this register returned */
    uint8_t  used;         /* slot occupied                                    */
    uint8_t  valid;        /* has ever returned a value != RB_DRE_DEAD        */
    uint8_t  regressed;    /* already counted in regregs                       */
} rb_dre_slot_t;

typedef struct {
    uint64_t    idx;               /* 1-based read index of the regression    */
    uint32_t    reg;
    uint32_t    prev;              /* last valid value the register held      */
    uint32_t    ctx_n;             /* ops copied, 0..RB_DRE_CTX               */
    rb_dre_op_t ctx[RB_DRE_CTX];   /* oldest first                            */
    uint8_t     captured;
} rb_dre_capture_t;

typedef struct {
    rb_dre_slot_t    tab[RB_DRE_TABLE];
    rb_dre_capture_t cap;
    uint64_t         reads;        /* every op passed to rb_dre_note_read     */
    uint64_t         regressions;  /* reads that returned DEAD over a valid   */
    uint64_t         regregs;      /* distinct registers that regressed       */
    uint64_t         always;       /* DEAD reads on a register never valid    */
    uint64_t         full;         /* reads dropped: table had no free slot   */
    uint32_t         used;         /* occupied slots                          */
    uint32_t         ring_head;    /* next write index                        */
    uint32_t         ring_n;       /* valid entries in the ring, saturates    */
    rb_dre_op_t      ring[RB_DRE_RING];   /* LAST member: an overrun past it
                                            is a write past the state (R7)   */
} rb_dre_state_t;

static inline void rb_dre_init(rb_dre_state_t *st) {
    unsigned char *p = (unsigned char *)st;
    for (unsigned i = 0; i < (unsigned)sizeof(*st); i++)
        p[i] = 0;
}

static inline uint32_t rb_dre_hash(uint32_t reg) {
    return (reg * 0x9e3779b1u) >> RB_DRE_HASH_SHIFT;   /* always < RB_DRE_TABLE */
}

/* Find the slot for reg, inserting it when a free slot is reached. Linear
 * probe over every slot (R6). Returns 0 when reg is absent and the table has no
 * free slot: the caller counts that read as `full`. No deletions exist, so the
 * first empty slot ends the probe. */
static inline rb_dre_slot_t *rb_dre_find(rb_dre_state_t *st, uint32_t reg) {
    const uint32_t h = rb_dre_hash(reg);
    for (uint32_t n = 0; n < RB_DRE_TABLE; n++) {
        rb_dre_slot_t *s = &st->tab[(h + n) & (RB_DRE_TABLE - 1u)];
        if (!s->used) {
            s->used = 1u;
            s->reg = reg;
            s->last_valid = 0u;
            s->valid = 0u;
            s->regressed = 0u;
            st->used++;
            return s;
        }
        if (s->reg == reg)
            return s;
    }
    return 0;
}

static inline void rb_dre_ring_push(rb_dre_state_t *st, uint32_t reg, uint32_t val) {
    rb_dre_op_t *o = &st->ring[st->ring_head];          /* R7: masked below */
    o->reg = reg;
    o->val = val;
    st->ring_head = (st->ring_head + 1u) & (RB_DRE_RING - 1u);
    if (st->ring_n < RB_DRE_RING)
        st->ring_n++;
}

/* Record one register read. Returns 1 ONLY on the first regression, which is
 * the one that captures; every other path returns 0. */
static inline int rb_dre_note_read(rb_dre_state_t *st, uint32_t reg, uint32_t val) {
    int first = 0;
    st->reads++;                                         /* R1: count first */

    rb_dre_slot_t *s = rb_dre_find(st, reg);
    if (s == 0) {
        st->full++;
    } else if (val == RB_DRE_DEAD) {
        if (!s->valid) {
            st->always++;                                /* R10 */
        } else {
            st->regressions++;
            if (!s->regressed) {                         /* R5 */
                s->regressed = 1u;
                st->regregs++;
            }
            if (!st->cap.captured) {                     /* R4 */
                /* R8: the ring still holds only the ops BEFORE this one. */
                uint32_t n = st->ring_n;                 /* R9 */
                if (n > RB_DRE_CTX)
                    n = RB_DRE_CTX;
                st->cap.idx = st->reads;                 /* R1 */
                st->cap.reg = reg;
                st->cap.prev = s->last_valid;
                st->cap.ctx_n = n;
                for (uint32_t j = 0; j < n; j++) {
                    st->cap.ctx[j] = st->ring[(st->ring_head + RB_DRE_RING - n + j)
                                              & (RB_DRE_RING - 1u)];
                }
                st->cap.captured = 1u;
                first = 1;
            }
        }
    } else {
        s->last_valid = val;                             /* R3 */
        s->valid = 1u;
    }

    rb_dre_ring_push(st, reg, val);
    return first;
}

/* ---- formatter ---------------------------------------------------------- */

#define RB_DRE_HEX "0123456789abcdef"

/* Appends one char. Returns 0 when it would pass cap (R11). */
static inline int rb_dre_put(char *out, unsigned *pos, unsigned cap, char c) {
    if (*pos >= cap)
        return 0;
    out[(*pos)++] = c;
    return 1;
}

/* Minimal lowercase hex, no 0x, no leading zeros; 0 prints as "0" (R13). */
static inline int rb_dre_put_hex(char *out, unsigned *pos, unsigned cap, uint32_t v) {
    char tmp[8];
    unsigned n = 0;
    do {
        tmp[n++] = RB_DRE_HEX[v & 0xfu];
        v >>= 4;
    } while (v != 0u);
    while (n != 0u) {
        if (!rb_dre_put(out, pos, cap, tmp[--n]))
            return 0;
    }
    return 1;
}

/* Renders ops [first, first+count) of a capture as "r<reg>=<val>" entries
 * separated by one space. outlen counts the NUL, so at most outlen-1 chars are
 * written. On any refusal out[0] is set to NUL, so a caller that ignores the
 * code publishes an empty string, never a truncated one. */
static inline int rb_dre_format_ctx(const rb_dre_capture_t *c, unsigned first,
                                    unsigned count, char *out, unsigned outlen) {
    if (c == 0 || out == 0 || outlen == 0u)
        return RB_DRE_FMT_NULL;
    out[0] = '\0';
    if ((uint32_t)first + (uint32_t)count > c->ctx_n)    /* R12 */
        return RB_DRE_FMT_RANGE;

    const unsigned cap = outlen - 1u;
    unsigned pos = 0;
    for (unsigned j = 0; j < count; j++) {
        const rb_dre_op_t *o = &c->ctx[first + j];
        if (j != 0u && !rb_dre_put(out, &pos, cap, ' ')) goto overflow;
        if (!rb_dre_put(out, &pos, cap, 'r'))           goto overflow;
        if (!rb_dre_put_hex(out, &pos, cap, o->reg))    goto overflow;
        if (!rb_dre_put(out, &pos, cap, '='))           goto overflow;
        if (!rb_dre_put_hex(out, &pos, cap, o->val))    goto overflow;
    }
    out[pos] = '\0';
    return RB_DRE_FMT_OK;

overflow:
    out[0] = '\0';
    return RB_DRE_FMT_OVERFLOW;
}

#endif /* RB_DALREGRESS_H */
