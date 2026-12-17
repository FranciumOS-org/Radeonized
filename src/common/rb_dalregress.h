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
 * WHAT IS CAPTURED. The first regression in full: the 1-based read index, the
 * register, the last valid value it held, and the RB_DRE_CTX ops before it,
 * oldest first. The regression op itself is NOT in its own context (R8).
 *
 * 3dre-b, THE ORDER OF DEATHS. The first regression of each DISTINCT register
 * is also recorded, in order, up to RB_DRE_RGN (16) records: {reg, read index,
 * prev}. A register that stays dead regresses on every read, so recording every
 * regression would fill the 16 slots with one register; recording first-per-
 * register answers "which block died after which read". `regregs` still counts
 * all distinct registers; records beyond RB_DRE_RGN are counted by that alone.
 *
 * 3dre-b, THE LIVENESS PROBE (rb_dpr_*). The kext reads OTG0_CONTROL through the
 * same accessor on every RB_DPR_EVERY-th DAL read and asks whether the answer is
 * DEAD. The pure part decides when a probe runs, refuses a re-entrant one (a
 * probe whose original read re-enters the hook must not count as a probe), and
 * records the first DEAD that follows a VALID probe with the DAL ring at that
 * moment. A dead-from-the-start run is distinguishable from never probed by
 * dpr_valid_seen.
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
 *   R14 a regression record's idx is the 1-based read index (not reads - 1).
 *   R15 a record is made once per DISTINCT register (not per regression).
 *   R16 the record array is bounded at RB_DRE_RGN; a 17th register does not write past it.
 *   R17 a record packs reg in the low 32 bits and idx in the high 32, and refuses a wide idx.
 *   R18 a record's prev is the last valid value of THAT register.
 *   R19 the table hash spans the whole table (a wrong shift leaves the top slots unreachable).
 *   P1  a probe runs only on every RB_DPR_EVERY-th read (and never on read 0).
 *   P2  a re-entrant call while a probe is in flight is refused, not run.
 *   P3  a refused re-entrant call is not counted as a probe.
 *   P4  a DEAD probe is a sighting only after a VALID probe (valid_seen).
 *   P5  the first sighting is kept; a later DEAD does not overwrite it.
 *   P6  last_ok_idx is the read index of the last NON-DEAD probe only.
 *   P7  the probe context is the ring, oldest first, min(ring_n, RB_DPR_CTX) ops.
 *   P8  a self pointer below the kalloc floor is refused before any read.
 *   P9  the probe argument is the dword offset (units 1) or the offset << 2 (units 2).
 *   P10 the probe ends (inprobe cleared) on every path that began it.
 *   P11 first_dead_by records the caller's path, not a constant.
 */
#ifndef RB_DALREGRESS_H
#define RB_DALREGRESS_H

#include <stdint.h>

/* 3dre-b: 128 -> 1024 slots. The kext state is a static BSS array (about 12 KB),
 * never on a stack. Every slot costs one linear probe step on a miss, so a full
 * table makes each unseen register cost 1024 compares; dre_full says when that
 * happened. */
#define RB_DRE_TABLE      1024u          /* register slots, power of two       */
#define RB_DRE_HASH_SHIFT   22u          /* 32 - log2(RB_DRE_TABLE)            */
#define RB_DRE_RING          8u          /* ops kept, power of two             */
#define RB_DRE_CTX           6u          /* ops copied into a capture          */
#define RB_DRE_RGN          16u          /* regression records, in order       */
#define RB_DRE_DEAD   0xffffffffu        /* what a block that did not answer reads */
#define RB_DRE_BUFSZ        63u          /* string buffer, NUL included: the ioreg print truncates at 63 */
#define RB_DRE_RG_REFUSED 0xffffffffffffffffull  /* pack refused: never a record */
#define RB_DRE_KFLOOR 0xffffff8000000000ull     /* rule 19: kalloc'd objects sit above this */

/* 3dre-b probe. Every value here is a dword or a count, never an address. */
#define RB_DPR_EVERY         4u          /* probe on every 4th hooked read     */
#define RB_DPR_CTX           RB_DRE_RING /* ops kept before a DEAD sighting    */
#define RB_DPR_OTG0_DW    0x5001u        /* OTG0_CONTROL, absolute BAR5 dword (0x34c0 + 0x1b41) */
#define RB_DPR_NONE       0xffffffffu    /* dpr_first_dead_idx when no sighting */
#define RB_DPR_BY_HOOK       1u          /* first DEAD seen from the DAL hook   */
#define RB_DPR_BY_PERIODIC   2u          /* RESERVED: the periodic path is not built (see the kext) */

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

