/* rb_dalregress.h: the first-regression capture (3dre).
 *
 * Each case pins something the kext's instrument depends on:
 *  - a regression is a DEAD read over a register that has held a VALID value,
 *    flagged exactly once for the first one, with the index, register, prior
 *    value and the ops before it (R1, R3, R4, R8);
 *  - a register that is DEAD from its first read is `always`, not a regression
 *    (R2, R10); a valid-valid pair is not a regression;
 *  - a second regression, of the same or another register, does not overwrite
 *    the capture (R4) and counts a register once (R5);
 *  - the table fills to RB_DRE_TABLE (1024 since 3dre-b) and the next register
 *    is counted `full` without writing past the table (R6); the state is
 *    guarded by a canary after it;
 *  - 3dre-b: the first regression of each register is recorded in order, up to
 *    RB_DRE_RGN, packed reg-low / idx-high (R14-R18); the hash covers the table
 *    (R19); the probe gate, the sighting, the context and the argument (P1-P11);
 *  - the context ring wraps and the capture takes the last six ops, oldest
 *    first (R7, R9);
 *  - the formatter refuses rather than truncates (R11, R12) and prints 0 as "0"
 *    (R13).
 *
 * The register table is 128 slots and the probe is over every slot, so the
 * full-table case builds 128 registers that ALL hash to slot 0: the last one
 * can only be placed by a probe that visits all 128 slots (R6), which makes the
 * break deterministic rather than dependent on where the hash happens to land.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dalregress.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dalregress: %s\n", what); fails++; }
}

/* The state, followed by a canary. A write past the state (an overrun of the
 * ring, R7) lands in the canary and the check after the case catches it. */
typedef struct {
    rb_dre_state_t st;
    uint32_t       canary[4];
} guarded_t;

#define CANARY 0xc0ffee55u

static void g_init(guarded_t *g) {
    rb_dre_init(&g->st);
    for (int i = 0; i < 4; i++)
        g->canary[i] = CANARY;
}
static int g_canary_ok(const guarded_t *g) {
    for (int i = 0; i < 4; i++)
        if (g->canary[i] != CANARY)
            return 0;
    return 1;
}

static int rd(rb_dre_state_t *st, uint32_t reg, uint32_t val) {
    return rb_dre_note_read(st, reg, val);
}

int dalregress_tests(void);

/* ---- case 1: valid -> DEAD flagged once, with the exact capture ---------- */
static void case_first_regression(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;

    /* reads 1..7: seven registers, all valid. */
    static const uint32_t r7[7] = {0x100, 0x200, 0x300, 0x400, 0x500, 0x600, 0x700};
    static const uint32_t v7[7] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77};
    for (int i = 0; i < 7; i++)
        ck(rd(st, r7[i], v7[i]) == 0, "valid reads never return a capture");

    /* read 8: reg 0x100 DEAD over its valid 0x11. The first regression. */
    ck(rd(st, 0x100, RB_DRE_DEAD) == 1, "first regression returns 1");
    ck(st->cap.captured == 1u, "first regression is captured");
    ck(st->cap.idx == 8u, "capture idx is the 1-based read index (8)");
    ck(st->cap.reg == 0x100u, "capture reg is the regressed register");
    ck(st->cap.prev == 0x11u, "capture prev is the last valid value (0x11)");
    ck(st->cap.ctx_n == RB_DRE_CTX, "six ops of context when seven precede");
    for (unsigned j = 0; j < RB_DRE_CTX; j++) {
        /* the last six of reads 1..7, oldest first: reads 2..7. */
        ck(st->cap.ctx[j].reg == r7[j + 1], "context reg, oldest first");
        ck(st->cap.ctx[j].val == v7[j + 1], "context val, oldest first");
    }
    ck(!(st->cap.ctx[RB_DRE_CTX - 1].reg == 0x100u),
       "context excludes the regression op itself (R8)");

    /* read 9: the same register DEAD again. Counted, not captured. */
    ck(rd(st, 0x100, RB_DRE_DEAD) == 0, "second regression returns 0");
    ck(st->cap.idx == 8u, "second regression does not move the capture (R4)");
    ck(st->cap.prev == 0x11u, "second regression does not overwrite prev (R4)");

    ck(st->reads == 9u, "reads counts all nine ops (R1)");
    ck(st->regressions == 2u, "two regressions counted");
    ck(st->regregs == 1u, "one distinct regressed register (R5)");
    ck(st->always == 0u, "a regression is not counted as always-DEAD (R10)");
    ck(st->full == 0u, "nothing dropped");
    ck(g_canary_ok(&g), "canary intact");
}

