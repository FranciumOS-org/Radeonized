/* rb_dalring.h: the tail recorder for the DAL stall (3ext-o section 7).
 *
 * Each case pins something the kext depends on and a comment could get wrong:
 *  - the ring keeps the LAST 16 ops, oldest first, so the newest entry is last;
 *  - a poll is a run of the same kind AND reg; interleaving is not a poll;
 *  - the publish trigger is the 256th op, and a run that reaches 8, 16, 32...;
 *  - a formatted string never exceeds 60 chars, even with 8-digit fields;
 *  - the frame walk reads ONLY validated addresses, and at most three words;
 *  - every refusal returns a code, and a refused op changes nothing.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dalring.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dalring: %s\n", what); fails++; }
}

/* ---- fake memory for the walk ------------------------------------------- */

#define FM_MAX 16
typedef struct {
    uint64_t addr[FM_MAX];
    uint64_t val[FM_MAX];
    int      n;
    unsigned reads;            /* how many times rd was called            */
    uint64_t min_read;         /* lowest address rd was asked for         */
} fakemem;

static void fm_init(fakemem *m) {
    memset(m, 0, sizeof(*m));
    m->min_read = UINT64_MAX;
}
static void fm_put(fakemem *m, uint64_t a, uint64_t v) {
    m->addr[m->n] = a;
    m->val[m->n] = v;
    m->n++;
}
/* Refuses any address it does not hold. The walk must not depend on this
 * refusal for safety; it is the fake's way of saying "unmapped". */
static int fm_rd(void *ctx, uint64_t addr, uint64_t *out) {
    fakemem *m = (fakemem *)ctx;
    m->reads++;
    if (addr < m->min_read)
        m->min_read = addr;
    for (int i = 0; i < m->n; i++) {
        if (m->addr[i] == addr) {
            *out = m->val[i];
            return 0;
        }
    }
    return -1;
}

#define FP0  0xffffff8000100000ULL       /* hook's frame (kalloc range)  */
#define FP1  (FP0 + 0x200ULL)            /* caller's frame, higher       */
#define RET1 0xffffff7f80123456ULL       /* text: hook's caller          */
#define RET2 0xffffff7f80abcdefULL       /* text: one frame further up   */

static void walk_std(fakemem *m) {
    fm_init(m);
    fm_put(m, FP0 + 8, RET1);
    fm_put(m, FP0, FP1);
    fm_put(m, FP1 + 8, RET2);
}

/* ---- ring helpers ----------------------------------------------------------- */

static void push_r(rb_dalring_t *r, uint32_t reg, uint32_t val) {
    (void)rb_dalring_push(r, 'r', reg, val, 0, 0, 0, 0);
}

/* A string of the expected length, for the exact-text checks. */
static int streq(const char *a, const char *b) { return strcmp(a, b) == 0; }

int dalring_tests(void);

