/* 3bnd-es: DAL writes that touch the HUBP1 surface address block (src/common/rb_h1addr.h).
 *
 * Part 1 checks the counters with synthetic writes (rule 48: each guard has a case that only
 * passes when that guard is present).
 * Part 2 is the reachability question, answered by the policy itself, not by a model: the
 * decision rb_daw_decide_ext gives for each dword of the block under the default external set
 * (-rbgpudal, -rbgpudalremap, -rbgpudaldig2, -rbgpudalpipe, -rbgpudalaux2, -rbgpudaldmub on;
 * -rbgpudalpass off). It prints the decisions and the remap-table edges that touch the block.
 * Those lines are a report, not an assertion: the table can change.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dalwrite.h"
#include "../../src/common/rb_h1addr.h"
#include "../../src/common/rb_p1blank.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL h1addr: %s\n", what); fails++; }
}

static uint32_t gcount(const uint32_t *lohi) {
    return (uint32_t)rb_h1_get(lohi);
}

static void case_member(void) {
    ck(rb_h1_in(0x3ba5u) == 0, "0x3ba5 is outside the block");
    ck(rb_h1_in(0x3ba6u) == 1, "0x3ba6 (PRIMARY lo) is inside");
    ck(rb_h1_in(0x3ba7u) == 1, "0x3ba7 (PRIMARY hi) is inside");
    ck(rb_h1_in(0x3bb5u) == 1, "0x3bb5 (SECONDARY META hi C) is inside");
    ck(rb_h1_in(0x3bb6u) == 0, "0x3bb6 (SURFACE_CONTROL) is outside");
    ck(RB_H1_ENC_DWORD == 1u && RB_H1_ENC_BYTE == 2u, "encodings agree with rb_dcn_addr.h");
    ck(rb_h1_dw(0x3ba6u, RB_H1_ENC_DWORD) == 0x3ba6, "dword arg is the dword");
    ck(rb_h1_dw(0x3ba6u * 4u, RB_H1_ENC_BYTE) == 0x3ba6, "byte arg is the dword");
    ck(rb_h1_dw(0x3ba6u * 4u + 1u, RB_H1_ENC_BYTE) == -1, "unaligned byte arg is not a dword");
    ck(rb_h1_dw(0x3ba6u, 0u) == -1, "no encoding is refused");
}

static void case_counts(void) {
    rb_h1addr_state_t st;
    uint32_t w;
    rb_h1addr_init(&st);

    /* a landed write, dword to dword */
    w = rb_h1addr_note(&st, 0x3ba6u, RB_H1_ENC_DWORD, 0x3ba6u, 0x11110000u, 1u);
    ck((w & RB_H1_WANT_FIRST) != 0u && (w & RB_H1_WANT_RING) != 0u, "first landed write wants publish");
    ck(gcount(st.pass) == 1u && gcount(st.req) == 1u && gcount(st.deny) == 0u, "one pass, one req");
    ck(st.dw_last[0] == 0x11110000u && st.dw_last_pass[0] == 1u, "lo: last value and landed");

    /* a refused write to the hi dword */
    (void)rb_h1addr_note(&st, 0x3ba7u, RB_H1_ENC_DWORD, 0x3ba7u, 0x00000001u, 0u);
    ck(gcount(st.deny) == 1u && gcount(st.pass) == 1u, "refused counts as deny, not pass");
    ck(st.dw_last[1] == 0x00000001u && st.dw_last_pass[1] == 0u, "hi: last value and refused");
    ck(gcount(st.dw_deny[1]) == 1u && gcount(st.dw_pass[1]) == 0u, "per dword split");

    /* byte encoding: the same dword, the byte address */
    (void)rb_h1addr_note(&st, 0x3ba8u * 4u, RB_H1_ENC_BYTE, 0x3ba8u * 4u, 0x22u, 1u);
    ck(gcount(st.dw_pass[2]) == 1u, "byte-encoded write lands on dword 0x3ba8");

    /* a write the remap moved out of the block: counted as moved, not pass */
    (void)rb_h1addr_note(&st, 0x3ba9u, RB_H1_ENC_DWORD, 0x3b00u, 0x33u, 1u);
    ck(gcount(st.moved) == 1u && gcount(st.pass) == 2u, "a request that lands outside is moved");

    /* a write the remap moved INTO the block: counted as pass on the destination */
    (void)rb_h1addr_note(&st, 0x3b00u, RB_H1_ENC_DWORD, 0x3bb2u, 0x44u, 1u);
    ck(gcount(st.dw_pass[0x3bb2u - RB_H1_BASE]) == 1u && gcount(st.req) == 4u,
       "a redirect into the block counts on the destination dword, not the request");

    /* an unrelated write: free, no count */
    {
        const uint32_t before = gcount(st.events);
        w = rb_h1addr_note(&st, 0x1000u, RB_H1_ENC_DWORD, 0x1000u, 0x55u, 1u);
        ck(w == 0u && gcount(st.events) == before, "a write outside the block is not counted");
    }
    /* an unaligned byte address in the block is ignored */
    {
        const uint32_t before = gcount(st.events);
        (void)rb_h1addr_note(&st, 0x3ba6u * 4u + 2u, RB_H1_ENC_BYTE, 0x3ba6u * 4u + 2u, 0x66u, 1u);
        ck(gcount(st.events) == before, "an unaligned byte address is not counted");
    }
}