/* ---- case 2: DEAD from the first read is always, not a regression -------- */
static void case_always_dead(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;
    for (int i = 0; i < 5; i++)
        ck(rd(st, 0x900, RB_DRE_DEAD) == 0, "always-DEAD never captures");
    ck(st->always == 5u, "five DEAD reads on a never-valid register: always 5 (R2)");
    ck(st->regressions == 0u, "always-DEAD is not a regression (R2)");
    ck(st->regregs == 0u, "no regressed register");
    ck(st->cap.captured == 0u, "no capture");
    ck(g_canary_ok(&g), "canary intact");
}

/* ---- case 3: valid-valid is not a regression; last_valid tracks ---------- */
static void case_valid_valid(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;
    ck(rd(st, 0xa00, 1u) == 0, "valid 1");
    ck(rd(st, 0xa00, 2u) == 0, "valid 2");
    ck(rd(st, 0xa00, 3u) == 0, "valid 3");
    ck(st->regressions == 0u, "valid-valid is not a regression");
    ck(st->always == 0u, "valid reads are not always-DEAD");
    /* last_valid must be the LAST valid value: prev on the first DEAD. */
    ck(rd(st, 0xa00, RB_DRE_DEAD) == 1, "DEAD after valid captures");
    ck(st->cap.prev == 3u, "prev is the last valid value, not the first (R3)");
    ck(st->cap.idx == 4u, "capture at read 4");
    ck(st->cap.ctx_n == 3u, "three ops precede (R9)");
    ck(g_canary_ok(&g), "canary intact");
}

/* ---- case 4: a second register regresses; regregs counts it ------------- */
static void case_second_register(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;
    ck(rd(st, 0xb00, 0x5u) == 0, "valid 0xb00");
    ck(rd(st, 0xc00, 0x6u) == 0, "valid 0xc00");
    ck(rd(st, 0xb00, RB_DRE_DEAD) == 1, "first regression is 0xb00");
    ck(rd(st, 0xc00, RB_DRE_DEAD) == 0, "second register is not captured (R4)");
    ck(st->cap.reg == 0xb00u, "capture still holds the first register");
    ck(st->regregs == 2u, "two distinct regressed registers (R5)");
    ck(st->regressions == 2u, "two regressions");
    ck(g_canary_ok(&g), "canary intact");
}

