/* rb_dalring.h - the TAIL of the DAL register stream, kept so a stall shows itself.
 *
 * WHY. dal_tr0..15 (192 ops, kern_start.cpp rbgpu_dal_trace) records the HEAD of
 * the stream and stops. 3ext-o showed AmdDalHelper::powerUp never returns while
 * reads keep flowing (~470 hw/s, ~157 atom/s), so the thread is most likely
 * spinning on a register poll. That poll is the tail. This file keeps the last
 * RB_DALRING_N ops in a ring, names the caller of each op by return address, and
 * detects a tight poll by a run of the same kind+reg.
 *
 * PURE. No kernel calls, no allocation, no locks. The kext supplies the thread
 * identity and the memory read; everything that decides is here, so hosttest
 * decides it too (rule 14: every refusal is a code, never a silent bool).
 *
 * CONCURRENCY. The ring is written from DAL hooks that may run on more than one
 * thread. Indices are masked, so a race can never index out of range, but a
 * torn or lost entry is possible. The same_thread counts are the control for
 * that: an op on the powerUp thread and an op elsewhere are counted apart.
 *
 * FRAME WALK. rb_dalring_walk never dereferences a pointer it has not validated
 * (rule 19). Every address is checked against the kernel floors before the read
 * callback sees it, and the walk stops after two return addresses.
 */
#ifndef RB_DALRING_H
#define RB_DALRING_H

#include <stdint.h>

#define RB_DALRING_N           16u      /* ops kept                          */
#define RB_DALRING_STRS         8u      /* published strings: two entries each */
#define RB_DALRING_STRMAX      60u      /* chars per string, excluding NUL   */
#define RB_DALRING_BUFSZ       61u      /* STRMAX + NUL                      */
#define RB_DALRING_PERIOD     256u      /* publish every 256th op            */
#define RB_DALRING_POW_MIN      8u      /* publish at rep 8, 16, 32, ...     */
#define RB_DALRING_ENTRY_LEN   29u      /* "i" kind reg val ret term        */

/* Rule 19. A kalloc'd (heap or stack) pointer is >= KALLOC_FLOOR. A kext text
 * address is >= KEXT_FLOOR and below KALLOC_FLOOR. */
#define RB_DALRING_KALLOC_FLOOR 0xffffff8000000000ULL
#define RB_DALRING_KEXT_FLOOR   0xffffff7f80000000ULL
/* A caller frame can sit no further than this above its callee. A larger jump
 * means the saved-rbp chain is not a chain of frames. */
#define RB_DALRING_FRAME_SPAN   0x4000ULL

enum {
    RB_DALRING_OK       = 0,
    RB_DALRING_NULL     = 1,   /* a required pointer was NULL          */
    RB_DALRING_BADKIND  = 2,   /* kind is not one of r, w, A, B        */
};

enum {
    RB_DALRING_FMT_OK       = 0,
    RB_DALRING_FMT_NULL     = 1,
    RB_DALRING_FMT_BADLEVEL = 2,   /* level is not 1 or 2                */
    RB_DALRING_FMT_OVERFLOW = 3,   /* an entry would not fit: never silent */
};

enum {
    RB_DALRING_WALK_OK      = 0,   /* ret1 and ret2 both validated       */
    RB_DALRING_WALK_NOFRAME = 1,   /* fp0 refused: nothing read          */
    RB_DALRING_WALK_BADRET  = 2,   /* ret1 refused or unreadable: ret1=0 */
    RB_DALRING_WALK_ONEONLY = 3,   /* ret1 valid, ret2 refused: ret2=0   */
};

typedef struct {
    char     kind;   /* 'r' hwRead, 'w' writeReg32 (2 or 4 arg), 'A' atom, 'B' vbios */
    uint32_t reg;
    uint32_t val;
    uint64_t ret1;   /* level 1: return address in the hook's caller        */
    uint64_t ret2;   /* level 2: return address one frame further up, or 0  */
    uint32_t same;   /* 1 if the op ran on the AmdDalHelper::powerUp thread */
} rb_dalring_op_t;

typedef struct {
    rb_dalring_op_t op[RB_DALRING_N];
    uint32_t n;          /* total ops pushed (wraps at 2^32)                */
    uint32_t rep;        /* current run of the same kind+reg, 1 = first op  */
    uint32_t rep_max;    /* longest run seen                                */
    uint64_t ops_same;   /* ops on the powerUp thread                       */
    uint64_t ops_other;  /* ops on any other thread, or no thread stamped   */
} rb_dalring_t;