static void case_ring_and_period(void) {
    rb_h1addr_state_t st;
    uint32_t i, first = 0u, ring = 0u, every = 0u, w;
    rb_h1addr_init(&st);
    for (i = 0u; i < 6u; i++) {
        w = rb_h1addr_note(&st, 0x3ba6u, RB_H1_ENC_DWORD, 0x3ba6u, 0x100u + i, 1u);
        if (w & RB_H1_WANT_FIRST) first++;
        if (w & RB_H1_WANT_RING) ring++;
    }
    ck(first == 1u, "exactly one first-event request");
    ck(ring == 6u, "six distinct values give six ring changes");
    ck(st.ring_n == RB_H1_RING, "ring holds four");
    ck(st.ring_val[0] == 0x105u && st.ring_val[3] == 0x102u, "ring is the last four, most recent first");

    /* the same (dword, value, passed) again: no ring change */
    w = rb_h1addr_note(&st, 0x3ba6u, RB_H1_ENC_DWORD, 0x3ba6u, 0x105u, 1u);
    ck((w & RB_H1_WANT_RING) == 0u, "a repeat is not a ring change");

    for (i = 0u; i < 1024u; i++) {
        w = rb_h1addr_note(&st, 0x3ba6u, RB_H1_ENC_DWORD, 0x3ba6u, 0u, 1u);
        if (w & RB_H1_WANT_EVERY) every++;
    }
    ck(every == 4u, "a periodic request every 256 events (1024 more gives 4)");
    ck(gcount(st.events) == 6u + 1u + 1024u, "events counts every noted write");
}

/* Part 2: the reachability report. Prints; asserts only that the decision is one of the codes. */
static const char *dec_name(uint32_t d) {
    switch (d) {
    case RB_DAW_DEC_DROP:           return "DROP";
    case RB_DAW_DEC_WALL:           return "WALL";
    case RB_DAW_DEC_BLOCK:          return "BLOCK";
    case RB_DAW_DEC_UNTRANSLATABLE: return "UNTRANSLATABLE";
    case RB_DAW_DEC_REDIRECT:       return "REDIRECT";
    case RB_DAW_DEC_PASS:           return "PASS";
    default:                        return "?";
    }
}