/* ---- case 5: 128 registers that all hash to slot 0 fill the table -------- */
static void case_table_full(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;

    /* Collect registers whose hash is 0. A 1-in-128 chance each, so the scan
     * terminates quickly; the bound is a guard against a hash change. */
    static uint32_t zreg[RB_DRE_TABLE + 1];
    unsigned nz = 0;
    for (uint32_t r = 0x10000u; r < 0x10000u + (1u << 22) && nz < RB_DRE_TABLE + 1u; r++) {
        if (rb_dre_hash(r) == 0u)
            zreg[nz++] = r;
    }
    ck(nz == RB_DRE_TABLE + 1u, "found TABLE+1 registers hashing to slot 0");
    if (nz < RB_DRE_TABLE + 1u)
        return;

    for (unsigned i = 0; i < RB_DRE_TABLE; i++)
        ck(rd(st, zreg[i], 0x1u) == 0, "valid read inserts a slot");
    ck(st->used == RB_DRE_TABLE, "TABLE registers occupy all TABLE slots (R6)");
    ck(st->full == 0u, "no read dropped while a slot was free");

    /* the 129th: the table is full, so the read is dropped and counted. */
    ck(rd(st, zreg[RB_DRE_TABLE], 0x2u) == 0, "TABLE+1th register is not captured");
    ck(st->full == 1u, "TABLE+1th register counted in full");
    ck(st->used == RB_DRE_TABLE, "the table does not grow past TABLE");

    /* a register already in the table still works when the table is full. */
    ck(rd(st, zreg[0], RB_DRE_DEAD) == 1, "resident register still regresses when full");
    ck(st->cap.reg == zreg[0], "capture is the resident register");
    ck(g_canary_ok(&g), "canary intact after full table (R6, no overrun)");
}

/* ---- case 6: the ring wraps; the capture is the last six, oldest first --- */
static void case_ring_wrap(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;
    ck(rd(st, 0x3000u, 0x5au) == 0, "the register that will regress");
    for (unsigned i = 0; i < 19u; i++)
        ck(rd(st, 0x3100u + i, 0x100u + i) == 0, "filler valid read");
    ck(rd(st, 0x3000u, RB_DRE_DEAD) == 1, "regression after 19 fillers");
    ck(st->cap.idx == 21u, "idx is 21 (1 + 19 + 1)");
    ck(st->cap.prev == 0x5au, "prev 0x5a");
    ck(st->cap.ctx_n == RB_DRE_CTX, "six ops of context");
    for (unsigned j = 0; j < RB_DRE_CTX; j++) {
        ck(st->cap.ctx[j].reg == 0x3100u + 13u + j, "ring wrap: context reg is fillers 13..18");
        ck(st->cap.ctx[j].val == 0x100u + 13u + j, "ring wrap: context val is fillers 13..18");
    }
    ck(st->ring_head < RB_DRE_RING, "ring index stays inside the ring (R7)");
    ck(st->ring_n == RB_DRE_RING, "ring saturates at its size");
    ck(g_canary_ok(&g), "ring wrap never writes past the state (R7)");
}

/* ---- case 7: fewer ops than CTX: ctx_n is the number that exist ---------- */
static void case_short_context(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;
    ck(rd(st, 0x2a3cu, 0x7u) == 0, "one valid read");
    ck(rd(st, 0x2a3cu, RB_DRE_DEAD) == 1, "regression at read 2");
    ck(st->cap.ctx_n == 1u, "one op precedes, so ctx_n is 1 (R9)");
    ck(st->cap.ctx[0].reg == 0x2a3cu && st->cap.ctx[0].val == 0x7u, "that op is the valid read");
    ck(g_canary_ok(&g), "canary intact");
}