/* 3dre-b: the first regression of one register, in order of death. */
typedef struct {
    uint64_t idx;      /* 1-based read index of the regression                */
    uint32_t reg;      /* the register the DAL asked for (pre-remap)          */
    uint32_t prev;     /* the last valid value that register held             */
} rb_dre_rec_t;

typedef struct {
    rb_dre_slot_t    tab[RB_DRE_TABLE];
    rb_dre_capture_t cap;
    rb_dre_rec_t     rg[RB_DRE_RGN];  /* first regression of each register, in order */
    uint32_t         rg_n;         /* records held, 0..RB_DRE_RGN (saturates)  */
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
                /* 3dre-b, R14-R16, R18: the order of deaths, first per register. */
                if (st->rg_n < RB_DRE_RGN) {             /* R16 */
                    rb_dre_rec_t *r = &st->rg[st->rg_n];
                    r->idx = st->reads;                  /* R14 */
                    r->reg = reg;
                    r->prev = s->last_valid;             /* R18 */
                    st->rg_n++;
                }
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

/* ---- 3dre-b: the order-of-deaths record, as one diag value ---------------- */

/* R17: reg in the low 32 bits, the 1-based read index in the high 32. A real
 * record has idx >= 1, so 0 is free to mean "none" on a key seeded at install.
 * A wide index is REFUSED (RB_DRE_RG_REFUSED), never truncated. */
static inline uint64_t rb_dre_pack(const rb_dre_rec_t *r) {
    if (r == 0 || r->idx == 0u || r->idx > 0xffffffffull)
        return RB_DRE_RG_REFUSED;
    return (r->idx << 32) | (uint64_t)r->reg;
}

/* ---- 3dre-b: the liveness probe ------------------------------------------ */

/* Units of the DAL's register argument, as rbgpu_dal_allow() declares them:
 * rbgpudalenc=dword is 1, rbgpudalenc=byte is 2. */
#define RB_DPR_UNITS_DWORD 1u
#define RB_DPR_UNITS_BYTE  2u

enum {
    RB_DPR_SKIP   = 0,   /* not a probe read (P1)                              */
    RB_DPR_GO     = 1,   /* run the probe; the caller MUST call rb_dpr_end     */
    RB_DPR_REENT  = 2,   /* a probe is in flight (P2, P3)                      */
    RB_DPR_NOSELF = 3,   /* self below the kalloc floor (P8)                   */
};

enum {
    RB_DPR_ARG_OK    = 0,
    RB_DPR_ARG_UNITS = 1,   /* units are neither dword nor byte                */
    RB_DPR_ARG_WIDE  = 2,   /* dw << 2 would not fit in 32 bits                */
};

typedef struct {
    uint64_t    n;              /* probes started (GO only)                    */
    uint64_t    dead_n;         /* probes that read DEAD                       */
    uint64_t    reent;          /* re-entrant calls refused (not probes)       */
    uint64_t    selfbad;        /* probe-due calls refused for a bad self      */
    uint64_t    last_ok_idx;    /* read index of the last NON-DEAD probe; 0 = none */
    uint32_t    last_ok_val;    /* the value of the last NON-DEAD probe        */
    uint32_t    valid_seen;     /* 1 once any probe read non-DEAD              */
    uint64_t    first_dead_idx; /* read index of the first DEAD-after-valid probe; 0 = none */
    uint32_t    first_dead_by;  /* RB_DPR_BY_*; 0 = none                        */
    uint32_t    ctx_n;          /* ops in ctx, 0..RB_DPR_CTX                   */
    rb_dre_op_t ctx[RB_DPR_CTX];   /* the DAL ring at the sighting, oldest first */
    uint32_t    inprobe;        /* the re-entrancy flag: 1 while a probe runs  */
} rb_dpr_state_t;

/* P8, rule 19: a self pointer must sit above the kalloc floor and not wrap. */
static inline int rb_dpr_self_ok(uint64_t self) {
    return self >= RB_DRE_KFLOOR && self <= (uint64_t)-1 - 0xfffu;
}

/* P9: the argument the DAL's hwReadReg32 takes for a base-less dword offset.
 * Dword units pass the offset; byte units pass the byte address (offset << 2).
 * *arg is written on EVERY outcome, 0 on a refusal (rule 14). */
static inline int rb_dpr_arg(uint32_t units, uint32_t dw, uint32_t *arg) {
    if (arg) *arg = 0u;
    if (units == RB_DPR_UNITS_DWORD) {
        if (arg) *arg = dw;
        return RB_DPR_ARG_OK;
    }
    if (units == RB_DPR_UNITS_BYTE) {
        if (dw > (0xffffffffu >> 2))
            return RB_DPR_ARG_WIDE;
        if (arg) *arg = dw << 2;
        return RB_DPR_ARG_OK;
    }
    return RB_DPR_ARG_UNITS;
}

/* Decide whether this hooked read also runs a probe. Call once per DAL read,
 * AFTER rb_dre_note_read so reads already counts this read. A GO must be paired
 * with rb_dpr_end. */
static inline unsigned rb_dpr_begin(rb_dpr_state_t *st, uint64_t reads, int self_ok) {
    if (reads == 0u || (reads % RB_DPR_EVERY) != 0u)
        return RB_DPR_SKIP;                                   /* P1 */
    if (!self_ok) {
        st->selfbad++;
        return RB_DPR_NOSELF;                                 /* P8 */
    }
    if (st->inprobe) {
        st->reent++;
        return RB_DPR_REENT;                                  /* P2, P3 */
    }
    st->inprobe = 1u;
    st->n++;                                                  /* P3: only here */
    return RB_DPR_GO;
}

static inline void rb_dpr_end(rb_dpr_state_t *st) {
    st->inprobe = 0u;                                         /* P10 */
}

/* Record one probe's value. `by` is the path that ran it (P11). Returns 1 ONLY
 * on the first DEAD that follows a VALID probe, which is the sighting the kext
 * logs and captures. The context is the DAL ring at that moment: the caller has
 * already pushed the read that triggered the probe, so that op is the newest. */
static inline int rb_dpr_note(rb_dpr_state_t *st, const rb_dre_state_t *dre,
                              uint64_t read_idx, uint32_t val, uint32_t by) {
    if (val != RB_DRE_DEAD) {
        st->last_ok_idx = read_idx;                           /* P6 */
        st->last_ok_val = val;
        st->valid_seen = 1u;
        return 0;
    }
    st->dead_n++;
    if (!st->valid_seen)                                      /* P4 */
        return 0;
    if (st->first_dead_idx != 0u)                             /* P5 */
        return 0;
    st->first_dead_idx = read_idx;
    st->first_dead_by = by;                                   /* P11 */
    uint32_t n = dre->ring_n;                                 /* P7 */
    if (n > RB_DPR_CTX)
        n = RB_DPR_CTX;
    for (uint32_t j = 0; j < n; j++) {
        st->ctx[j] = dre->ring[(dre->ring_head + RB_DRE_RING - n + j)
                               & (RB_DRE_RING - 1u)];
    }
    st->ctx_n = n;
    return 1;
}

/* Publish on the first probe, every 64th, and always on a sighting. Counters
 * are published periodically, so a reading is stale by design (rule 31). */
static inline int rb_dpr_publish_due(const rb_dpr_state_t *st, int sighting) {
    return sighting || st->n == 1u || (st->n & 63u) == 0u;
}

/* Renders ops [first, first+count) of the probe context, for the diag string
 * keys. Three ops always fit in the 63-byte value (3 * 18 + 2 = 56 at the worst
 * width), which is why the kext publishes three keys and not one. */
static inline int rb_dpr_format_part(const rb_dpr_state_t *st, unsigned first,
                                     unsigned count, char *out, unsigned outlen) {
    rb_dre_capture_t c = {0};
    if (out && outlen)
        out[0] = '\0';
    if (count > RB_DRE_CTX || first + count > st->ctx_n)
        return RB_DRE_FMT_RANGE;
    for (unsigned j = 0; j < count; j++)
        c.ctx[j] = st->ctx[first + j];
    c.ctx_n = count;
    return rb_dre_format_ctx(&c, 0u, count, out, outlen);
}

#endif /* RB_DALREGRESS_H */