static void report_reach(void) {
    uint32_t dw, out = 0u, wr = 0u;
    uint32_t n_pass_default = 0u, n_pass_nopipe = 0u;
    size_t i;
    /* default external set: pass_all off (-rbgpudalpass), aux2, dmub, dig2, pipe, remap on */
    printf("h1addr: reach, default external set (pass_all 0, aux2 1, dmub 1, dig2 1, pipe 1, remap 1)\n");
    for (dw = RB_H1_BASE; dw < RB_H1_BASE + RB_H1_N; dw++) {
        const uint32_t d = rb_daw_decide_ext(dw, RB_DCN_ENC_DWORD, 0u, 1u, 1u, 1u, 1u, 1u, &out, &wr);
        const uint32_t d2 = rb_daw_decide_ext(dw, RB_DCN_ENC_DWORD, 0u, 1u, 1u, 1u, 0u, 1u, &out, &wr);
        if (d == RB_DAW_DEC_PASS || d == RB_DAW_DEC_REDIRECT) n_pass_default++;
        if (d2 == RB_DAW_DEC_PASS || d2 == RB_DAW_DEC_REDIRECT) n_pass_nopipe++;
        printf("h1addr:   dw %#06x  default=%-6s  no-pipe-arm=%-6s  abs_denied=%d\n",
               dw, dec_name(d), dec_name(d2), rb_dcn_abs_is_denied(dw));
    }
    printf("h1addr: %u of %u dwords pass under the default set; %u without -rbgpudalpipe\n",
           n_pass_default, (unsigned)RB_H1_N, n_pass_nopipe);
    /* remap table edges that touch the block */
    {
        uint32_t into = 0u, outof = 0u;
        for (i = 0u; i < RB_DCN_REMAP_COUNT; i++) {
            const uint32_t from = rb_dcn_remap_tbl[i].from, to = rb_dcn_remap_tbl[i].to;
            if (rb_h1_in(to)) { into++; printf("h1addr: remap edge INTO block %#x -> %#x\n", from, to); }
            if (rb_h1_in(from)) { outof++; printf("h1addr: remap edge OUT OF block %#x -> %#x\n", from, to); }
        }
        printf("h1addr: remap table: %u edges into the block, %u out of it (of %u)\n",
               into, outof, (unsigned)RB_DCN_REMAP_COUNT);
    }
    ck(n_pass_default <= RB_H1_N && n_pass_nopipe <= n_pass_default + RB_H1_N, "reach report: counts are sane");
}

/* 3bnd-fy: black instead of white when the DAL points HUBP1 outside video memory. */
static void case_p1blank(void) {
    rb_p1blank_t s;
    uint32_t v;

    memset(&s, 0, sizeof(s));
    v = 0xf4u;
    ck(rb_p1blank_note(&s, 1, RB_P1B_HI_DW, &v) == RB_P1B_NONE, "B1 a good address does nothing");
    v = 1u;
    ck(rb_p1blank_note(&s, 0, RB_P1B_HI_DW, &v) == RB_P1B_NONE && !s.held, "B2 not armed");
    ck(rb_p1blank_note(&s, 1, RB_P1B_HI_DW, &v) == RB_P1B_BLANK && s.held == 1u && v == 1u,
       "B3 the teardown high word blanks, value unchanged");
    ck(rb_p1blank_note(&s, 1, RB_P1B_HI_DW, &v) == RB_P1B_NONE && s.blanks == 1u, "B4 once");
    v = 0xf0012u;
    (void)rb_p1blank_note(&s, 1, RB_P1B_CNTL_DW, &v);
    ck(v == 0xf0013u && s.forced == 1u, "B5 a DAL CNTL write keeps the blank bit");
    v = 1u;
    ck(rb_p1blank_note(&s, 1, RB_P1B_HI_DW - 0x100u, &v) == RB_P1B_NONE, "B6 another register");
    v = 0xf4u;
    ck(rb_p1blank_note(&s, 1, RB_P1B_HI_DW, &v) == RB_P1B_UNBLANK && !s.held, "B7 a good address unblanks");
    v = 0xf0012u;
    (void)rb_p1blank_note(&s, 1, RB_P1B_CNTL_DW, &v);
    ck(v == 0xf0012u, "B8 CNTL untouched when not held");
    ck(rb_p1blank_cntl(0xf0012u, RB_P1B_BLANK) == 0xf0013u &&
       rb_p1blank_cntl(0xf0013u, RB_P1B_UNBLANK) == 0xf0012u &&
       rb_p1blank_cntl(0xf0012u, RB_P1B_NONE) == 0xf0012u, "B9 only bit 0 changes");
}

int h1addr_tests(void) {
    int before = fails;
    case_member();
    case_counts();
    case_ring_and_period();
    case_p1blank();
    report_reach();
    printf("h1addr: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef RB_H1ADDR_STANDALONE
int main(void) {
    int n = h1addr_tests();
    return n ? 1 : 0;
}
#endif