/* ---- case 8: the formatter ------------------------------------------------ */
static void case_formatter(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;
    char buf[64];

    /* one op, value 0: "r2a3c=0" (R13: zero prints as 0). */
    rd(st, 0x2a3cu, 0u);
    rd(st, 0x2a3cu, RB_DRE_DEAD);
    memset(buf, 'Z', sizeof(buf));
    ck(rb_dre_format_ctx(&st->cap, 0, 1, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_OK, "one op formats");
    ck(strcmp(buf, "r2a3c=0") == 0, "zero prints as \"0\" (R13)");

    /* six ops of 4-digit reg and 8-digit val: 6*14 + 5 = 89 chars, too long. */
    rb_dre_capture_t c;
    memset(&c, 0, sizeof(c));
    c.ctx_n = RB_DRE_CTX;
    for (unsigned j = 0; j < RB_DRE_CTX; j++) {
        c.ctx[j].reg = 0x2a3cu;
        c.ctx[j].val = 0xffffffffu;
    }
    memset(buf, 'Z', sizeof(buf));
    ck(rb_dre_format_ctx(&c, 0, 6, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_OVERFLOW,
       "six 14-char ops do not fit in 62 chars: OVERFLOW (R11)");
    ck(buf[0] == '\0', "refused format publishes an empty string, not a truncation");

    /* three of them: 3*14 + 2 = 44 chars, fits. */
    memset(buf, 'Z', sizeof(buf));
    ck(rb_dre_format_ctx(&c, 0, 3, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_OK, "three ops fit");
    ck(strcmp(buf, "r2a3c=ffffffff r2a3c=ffffffff r2a3c=ffffffff") == 0,
       "three ops, separated by one space");
    ck(strlen(buf) == 44u, "three ops are 44 chars");

    /* exact boundary: "r2a3c=0 r2a3c=0" is 15 chars. */
    c.ctx_n = 2;
    c.ctx[0].val = 0u;
    c.ctx[1].val = 0u;
    memset(buf, 'Z', sizeof(buf));
    ck(rb_dre_format_ctx(&c, 0, 2, buf, 15) == RB_DRE_FMT_OVERFLOW,
       "15 chars into outlen 15 (needs 16 with NUL): OVERFLOW (R11)");
    ck(buf[0] == '\0', "boundary refusal publishes empty");
    /* the bytes past outlen were never touched (R11 writes past the bound). */
    {
        int untouched = 1;
        for (unsigned i = 15; i < sizeof(buf); i++)
            if (buf[i] != 'Z') untouched = 0;
        ck(untouched, "refused format writes nothing past outlen (R11)");
    }
    memset(buf, 'Z', sizeof(buf));
    ck(rb_dre_format_ctx(&c, 0, 2, buf, 16) == RB_DRE_FMT_OK, "15 chars into outlen 16: OK");
    ck(strcmp(buf, "r2a3c=0 r2a3c=0") == 0, "exact-fit string");

    /* a range beyond ctx_n is refused, never stale (R12). */
    memset(buf, 'Z', sizeof(buf));
    ck(rb_dre_format_ctx(&c, 0, 3, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_RANGE,
       "three ops from a two-op capture: RANGE (R12)");
    ck(buf[0] == '\0', "range refusal publishes empty");
    ck(rb_dre_format_ctx(&c, 1, 2, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_RANGE,
       "first+count past ctx_n: RANGE (R12)");
    ck(rb_dre_format_ctx(0, 0, 0, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_NULL,
       "NULL capture refused");

    ck(g_canary_ok(&g), "canary intact");
}

/* ---- 3dre-b: the order of deaths, one record per register (R14-R16, R18) -- */
static void case_regress_order(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *st = &g.st;

    ck(rd(st, 0x100u, 0x1u) == 0, "order: valid 0x100 (read 1)");
    ck(rd(st, 0x100u, RB_DRE_DEAD) == 1, "order: 0x100 regresses (read 2)");
    ck(st->rg_n == 1u, "one distinct regression, one record");
    ck(st->rg[0].idx == 2u, "record idx is the 1-based read index (R14)");
    ck(st->rg[0].reg == 0x100u, "record reg is the regressed register");
    ck(st->rg[0].prev == 0x1u, "record prev is the last valid value (R18)");
    ck(rd(st, 0x100u, RB_DRE_DEAD) == 0, "a repeat DEAD is not a new capture (read 3)");
    ck(st->rg_n == 1u, "a repeat DEAD on a dead register adds no record (R15)");

    ck(rd(st, 0x200u, 0x2u) == 0, "valid 0x200 (read 4)");
    ck(rd(st, 0x200u, RB_DRE_DEAD) == 0, "0x200 regresses (read 5)");
    ck(st->rg_n == 2u, "second distinct register is the second record");
    ck(st->rg[1].idx == 5u && st->rg[1].reg == 0x200u && st->rg[1].prev == 0x2u,
       "second record is idx 5, reg 0x200, prev 0x2: order kept (R14, R18)");

    /* Fourteen more distinct registers reach RB_DRE_RGN. */
    for (uint32_t i = 0; i < 14u; i++) {
        rd(st, 0x300u + i, 0x1000u + i);
        rd(st, 0x300u + i, RB_DRE_DEAD);
    }
    ck(st->rg_n == RB_DRE_RGN, "16 distinct regressions fill the record array (R16)");
    ck(st->rg[RB_DRE_RGN - 1u].reg == 0x300u + 13u, "the 16th record is the 16th register, in order");
    ck(st->rg[RB_DRE_RGN - 1u].prev == 0x1000u + 13u, "the 16th record's prev");

    /* A 17th distinct register is counted, not recorded and not written past. */
    rd(st, 0x900u, 0x7u);
    rd(st, 0x900u, RB_DRE_DEAD);
    ck(st->rg_n == RB_DRE_RGN, "a 17th register does not grow the array (R16)");
    ck(st->regregs == 17u, "regregs still counts the 17th distinct register (R5)");
    ck(st->rg[RB_DRE_RGN - 1u].reg == 0x300u + 13u, "the 16th record is not overwritten");
    ck(g_canary_ok(&g), "canary intact after 17 distinct regressions (R16)");
}

/* ---- 3dre-b: the record as one diag value (R17) ---------------------------- */
static void case_regress_pack(void) {
    rb_dre_rec_t r = { 1u, 0x100u, 0u };
    ck(rb_dre_pack(&r) == 0x100000100ull, "pack: idx in the high 32, reg in the low 32 (R17)");
    r.idx = 0x12345678ull;
    r.reg = 0xdeadbeefu;
    ck(rb_dre_pack(&r) == 0x12345678deadbeefull, "pack: full 32-bit idx and reg (R17)");
    r.idx = 0u;
    ck(rb_dre_pack(&r) == RB_DRE_RG_REFUSED, "idx 0 is refused, not packed (R17)");
    r.idx = 0x100000000ull;
    ck(rb_dre_pack(&r) == RB_DRE_RG_REFUSED, "a wide idx is refused, never truncated (R17)");
    ck(rb_dre_pack(0) == RB_DRE_RG_REFUSED, "a NULL record is refused");
    r.idx = 1u;
    r.reg = 0u;
    ck(rb_dre_pack(&r) != 0u, "a real record never packs to 0, which is the seeded none");
}

/* ---- 3dre-b: the table is 1024 slots and the hash reaches all of them (R19) */
static void case_table_1024(void) {
    ck(RB_DRE_TABLE == 1024u, "the register table is 1024 slots (3dre-b)");
    ck(RB_DRE_TABLE == (1u << (32u - RB_DRE_HASH_SHIFT)),
       "the hash shift matches the table size (R19)");
    uint32_t hi = 0u;
    int inside = 1;
    for (uint32_t i = 0; i < 65536u; i++) {
        const uint32_t h = rb_dre_hash(i * 0x01010101u);
        if (h >= RB_DRE_TABLE)
            inside = 0;
        if (h > hi)
            hi = h;
    }
    ck(inside, "every hash lands inside the table (R19)");
    ck(hi >= RB_DRE_TABLE - 64u, "the hash reaches the top of the table (R19)");
}

/* ---- 3dre-b: when a probe runs, and re-entrancy (P1-P3, P8, P10) ---------- */
static void case_probe_gate(void) {
    rb_dpr_state_t p;
    memset(&p, 0, sizeof(p));
    ck(rb_dpr_begin(&p, 0u, 1) == RB_DPR_SKIP, "read 0 is never a probe");
    ck(rb_dpr_begin(&p, 3u, 1) == RB_DPR_SKIP, "reads 1-3 are not probes (P1)");
    ck(rb_dpr_begin(&p, 4u, 1) == RB_DPR_GO, "read 4 is the first probe (P1)");
    ck(p.n == 1u, "one probe started");
    rb_dpr_end(&p);
    ck(p.inprobe == 0u, "end clears the flag (P10)");
    ck(rb_dpr_begin(&p, 7u, 1) == RB_DPR_SKIP, "read 7 is not a probe (P1)");
    ck(rb_dpr_begin(&p, 8u, 1) == RB_DPR_GO, "read 8 is a probe (P1)");
    rb_dpr_end(&p);

    /* re-entrancy: a call arrives while a probe is in flight. */
    ck(rb_dpr_begin(&p, 12u, 1) == RB_DPR_GO, "read 12 starts a probe");
    ck(rb_dpr_begin(&p, 16u, 1) == RB_DPR_REENT, "a re-entrant probe is refused (P2)");
    ck(p.n == 3u, "a refused re-entrant probe is NOT counted as a probe (P3)");
    ck(p.reent == 1u, "the refusal is counted on its own counter");
    rb_dpr_end(&p);
    ck(rb_dpr_begin(&p, 20u, 1) == RB_DPR_GO, "after the end the next probe runs (P10)");
    rb_dpr_end(&p);
    ck(p.n == 4u, "four probes ran in total");

    /* P8: a bad self is refused before anything is counted as a probe. */
    ck(rb_dpr_begin(&p, 24u, 0) == RB_DPR_NOSELF, "a bad self is refused (P8)");
    ck(p.n == 4u && p.inprobe == 0u, "a refused self is not a probe and leaves no flag");
    ck(p.selfbad == 1u, "the refused self is counted");
    ck(rb_dpr_begin(&p, 25u, 0) == RB_DPR_SKIP, "a non-probe read with a bad self is SKIP");
    ck(p.selfbad == 1u, "a non-probe read is not counted as selfbad");

    ck(!rb_dpr_self_ok(0u), "self 0 is refused (P8)");
    ck(!rb_dpr_self_ok(0xffffff7f80000000ull), "the kext symbol floor is not an object (rule 19)");
    ck(rb_dpr_self_ok(RB_DRE_KFLOOR), "the kalloc floor itself is accepted");
    ck(!rb_dpr_self_ok(~0ull), "a self that wraps is refused (P8)");

    /* The publish cadence: the first probe, every 64th, and every sighting. */
    rb_dpr_state_t pd;
    memset(&pd, 0, sizeof(pd));
    pd.n = 1u;
    ck(rb_dpr_publish_due(&pd, 0) == 1, "the first probe publishes");
    pd.n = 5u;
    ck(rb_dpr_publish_due(&pd, 0) == 0, "an ordinary probe does not publish");
    ck(rb_dpr_publish_due(&pd, 1) == 1, "a sighting always publishes");
    pd.n = 64u;
    ck(rb_dpr_publish_due(&pd, 0) == 1, "every 64th probe publishes");
}

/* ---- 3dre-b: no valid probe means no sighting (P4) ------------------------ */
static void case_probe_never_valid(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *d = &g.st;
    rb_dre_ring_push(d, 0x1b41u, RB_DRE_DEAD);
    rb_dpr_state_t p;
    memset(&p, 0, sizeof(p));
    for (uint64_t i = 1; i <= 5u; i++)
        ck(rb_dpr_note(&p, d, i * 4u, RB_DRE_DEAD, RB_DPR_BY_HOOK) == 0,
           "a DEAD probe with no valid probe before it is not a sighting (P4)");
    ck(p.dead_n == 5u, "five DEAD probes are counted");
    ck(p.valid_seen == 0u, "valid_seen stays 0: never probed valid (rule 14)");
    ck(p.first_dead_idx == 0u && p.first_dead_by == 0u, "no sighting is recorded");
    ck(p.last_ok_idx == 0u, "no valid probe, so no last_ok_idx");
    ck(p.ctx_n == 0u, "no context is captured");
    ck(g_canary_ok(&g), "canary intact");
}

/* ---- 3dre-b: the first DEAD after a VALID probe (P4-P7, P11) -------------- */
static void case_probe_first_dead(void) {
    guarded_t g; g_init(&g);
    rb_dre_state_t *d = &g.st;
    for (uint32_t i = 0; i < 10u; i++)
        rb_dre_ring_push(d, 0x1000u + i, i);        /* ring keeps the last 8 */
    rb_dpr_state_t p;
    memset(&p, 0, sizeof(p));

    ck(rb_dpr_note(&p, d, 4u, 0x00011201u, RB_DPR_BY_HOOK) == 0, "a valid probe is not a sighting");
    ck(p.valid_seen == 1u && p.last_ok_idx == 4u, "valid probe recorded (P6)");
    ck(rb_dpr_note(&p, d, 8u, 0x00011201u, RB_DPR_BY_HOOK) == 0, "a second valid probe");
    ck(p.last_ok_idx == 8u, "last_ok_idx moves to the latest valid probe (P6)");
    ck(rb_dpr_note(&p, d, 12u, RB_DRE_DEAD, RB_DPR_BY_HOOK) == 1,
       "the first DEAD after a valid probe is the sighting (P4)");
    ck(p.first_dead_idx == 12u, "sighting read index is 12 (P5)");
    ck(p.first_dead_by == RB_DPR_BY_HOOK, "the sighting records the hook path (P11)");
    ck(p.dead_n == 1u, "one DEAD probe so far");
    ck(p.ctx_n == RB_DPR_CTX, "eight ops of context from a full ring (P7)");
    ck(p.ctx[0].reg == 0x1002u && p.ctx[0].val == 2u, "context is oldest first (P7)");
    ck(p.ctx[7].reg == 0x1009u && p.ctx[7].val == 9u, "context is newest last (P7)");
    ck(rb_dpr_note(&p, d, 16u, RB_DRE_DEAD, RB_DPR_BY_HOOK) == 0, "a second DEAD is not a sighting");
    ck(p.first_dead_idx == 12u, "a second DEAD does not overwrite the sighting (P5)");
    ck(p.last_ok_idx == 8u, "a DEAD does not move last_ok_idx (P6)");
    ck(p.dead_n == 2u, "two DEAD probes");
    ck(p.last_ok_val == 0x00011201u, "last_ok_val is the last VALID probe's value, not the DEAD one (P6)");

    /* P11: the path is what the caller passed, not a constant. */
    rb_dpr_state_t q;
    memset(&q, 0, sizeof(q));
    rb_dpr_note(&q, d, 4u, 0x1u, RB_DPR_BY_PERIODIC);
    ck(rb_dpr_note(&q, d, 8u, RB_DRE_DEAD, RB_DPR_BY_PERIODIC) == 1, "sighting from the second path");
    ck(q.first_dead_by == RB_DPR_BY_PERIODIC, "first_dead_by records the periodic path (P11)");

    /* P7: a ring shorter than eight gives a shorter context. */
    static rb_dre_state_t shortring;
    rb_dre_init(&shortring);
    for (uint32_t i = 0; i < 3u; i++)
        rb_dre_ring_push(&shortring, 0x2000u + i, i);
    rb_dpr_state_t s;
    memset(&s, 0, sizeof(s));
    rb_dpr_note(&s, &shortring, 4u, 0x1u, RB_DPR_BY_HOOK);
    rb_dpr_note(&s, &shortring, 8u, RB_DRE_DEAD, RB_DPR_BY_HOOK);
    ck(s.ctx_n == 3u, "a three-op ring gives a three-op context (P7)");
    ck(s.ctx[0].reg == 0x2000u, "the three ops are oldest first (P7)");
    ck(g_canary_ok(&g), "canary intact");
}

/* ---- 3dre-b: the probe argument (P9) and its formatting ------------------- */
static void case_probe_arg(void) {
    uint32_t a = 0xdeadu;
    ck(rb_dpr_arg(RB_DPR_UNITS_DWORD, RB_DPR_OTG0_DW, &a) == RB_DPR_ARG_OK && a == 0x5001u,
       "dword units pass the offset (P9)");
    ck(rb_dpr_arg(RB_DPR_UNITS_BYTE, RB_DPR_OTG0_DW, &a) == RB_DPR_ARG_OK && a == 0x14004u,
       "byte units pass the offset shifted by 2 (P9)");
    ck(rb_dpr_arg(0u, RB_DPR_OTG0_DW, &a) == RB_DPR_ARG_UNITS && a == 0u,
       "unknown units are refused with arg 0 (rule 14)");
    ck(rb_dpr_arg(RB_DPR_UNITS_BYTE, 0x40000000u, &a) == RB_DPR_ARG_WIDE && a == 0u,
       "a byte offset that would overflow is refused");
    ck(rb_dpr_arg(RB_DPR_UNITS_BYTE, 0x3fffffffu, &a) == RB_DPR_ARG_OK && a == 0xfffffffcu,
       "the largest byte offset still fits");
}

static void case_probe_format(void) {
    static rb_dre_state_t d;
    rb_dre_init(&d);
    for (uint32_t i = 0; i < 8u; i++)
        rb_dre_ring_push(&d, 0x1b41u, 0x00011201u);
    rb_dpr_state_t p;
    memset(&p, 0, sizeof(p));
    rb_dpr_note(&p, &d, 4u, 0x00011201u, RB_DPR_BY_HOOK);
    rb_dpr_note(&p, &d, 8u, RB_DRE_DEAD, RB_DPR_BY_HOOK);

    char buf[RB_DRE_BUFSZ];
    memset(buf, 'Z', sizeof(buf));
    ck(rb_dpr_format_part(&p, 0u, 3u, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_OK, "three ops format");
    ck(strcmp(buf, "r1b41=11201 r1b41=11201 r1b41=11201") == 0,
       "three ops in the dre compact form, value 0x00011201 printed as 11201");
    ck(rb_dpr_format_part(&p, 6u, 2u, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_OK, "ops 6-7 format");
    ck(rb_dpr_format_part(&p, 7u, 2u, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_RANGE,
       "a range past ctx_n is refused, never stale");
    ck(buf[0] == '\0', "a refused range publishes empty");

    /* Worst width: three ops of 8-digit reg and value must fit, 3*18+2 = 56. */
    static rb_dre_state_t w;
    rb_dre_init(&w);
    for (uint32_t i = 0; i < 8u; i++)
        rb_dre_ring_push(&w, 0xffffffffu, 0xffffffffu);
    rb_dpr_state_t q;
    memset(&q, 0, sizeof(q));
    rb_dpr_note(&q, &w, 4u, 0x1u, RB_DPR_BY_HOOK);
    rb_dpr_note(&q, &w, 8u, RB_DRE_DEAD, RB_DPR_BY_HOOK);
    ck(rb_dpr_format_part(&q, 0u, 3u, buf, RB_DRE_BUFSZ) == RB_DRE_FMT_OK,
       "three worst-width ops fit the 63-byte value");
    ck(strlen(buf) == 56u, "worst-width three ops are 56 characters");
}

int dalregress_tests(void) {
    fails = 0;
    case_first_regression();
    case_always_dead();
    case_valid_valid();
    case_second_register();
    case_table_full();
    case_ring_wrap();
    case_short_context();
    case_formatter();
    case_regress_order();
    case_regress_pack();
    case_table_1024();
    case_probe_gate();
    case_probe_never_valid();
    case_probe_first_dead();
    case_probe_arg();
    case_probe_format();
    if (fails == 0)
        printf("dalregress: ok\n");
    return fails;
}