int dalring_tests(void) {
    fails = 0;
    static char s[RB_DALRING_STRS][RB_DALRING_BUFSZ];
    rb_dalring_t r;
    fakemem m;
    uint64_t r1, r2;

    /* ---- constants the layout depends on ------------------------------- */
    ck(RB_DALRING_ENTRY_LEN * 2u + 1u <= RB_DALRING_STRMAX,
       "two entries and the joining space fit in 60 chars");
    ck(RB_DALRING_BUFSZ == RB_DALRING_STRMAX + 1u, "buffer is string + NUL");
    ck(RB_DALRING_STRS * 2u == RB_DALRING_N,
       "eight strings of two entries cover the sixteen-op ring");

    /* ---- push: refusal codes, and a refused op changes nothing --------- */
    memset(&r, 0, sizeof(r));
    ck(rb_dalring_push(NULL, 'r', 1, 1, 0, 0, 0, 0) == RB_DALRING_NULL,
       "NULL ring is refused with RB_DALRING_NULL");
    ck(rb_dalring_push(&r, 'x', 1, 1, 0, 0, 0, 0) == RB_DALRING_BADKIND,
       "kind 'x' is refused with RB_DALRING_BADKIND");
    ck(rb_dalring_push(&r, '2', 1, 1, 0, 0, 0, 0) == RB_DALRING_BADKIND,
       "raw kind '2' is refused: the kext maps writes to 'w' before the push");
    ck(rb_dalring_push(&r, 'R', 1, 1, 0, 0, 0, 0) == RB_DALRING_BADKIND,
       "kind is case-sensitive: 'R' refused, 'r' is the hwRead kind");
    ck(r.n == 0 && r.rep == 0 && r.ops_same == 0 && r.ops_other == 0,
       "refused ops change no counter");

    /* ---- order and wrap ------------------------------------------------ */
    memset(&r, 0, sizeof(r));
    ck(rb_dalring_push(&r, 'r', 0x10, 0xaa, RET1, RET2, 0, 0) == RB_DALRING_OK,
       "a valid push returns RB_DALRING_OK");
    (void)rb_dalring_push(&r, 'w', 0x20, 0xbb, 0, 0, 0, 0);
    (void)rb_dalring_push(&r, 'A', 0x30, 0xcc, 0, 0, 0, 0);
    ck(r.n == 3, "three ops pushed, n counts them");
    ck(r.op[0].kind == 'r' && r.op[0].reg == 0x10 && r.op[0].val == 0xaa
       && r.op[0].ret1 == RET1 && r.op[0].ret2 == RET2,
       "op 0 keeps kind, reg, val and both return addresses");
    ck(r.op[1].kind == 'w' && r.op[1].reg == 0x20 && r.op[2].kind == 'A'
       && r.op[2].reg == 0x30, "ops 1 and 2 land in slots 1 and 2 in order");

    memset(&r, 0, sizeof(r));
    for (uint32_t i = 0; i < 20u; i++)
        push_r(&r, i, 0);
    ck(r.n == 20u, "twenty pushes: n is the total, not the window");
    ck(r.op[4].reg == 4u, "slot 4 holds op 4: the oldest kept of twenty pushes");
    ck(r.op[3].reg == 19u, "slot 3 holds op 19: the newest of twenty pushes");
    ck(r.op[15].reg == 15u, "slot 15 holds op 15, untouched by the wrap");

    /* ---- repeat detection --------------------------------------------- */
    memset(&r, 0, sizeof(r));
    for (int i = 0; i < 5; i++)
        push_r(&r, 5, 0);
    ck(r.rep == 5u && r.rep_max == 5u, "five of the same kind+reg: rep 5, rep_max 5");
    (void)rb_dalring_push(&r, 'w', 5, 0, 0, 0, 0, 0);
    ck(r.rep == 1u, "same reg, different kind: the run resets to 1");
    ck(r.rep_max == 5u, "rep_max survives the reset");
    push_r(&r, 6, 0);
    ck(r.rep == 1u, "same kind, different reg: the run resets to 1");

    memset(&r, 0, sizeof(r));
    for (int i = 0; i < 10; i++)
        push_r(&r, (i & 1) ? 6u : 5u, 0);       /* r5 r6 r5 r6 ... */
    ck(r.rep == 1u && r.rep_max == 1u,
       "interleaved r5/r6 is NOT a poll: rep stays 1 across ten ops");

    memset(&r, 0, sizeof(r));
    (void)rb_dalring_push(&r, 'A', 7, 0, 0, 0, 0, 0);
    (void)rb_dalring_push(&r, 'B', 7, 0, 0, 0, 0, 0);
    ck(r.rep == 1u, "atom and vbios ops on the same reg are different kinds");

    /* ---- thread identity ---------------------------------------------- */
    memset(&r, 0, sizeof(r));
    (void)rb_dalring_push(&r, 'r', 1, 0, 0, 0, 0, 0);          /* pu 0       */
    ck(r.op[0].same == 0 && r.ops_other == 1 && r.ops_same == 0,
       "pu 0 (unstamped) and cur 0: NOT same - an unstamped ring counts other");
    (void)rb_dalring_push(&r, 'r', 1, 0, 0, 0, 0x1000, 0x1000);
    ck(r.op[1].same == 1 && r.ops_same == 1, "cur == pu: same");
    (void)rb_dalring_push(&r, 'r', 1, 0, 0, 0, 0x2000, 0x1000);
    ck(r.op[2].same == 0 && r.ops_other == 2, "cur != pu: other");
    ck(r.ops_same + r.ops_other == r.n, "same + other accounts for every op");

    /* ---- publish trigger ---------------------------------------------- */
    ck(rb_dalring_should_publish(256u, 1u) == 1, "op 256 publishes");
    ck(rb_dalring_should_publish(512u, 3u) == 1, "op 512 publishes at any rep");
    ck(rb_dalring_should_publish(255u, 1u) == 0, "op 255 does not publish");
    ck(rb_dalring_should_publish(257u, 1u) == 0, "op 257 does not publish");
    ck(rb_dalring_should_publish(0u, 1u) == 0, "op 0 is not a publish point");
    ck(rb_dalring_should_publish(1u, 8u) == 1, "rep 8 publishes");
    ck(rb_dalring_should_publish(1u, 16u) == 1, "rep 16 publishes");
    ck(rb_dalring_should_publish(1u, 32u) == 1, "rep 32 publishes");
    ck(rb_dalring_should_publish(1u, 128u) == 1, "rep 128 publishes");
    ck(rb_dalring_should_publish(1u, 7u) == 0, "rep 7 does not publish");
    ck(rb_dalring_should_publish(1u, 9u) == 0, "rep 9 does not publish");
    ck(rb_dalring_should_publish(1u, 12u) == 0, "rep 12 does not publish");
    ck(rb_dalring_should_publish(1u, 4u) == 0,
       "rep 4 is a power of two but below the minimum: no publish");
    ck(rb_dalring_should_publish(1u, 2u) == 0, "rep 2 does not publish");
    ck(rb_dalring_should_publish(1u, 1u) == 0, "rep 1 does not publish");
    ck(rb_dalring_should_publish(1u, 0u) == 0, "rep 0 does not publish");

    /* A tight poll of 40 identical ops fires at rep 8, 16 and 32, and nowhere
     * else in that run. */
    memset(&r, 0, sizeof(r));
    unsigned fire_n[8], fires = 0;
    for (uint32_t i = 1; i <= 40u; i++) {
        push_r(&r, 0x39d8u, 0);
        if (rb_dalring_should_publish(r.n, r.rep) && fires < 8u)
            fire_n[fires++] = i;
    }
    ck(fires == 3u && fire_n[0] == 8u && fire_n[1] == 16u && fire_n[2] == 32u,
       "a 40-op poll publishes at ops 8, 16, 32 only");

    /* Interleaved reads never grow the run, so only the 256th op publishes. */
    memset(&r, 0, sizeof(r));
    fires = 0;
    for (uint32_t i = 1; i <= 512u; i++) {
        push_r(&r, (i & 1) ? 5u : 6u, 0);
        if (rb_dalring_should_publish(r.n, r.rep) && fires < 8u)
            fire_n[fires++] = i;
    }
    ck(fires == 2u && fire_n[0] == 256u && fire_n[1] == 512u,
       "512 interleaved ops publish at 256 and 512 only");

    /* ---- dal_rep_ret1 / dal_rep_ret2: the last op of the run ----------- */
    {
        uint64_t a1 = 0, a2 = 0;
        fakemem z;
        memset(&r, 0, sizeof(r));
        ck(rb_dalring_last_rets(&r, &a1, &a2) == RB_DALRING_LAST_OK && a1 == 0 && a2 == 0,
           "an empty ring publishes 0 and 0");
        /* A stale slot must not leak: the ring is zero at start, but a reused
         * one could hold old ops in slots the count no longer names. */
        r.op[15].ret1 = 0xffffff7fdeadbeefULL;
        r.op[15].ret2 = 0xffffff7fcafef00dULL;
        a1 = 0xdeadULL; a2 = 0xbeefULL;
        ck(rb_dalring_last_rets(&r, &a1, &a2) == RB_DALRING_LAST_OK && a1 == 0 && a2 == 0,
           "an empty ring ignores stale slots and publishes 0 and 0");

        ck(rb_dalring_last_rets(NULL, &a1, &a2) == RB_DALRING_LAST_NULL,
           "NULL ring refused with RB_DALRING_LAST_NULL");
        ck(a1 == 0 && a2 == 0, "a refused read zeroes both outputs");
        a1 = 0xdeadULL;
        ck(rb_dalring_last_rets(&r, &a1, NULL) == RB_DALRING_LAST_NULL && a1 == 0,
           "NULL ret2 refused, and the ret1 output present is zeroed");

        /* Follows the last op of a run, full 64 bits, not the low word. */
        memset(&r, 0, sizeof(r));
        (void)rb_dalring_push(&r, 'r', 5, 0, 0xffffff7f80111111ULL, 0xffffff7f80222222ULL,
                              0, 0);
        (void)rb_dalring_push(&r, 'r', 5, 0, 0xffffff7f80333333ULL, 0xffffff7f80444444ULL,
                              0, 0);
        a1 = 0; a2 = 0;
        ck(r.rep == 2u, "two same-reg ops: the run is 2");
        ck(rb_dalring_last_rets(&r, &a1, &a2) == RB_DALRING_LAST_OK
           && a1 == 0xffffff7f80333333ULL && a2 == 0xffffff7f80444444ULL,
           "the rets follow the LAST op of the run, all 64 bits");

        /* A refused walk publishes 0, and the run still counts it. Taken from the
         * real walk, not a hand-written zero: fp 0 is refused and stores 0. */
        walk_std(&z);
        uint64_t w1 = 0xdeadULL, w2 = 0xbeefULL;
        int wc = rb_dalring_walk(0ULL, fm_rd, &z, &w1, &w2);
        ck(wc == RB_DALRING_WALK_NOFRAME && w1 == 0 && w2 == 0,
           "the walk refuses fp 0 and stores 0 in both outputs");
        (void)rb_dalring_push(&r, 'r', 5, 0, w1, w2, 0, 0);
        a1 = 0xdeadULL; a2 = 0xbeefULL;
        ck(r.rep == 3u, "the refused op still extends the run");
        ck(rb_dalring_last_rets(&r, &a1, &a2) == RB_DALRING_LAST_OK && a1 == 0 && a2 == 0,
           "after a refused walk the published rets reset to 0");

        /* One-only refusal: ret1 survives, ret2 is 0. */
        walk_std(&z);
        z.n = 0;
        fm_put(&z, FP0 + 8, RET1);
        fm_put(&z, FP0, FP1);
        fm_put(&z, FP1 + 8, 0);
        w1 = 0; w2 = 0;
        wc = rb_dalring_walk(FP0, fm_rd, &z, &w1, &w2);
        ck(wc == RB_DALRING_WALK_ONEONLY, "the one-only walk case is ONEONLY");
        (void)rb_dalring_push(&r, 'r', 5, 0, w1, w2, 0, 0);
        ck(rb_dalring_last_rets(&r, &a1, &a2) == RB_DALRING_LAST_OK
           && a1 == RET1 && a2 == 0,
           "a one-only walk publishes ret1 and 0 for ret2");

        /* A different reg ends the run: the rets follow the new op. */
        (void)rb_dalring_push(&r, 'A', 9, 0, 0xffffff7f80555555ULL, 0xffffff7f80666666ULL,
                              0, 0);
        ck(rb_dalring_last_rets(&r, &a1, &a2) == RB_DALRING_LAST_OK
           && a1 == 0xffffff7f80555555ULL && a2 == 0xffffff7f80666666ULL,
           "a new run's first op takes over the published rets");
    }

    /* ---- formatter: exact text ---------------------------------------- */
    memset(&r, 0, sizeof(r));
    ck(rb_dalring_format(&r, 1u, s) == RB_DALRING_FMT_OK, "empty ring formats OK");
    ck(s[0][0] == '\0' && s[7][0] == '\0', "empty ring: every string is empty");

    memset(&r, 0, sizeof(r));
    (void)rb_dalring_push(&r, 'r', 0x39d8, 0x5, 0xffffff7f80123456ULL,
                          0xffffff7f80abcdefULL, 0x1000, 0x1000);
    (void)rb_dalring_push(&r, 'w', 0x12, 0xdeadbeef, 0xffffff7f80000042ULL,
                          0, 0x2000, 0x1000);
    (void)rb_dalring_push(&r, 'A', 0xabc, 0, 0xffffff7f80000099ULL,
                          0, 0x1000, 0x1000);
    ck(rb_dalring_format(&r, 1u, s) == RB_DALRING_FMT_OK, "three ops format OK");
    ck(streq(s[0], "0r000039d8 00000005 80123456; 1w00000012 deadbeef 80000042,"),
       "string 0 is entries 0 and 1, space-joined, same=';' other=','");
    ck(streq(s[1], "2A00000abc 00000000 80000099;"),
       "string 1 is entry 2 alone, and the index is hex '2'");
    ck(s[2][0] == '\0' && s[7][0] == '\0', "strings past the last entry are empty");

    /* ---- formatter: newest is LAST, index order is unambiguous --------- */
    memset(&r, 0, sizeof(r));
    for (uint32_t i = 0; i < 20u; i++)
        push_r(&r, i, 0x100u + i);
    ck(rb_dalring_format(&r, 1u, s) == RB_DALRING_FMT_OK, "twenty ops format OK");
    ck(s[0][0] == '0' && s[0][1] == 'r' && strncmp(s[0] + 2, "00000004", 8) == 0,
       "the oldest entry in the window is op 4, with index 0");
    ck(s[7][30] == 'f' && s[7][31] == 'r' && strncmp(s[7] + 32, "00000013", 8) == 0,
       "the newest entry is index f, op 19, in the LAST string");
    ck(s[7][0] == 'e' && strncmp(s[7] + 2, "00000012", 8) == 0,
       "the entry before the newest is index e and is op 18");

    /* ---- formatter: level selects which return address is printed ----- */
    memset(&r, 0, sizeof(r));
    (void)rb_dalring_push(&r, 'r', 1, 2, 0xffffff7f11112222ULL,
                          0xffffff7f33334444ULL, 0, 0);
    ck(rb_dalring_format(&r, 1u, s) == RB_DALRING_FMT_OK
       && strncmp(s[0] + 20, "11112222", 8) == 0,
       "level 1 prints the low word of ret1");
    ck(rb_dalring_format(&r, 2u, s) == RB_DALRING_FMT_OK
       && strncmp(s[0] + 20, "33334444", 8) == 0,
       "level 2 prints the low word of ret2");

    /* ---- formatter: worst-case widths and the 60-char bound ----------- */
    memset(&r, 0, sizeof(r));
    for (uint32_t i = 0; i < 16u; i++) {
        (void)rb_dalring_push(&r, 'B', 0xffffffffu, 0xffffffffu,
                              0xffffffffffffffffULL, 0xffffffffffffffffULL,
                              (i & 1u) ? 0x7u : 0x1u, 0x7u);
    }
    ck(rb_dalring_format(&r, 1u, s) == RB_DALRING_FMT_OK, "full ring, all 8-digit ones, formats OK");
    {
        int all59 = 1, bounded = 1, sep = 1;
        for (unsigned i = 0; i < RB_DALRING_STRS; i++) {
            size_t len = strlen(s[i]);
            if (len > RB_DALRING_STRMAX) bounded = 0;
            if (len != 59u) all59 = 0;
            if (s[i][29] != ' ') sep = 0;
        }
        ck(bounded, "every string is at most 60 chars with 8-digit fields");
        ck(all59, "every full string is exactly 59 chars: two entries and one space");
        ck(sep, "the joining space sits at index 29 in every full string");
    }
    /* The high word of ret must never reach the output: level 1 masks to
     * the low 32 bits, and the 0xffffffff ones here make a swapped word visible
     * only if the test uses different high and low words. */
    memset(&r, 0, sizeof(r));
    (void)rb_dalring_push(&r, 'r', 0x1, 0x2, 0x1234567890abcdefULL, 0, 0, 0);
    (void)rb_dalring_format(&r, 1u, s);
    ck(strncmp(s[0] + 20, "90abcdef", 8) == 0,
       "the printed ret is the LOW 32 bits, not the high word");

    /* The same/other terminator. */
    memset(&r, 0, sizeof(r));
    (void)rb_dalring_push(&r, 'r', 1, 0, 0, 0, 7, 7);
    (void)rb_dalring_push(&r, 'r', 1, 0, 0, 0, 8, 7);
    (void)rb_dalring_format(&r, 1u, s);
    ck(s[0][28] == ';' && s[0][29] == ' ' && s[0][59 - 1] == ',',
       "a same-thread entry ends ';', an other-thread entry ends ','");

    /* ---- formatter: refusals are codes -------------------------------- */
    ck(rb_dalring_format(NULL, 1u, s) == RB_DALRING_FMT_NULL, "NULL ring refused");
    ck(rb_dalring_format(&r, 1u, NULL) == RB_DALRING_FMT_NULL, "NULL out refused");
    ck(rb_dalring_format(&r, 0u, s) == RB_DALRING_FMT_BADLEVEL, "level 0 refused");
    ck(rb_dalring_format(&r, 3u, s) == RB_DALRING_FMT_BADLEVEL, "level 3 refused");

    /* ---- frame walk: the happy path ----------------------------------- */
    walk_std(&m);
    r1 = 0xdeadULL; r2 = 0xbeefULL;
    ck(rb_dalring_walk(FP0, fm_rd, &m, &r1, &r2) == RB_DALRING_WALK_OK,
       "a well-formed two-frame chain walks OK");
    ck(r1 == RET1 && r2 == RET2, "both return addresses come back");
    ck(m.reads == 3u, "the happy walk reads exactly three words");

    /* ---- frame walk: refusals read NOTHING -------------------------- */
    fm_init(&m); r1 = 0xdeadULL; r2 = 0xbeefULL;
    ck(rb_dalring_walk(FP0 + 4u, fm_rd, &m, &r1, &r2) == RB_DALRING_WALK_NOFRAME,
       "an unaligned fp0 is refused");
    ck(m.reads == 0u, "an unaligned fp0 reads nothing");
    ck(r1 == 0u && r2 == 0u, "a refused walk stores 0, never a stale value");

    fm_init(&m); r1 = 0xdeadULL; r2 = 0xbeefULL;
    ck(rb_dalring_walk(0ULL, fm_rd, &m, &r1, &r2) == RB_DALRING_WALK_NOFRAME,
       "fp0 == 0 is refused");
    ck(m.reads == 0u, "fp0 == 0 reads nothing");

    fm_init(&m); r1 = 0xdeadULL; r2 = 0xbeefULL;
    ck(rb_dalring_walk(0xffffff7f80100000ULL, fm_rd, &m, &r1, &r2)
       == RB_DALRING_WALK_NOFRAME,
       "an fp0 in the KEXT range is refused: a frame is heap-range (rule 19)");
    ck(m.reads == 0u, "an fp0 below the kalloc floor reads nothing");

    fm_init(&m); r1 = 0xdeadULL; r2 = 0xbeefULL;
    ck(rb_dalring_walk(0x1000ULL, fm_rd, &m, &r1, &r2) == RB_DALRING_WALK_NOFRAME,
       "a small fp0 is refused");
    ck(m.reads == 0u, "a small fp0 reads nothing");

    /* ---- frame walk: ret1 refusals ----------------------------------- */
    {
        fakemem z; fm_init(&z);
        fm_put(&z, FP0 + 8, 0);
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_BADRET,
           "ret1 == 0 is refused");
        ck(r1 == 0u && r2 == 0u, "ret1 refused: both outputs 0");
        ck(z.reads == 1u, "ret1 refused after one read: no frame hop");
    }
    {
        fakemem z; fm_init(&z);
        fm_put(&z, FP0 + 8, 0xffffff8000200000ULL);   /* kalloc range */
        fm_put(&z, FP0, FP1);
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_BADRET,
           "ret1 in the KALLOC range is refused: it is not kext text");
        ck(z.reads == 1u, "a heap-range ret1 stops the walk at one read");
    }
    {
        fakemem z; fm_init(&z);
        fm_put(&z, FP0 + 8, 0xffffff7f7fffffffULL);   /* below the kext floor */
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_BADRET,
           "ret1 below the kext floor is refused");
    }
    {
        fakemem z; fm_init(&z);            /* ret1 not even mapped */
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_BADRET,
           "an unreadable ret1 is refused, not read as 0 and passed");
    }

    /* ---- frame walk: the hop to the caller frame --------------------- */
    {
        fakemem z; walk_std(&z);
        z.n = 0;                                /* keep FP0+8 only */
        fm_put(&z, FP0 + 8, RET1);
        fm_put(&z, FP0, FP0 - 0x100ULL);        /* saved rbp below: not a caller */
        fm_put(&z, FP0 - 0x100ULL + 8, RET2);
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_ONEONLY,
           "a saved rbp BELOW fp0 is refused: the caller frame is above");
        ck(r1 == RET1 && r2 == 0u, "one-only keeps ret1 and zeroes ret2");
        ck(z.reads == 2u, "a backward hop reads fp0+8 and fp0 only");
    }
    {
        fakemem z; walk_std(&z);
        z.n = 0;
        fm_put(&z, FP0 + 8, RET1);
        fm_put(&z, FP0, FP0 + 0x5000ULL);       /* past the frame span */
        fm_put(&z, FP0 + 0x5000ULL + 8, RET2);
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_ONEONLY,
           "a caller frame past the span is refused");
        ck(z.reads == 2u, "a span refusal does not read the far frame");
    }
    {
        fakemem z; walk_std(&z);
        z.n = 0;
        fm_put(&z, FP0 + 8, RET1);
        fm_put(&z, FP0, FP1 + 4u);              /* unaligned saved rbp */
        fm_put(&z, FP1 + 4u + 8, RET2);
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_ONEONLY,
           "an unaligned saved rbp is refused");
        ck(z.reads == 2u, "an unaligned saved rbp reads nothing beyond fp0");
    }
    {
        fakemem z; walk_std(&z);
        z.n = 0;
        fm_put(&z, FP0 + 8, RET1);
        fm_put(&z, FP0, 0);                     /* end of the stack */
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_ONEONLY,
           "a zero saved rbp (top of stack) is refused");
    }
    {
        fakemem z; walk_std(&z);
        z.n = 0;
        fm_put(&z, FP0 + 8, RET1);
        fm_put(&z, FP0, 0x1000ULL);             /* below the kalloc floor */
        fm_put(&z, 0x1000ULL + 8, RET2);
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_ONEONLY,
           "a saved rbp below the kalloc floor is refused");
        ck(z.min_read >= RB_DALRING_KALLOC_FLOOR,
           "no read in the refused-floor case is below the kalloc floor");
    }

    /* ---- frame walk: ret2 refusals ----------------------------------- */
    {
        fakemem z; walk_std(&z);
        z.n = 0;
        fm_put(&z, FP0 + 8, RET1);
        fm_put(&z, FP0, FP1);
        fm_put(&z, FP1 + 8, 0);                 /* ret2 == 0 */
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_ONEONLY,
           "ret2 == 0 is refused: one-only");
        ck(r1 == RET1 && r2 == 0u, "ret2 refused keeps ret1");
    }
    {
        fakemem z; walk_std(&z);
        z.n = 0;
        fm_put(&z, FP0 + 8, RET1);
        fm_put(&z, FP0, FP1);
        fm_put(&z, FP1 + 8, 0xffffff8000200000ULL);
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_ONEONLY,
           "ret2 in the kalloc range is refused");
    }

    /* ---- frame walk: bounded to three words, however deep the chain -- */
    {
        fakemem z; fm_init(&z);
        /* Five frames, each valid, each pointing at the next. */
        uint64_t f[5];
        for (int i = 0; i < 5; i++) f[i] = FP0 + 0x200ULL * (uint64_t)i;
        for (int i = 0; i < 4; i++) fm_put(&z, f[i], f[i + 1]);
        for (int i = 0; i < 5; i++) fm_put(&z, f[i] + 8, RET1 + (uint64_t)i);
        r1 = 0xdeadULL; r2 = 0xbeefULL;
        ck(rb_dalring_walk(f[0], fm_rd, &z, &r1, &r2) == RB_DALRING_WALK_OK,
           "a deep chain still walks OK");
        ck(z.reads == 3u, "a deep chain reads three words: the walk is bounded");
        ck(r1 == RET1 && r2 == RET1 + 1u,
           "ret1 and ret2 are the FIRST and SECOND frames' return addresses");
    }

    /* ---- frame walk: a NULL argument is a code, not a crash ----------- */
    r1 = 0xdeadULL; r2 = 0xbeefULL;
    ck(rb_dalring_walk(FP0, NULL, &m, &r1, &r2) == RB_DALRING_WALK_NOFRAME,
       "a NULL read callback is refused");
    ck(rb_dalring_walk(FP0, fm_rd, &m, NULL, &r2) == RB_DALRING_WALK_NOFRAME,
       "a NULL ret1 output is refused");

    /* ---- rule 19 across every walk: no read below the kalloc floor ---- */
    {
        fakemem z; walk_std(&z);
        (void)rb_dalring_walk(FP0, fm_rd, &z, &r1, &r2);
        ck(z.min_read >= RB_DALRING_KALLOC_FLOOR,
           "the happy walk never reads below the kalloc floor");
    }

    if (fails == 0) { printf("dalring: ok\n"); }
    return fails;
}