/* Kind validation. Returns 1 for a kind the ring accepts. */
static inline int rb_dalring_kind_ok(char k) {
    return k == 'r' || k == 'w' || k == 'A' || k == 'B';
}

/* Push one op. cur_thr is the calling thread, pu_thr the powerUp thread. An op
 * is "same" only when pu_thr is stamped (non-zero) AND equal to cur_thr, so an
 * unstamped ring cannot count every op as same. Returns a code. A refused op
 * changes nothing. */
static inline int rb_dalring_push(rb_dalring_t *r, char kind, uint32_t reg,
                                  uint32_t val, uint64_t ret1, uint64_t ret2,
                                  uint64_t cur_thr, uint64_t pu_thr) {
    if (r == 0)
        return RB_DALRING_NULL;
    if (!rb_dalring_kind_ok(kind))
        return RB_DALRING_BADKIND;

    const uint32_t mask = RB_DALRING_N - 1u;
    const uint32_t idx  = r->n & mask;
    int cont = 0;
    if (r->n != 0u) {
        const rb_dalring_op_t *prev = &r->op[(r->n - 1u) & mask];
        cont = (prev->kind == kind && prev->reg == reg);
    }
    r->rep = cont ? r->rep + 1u : 1u;
    if (r->rep > r->rep_max)
        r->rep_max = r->rep;

    const uint32_t same = (pu_thr != 0u && cur_thr == pu_thr) ? 1u : 0u;
    rb_dalring_op_t *o = &r->op[idx];
    o->kind = kind;
    o->reg  = reg;
    o->val  = val;
    o->ret1 = ret1;
    o->ret2 = ret2;
    o->same = same;
    r->n++;
    if (same)
        r->ops_same++;
    else
        r->ops_other++;
    return RB_DALRING_OK;
}

/* The publish trigger. True every 256th op, and whenever the run reaches a
 * power of two of at least RB_DALRING_POW_MIN. A tight poll publishes at
 * 8, 16, 32, ... so the record of the poll exists while it is still running. */
static inline int rb_dalring_should_publish(uint32_t opcount, uint32_t rep) {
    if (opcount != 0u && (opcount % RB_DALRING_PERIOD) == 0u)
        return 1;
    if (rep >= RB_DALRING_POW_MIN && (rep & (rep - 1u)) == 0u)
        return 1;
    return 0;
}

/* Frame walk. rd is called ONLY on addresses this function has validated.
 * fp0 is the hook's own frame (__builtin_frame_address(0)). Reads at most
 * three words: fp0+8 (ret1), fp0 (saved rbp), fp1+8 (ret2). The fourth
 * level is never read. Any doubt stores 0 in the output. */
typedef int (*rb_dalring_rd64_fn)(void *ctx, uint64_t addr, uint64_t *out);

static inline int rb_dalring_fp_ok(uint64_t fp) {
    return fp != 0u && (fp & 7u) == 0u && fp >= RB_DALRING_KALLOC_FLOOR;
}

static inline int rb_dalring_text_ok(uint64_t p) {
    return p >= RB_DALRING_KEXT_FLOOR && p < RB_DALRING_KALLOC_FLOOR;
}

static inline int rb_dalring_walk(uint64_t fp0, rb_dalring_rd64_fn rd, void *ctx,
                                  uint64_t *ret1, uint64_t *ret2) {
    if (ret1 == 0 || ret2 == 0 || rd == 0)
        return RB_DALRING_WALK_NOFRAME;
    *ret1 = 0u;
    *ret2 = 0u;
    if (!rb_dalring_fp_ok(fp0))
        return RB_DALRING_WALK_NOFRAME;

    uint64_t r1 = 0u;
    if (rd(ctx, fp0 + 8u, &r1) != 0 || !rb_dalring_text_ok(r1))
        return RB_DALRING_WALK_BADRET;
    *ret1 = r1;

    uint64_t fp1 = 0u;
    if (rd(ctx, fp0, &fp1) != 0)
        return RB_DALRING_WALK_ONEONLY;
    if (!rb_dalring_fp_ok(fp1) || fp1 <= fp0 || fp1 - fp0 > RB_DALRING_FRAME_SPAN)
        return RB_DALRING_WALK_ONEONLY;

    uint64_t r2 = 0u;
    if (rd(ctx, fp1 + 8u, &r2) != 0 || !rb_dalring_text_ok(r2))
        return RB_DALRING_WALK_ONEONLY;
    *ret2 = r2;
    return RB_DALRING_WALK_OK;
}

