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
 *  - the table fills to 128 and the 129th register is counted `full` without
 *    writing past the table (R6); the state is guarded by a canary after it;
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
    ck(nz == RB_DRE_TABLE + 1u, "found 129 registers hashing to slot 0");
    if (nz < RB_DRE_TABLE + 1u)
        return;

    for (unsigned i = 0; i < RB_DRE_TABLE; i++)
        ck(rd(st, zreg[i], 0x1u) == 0, "valid read inserts a slot");
    ck(st->used == RB_DRE_TABLE, "128 registers occupy all 128 slots (R6)");
    ck(st->full == 0u, "no read dropped while a slot was free");

    /* the 129th: the table is full, so the read is dropped and counted. */
    ck(rd(st, zreg[RB_DRE_TABLE], 0x2u) == 0, "129th register is not captured");
    ck(st->full == 1u, "129th register counted in full");
    ck(st->used == RB_DRE_TABLE, "the table does not grow past 128");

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
    if (fails == 0)
        printf("dalregress: ok\n");
    return fails;
}