/* The full 64-bit return addresses of the MOST RECENT op, which is the last op of
 * the current repeat run while one is running. Published as dal_rep_ret1 and
 * dal_rep_ret2. An empty ring gives 0 and 0 (never a stale slot). A refused walk
 * gives 0 because the walk stores 0 on refusal. Returns a code; NULL refuses and
 * zeroes whichever output is present. */
enum {
    RB_DALRING_LAST_OK   = 0,
    RB_DALRING_LAST_NULL = 1,
};

static inline int rb_dalring_last_rets(const rb_dalring_t *r,
                                       uint64_t *ret1, uint64_t *ret2) {
    if (ret1 != 0) *ret1 = 0u;
    if (ret2 != 0) *ret2 = 0u;
    if (r == 0 || ret1 == 0 || ret2 == 0)
        return RB_DALRING_LAST_NULL;
    if (r->n == 0u)
        return RB_DALRING_LAST_OK;
    const rb_dalring_op_t *o = &r->op[(r->n - 1u) & (RB_DALRING_N - 1u)];
    *ret1 = o->ret1;
    *ret2 = o->ret2;
    return RB_DALRING_LAST_OK;
}

/* ---- formatter ---------------------------------------------------------- */

#define RB_DALRING_HEX "0123456789abcdef"

static inline void rb_dalring_hex8(char *dst, uint32_t v) {
    for (unsigned i = 0; i < 8u; i++)
        dst[i] = RB_DALRING_HEX[(v >> (28u - 4u * i)) & 0xfu];
}

/* One entry: "<i><kind><reg8> <val8> <ret8><term>". term is ';' for an op on
 * the powerUp thread and ',' for any other. ret is the LOW 32 bits of the chosen
 * level: a kext text address is fixed-base within a boot, so the low word is
 * what identifies the call site, and it is what fits the 60-char bound. */
static inline void rb_dalring_entry(char *dst, unsigned j,
                                    const rb_dalring_op_t *o, uint64_t ret) {
    dst[0] = RB_DALRING_HEX[j & 0xfu];
    dst[1] = o->kind;
    rb_dalring_hex8(dst + 2, o->reg);
    dst[10] = ' ';
    rb_dalring_hex8(dst + 11, o->val);
    dst[19] = ' ';
    rb_dalring_hex8(dst + 20, (uint32_t)(ret & 0xffffffffu));
    dst[28] = o->same ? ';' : ',';
}

/* Renders the last min(n,16) ops, OLDEST FIRST, so the newest is LAST. Entry j
 * carries index j (hex), so the order is unambiguous. Two entries per string,
 * joined by one space: at most 2*29 + 1 = 59 chars, inside the 60 bound.
 * Strings past the last entry are set to "". level picks which return address
 * is printed: 1 (the hook's caller) or 2 (one frame further up). */
static inline int rb_dalring_format(const rb_dalring_t *r, unsigned level,
                                    char out[RB_DALRING_STRS][RB_DALRING_BUFSZ]) {
    if (r == 0 || out == 0)
        return RB_DALRING_FMT_NULL;
    if (level != 1u && level != 2u)
        return RB_DALRING_FMT_BADLEVEL;

    for (unsigned s = 0; s < RB_DALRING_STRS; s++)
        out[s][0] = '\0';

    const uint32_t mask = RB_DALRING_N - 1u;
    const unsigned k = r->n < RB_DALRING_N ? (unsigned)r->n : (unsigned)RB_DALRING_N;
    for (unsigned j = 0; j < k; j++) {
        const uint32_t slot = (r->n - (uint32_t)k + (uint32_t)j) & mask;
        const rb_dalring_op_t *o = &r->op[slot];
        const uint64_t ret = (level == 1u) ? o->ret1 : o->ret2;
        const unsigned s = j / 2u;
        const unsigned at = (j % 2u == 0u) ? 0u : (RB_DALRING_ENTRY_LEN + 1u);
        if (at + RB_DALRING_ENTRY_LEN > RB_DALRING_STRMAX)
            return RB_DALRING_FMT_OVERFLOW;   /* unreachable by construction */
        char *dst = out[s] + at;
        if (at != 0u)
            out[s][RB_DALRING_ENTRY_LEN] = ' ';
        rb_dalring_entry(dst, j, o, ret);
        dst[RB_DALRING_ENTRY_LEN] = '\0';
    }
    return RB_DALRING_FMT_OK;
}

#endif /* RB_DALRING_H */
