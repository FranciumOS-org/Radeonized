/* 3ext-n: the getConnectorList post-filter, executed on a plain byte buffer.
 *
 * Each case pins what the filter must do to the descriptor buffer and the
 * count, byte for byte. A refusal is checked by comparing the WHOLE buffer
 * against a copy taken before the call (rule 14: a refusal that wrote
 * something is a bug, not a quiet success). The write count is checked
 * against an independent before/after diff, so the count cannot agree with
 * itself by construction.
 *
 * Layout source: build/re/3ext-n-connector-filter.md, sec 1 (fields) and
 * sec 5 (the six ROM entries). The generic entry (index 5) has NO measured
 * field values beyond its objid and its objid-only identity; its UNIPHY is set
 * to -1, which is what the report's writer leaves for it (sec 1 table).
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_clfilter.h"

#define S     RB_CLF_DESC_STRIDE
#define BUFB  RB_CLF_BUF_BYTES

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL clfilter: %s\n", what); fails++; }
}

int clfilter_tests(void);

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void mkdesc(uint8_t *e, uint32_t obj, uint32_t xmit, uint32_t uniphy,
                   uint32_t hpd, uint32_t aux, uint8_t caps) {
    memset(e, 0, S);
    put32(e + 0x00, obj);
    put32(e + 0x08, xmit);
    put32(e + 0x0c, uniphy);
    put32(e + 0x10, hpd);
    put32(e + 0x14, aux);
    e[0x18] = caps;
}

/* The six ROM entries as the writer leaves them (report sec 1 and sec 5). */
static void real_layout(uint8_t *buf) {
    memset(buf, 0, BUFB);
    mkdesc(buf + 0 * S, 0x3114, 0, 0, 0, 1, 0x13); /* eDP, UNIPHY_A */
    mkdesc(buf + 1 * S, 0x3113, 1, 1, 1, 2, 0x13); /* DP,  UNIPHY_B */
    mkdesc(buf + 2 * S, 0x3213, 2, 2, 2, 3, 0x33); /* USB-C DP, UNIPHY_C */
    mkdesc(buf + 3 * S, 0x3313, 3, 3, 3, 4, 0x33); /* DP,  UNIPHY_D */
    mkdesc(buf + 4 * S, 0x3413, 4, 4, 4, 5, 0x33); /* DP,  UNIPHY_E */
    mkdesc(buf + 5 * S, 0x7103, 0xffffffffu, 0xffffffffu, 0xffffffffu, 0, 0x00);
}

static int same(const uint8_t *a, const uint8_t *b, uint32_t n) {
    return memcmp(a, b, n) == 0;
}

/* Bytes that differ between two buffers. Independent of the filter's count. */
static uint32_t diffbytes(const uint8_t *a, const uint8_t *b, uint32_t n) {
    uint32_t i, d = 0u;
    for (i = 0u; i < n; i++) { if (a[i] != b[i]) { d++; } }
    return d;
}

static int tail_zero(const uint8_t *buf, uint32_t from) {
    uint32_t i;
    for (i = from; i < BUFB; i++) { if (buf[i] != 0u) { return 0; } }
    return 1;
}

static int obj_all_none_from(const rb_clf_result *r, uint32_t from) {
    uint32_t i;
    for (i = from; i < RB_CLF_BUF_ENTRIES; i++) {
        if (r->obj[i] != RB_CLF_NONE) { return 0; }
    }
    return 1;
}

int clfilter_tests(void) {
    fails = 0;

    /* ---- constants the report fixed ---------------------------------- */
    ck(S == 0x24u, "descriptor stride is 0x24 (report sec 1)");
    ck(RB_CLF_BUF_ENTRIES == 6u, "createLinks seeds and bzeroes six entries (bfa0602..bfa0646)");
    ck(BUFB == 0xd8u, "the buffer is 0xd8 bytes (6 * 0x24, createLinks zeroes -0x100 len 0xd8)");
    ck(RB_CLF_OFF_UNIPHY == 0x0cu && RB_CLF_OFF_CAPS == 0x18u && RB_CLF_OFF_OBJ == 0x00u,
       "field offsets match report sec 1");
    ck(RB_CLF_CAPS_USBC == 0x20u, "USB_C_TYPE is desc +0x18 bit 0x20 (report sec 1)");
    ck(RB_CLF_UNIPHY_C == 2u, "UNIPHY_C is index 2 (report sec 5)");
    ck(RB_CLF_OBJ_USBC_DP == 0x3213u, "USB-C DP objid is 0x3213 (report sec 5)");

    /* ---- verdict codes are distinct, and UNSET is the seed ----------- */
    {
        const uint32_t codes[] = {
            RB_CLF_V_UNSET, RB_CLF_V_OK, RB_CLF_V_OK_DISARMED, RB_CLF_V_NO_MATCH,
            RB_CLF_V_MULTI, RB_CLF_V_ORIG_FAILED, RB_CLF_V_NIN_RANGE,
            RB_CLF_V_NIN_EMPTY, RB_CLF_V_PTR_REFUSED, RB_CLF_V_READBACK_BAD,
        };
        const unsigned nc = sizeof(codes) / sizeof(codes[0]);
        unsigned i, j;
        int distinct = 1;
        for (i = 0u; i < nc; i++) {
            for (j = i + 1u; j < nc; j++) {
                if (codes[i] == codes[j]) { distinct = 0; }
            }
        }
        ck(distinct, "every clf verdict code is distinct");
        ck(RB_CLF_V_UNSET == 0u, "UNSET is zero: a hook that never ran must not read as a verdict");
    }

    /* ---- pointer floor (rule 19) ------------------------------------- */
    ck(!rb_clf_ptr_ok(0u), "NULL is refused");
    ck(!rb_clf_ptr_ok(RB_CLF_HEAP_FLOOR - 8u), "one slot below the heap floor is refused");
    ck(rb_clf_ptr_ok(RB_CLF_HEAP_FLOOR), "the heap floor itself is accepted");
    ck(!rb_clf_ptr_ok(RB_CLF_HEAP_FLOOR + 2u), "a 2-byte-misaligned pointer is refused");
    ck(rb_clf_ptr_ok(RB_CLF_HEAP_FLOOR + 4u), "a 4-aligned pointer above the floor is accepted");
    ck(!rb_clf_ptr_ok(0xffffff7f80000000ULL), "the kext text floor is refused as a stack/heap pointer");
    ck(rb_clf_ptr_ok(0xfffffffffffffffcULL), "a high kernel-map pointer is accepted");

    /* ---- case 1: real layout, armed: the USB-C entry at index 2 -------- */
    {
        uint8_t buf[BUFB], pre[BUFB], want[S];
        uint32_t n = 6u, wb;
        rb_clf_result r;
        real_layout(buf);
        memcpy(pre, buf, BUFB);
        memcpy(want, buf + 2 * S, S);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_OK, "real layout armed: verdict OK");
        ck(r.nin == 6u && r.nout == 1u && n == 1u, "real layout armed: count 6 -> 1, read back 1");
        ck(r.matches == 1u, "real layout armed: exactly one structural match");
        ck(r.keptIdx == 2u, "real layout armed: kept index is 2");
        ck(r.keptObj == 0x3213u, "real layout armed: kept objid is 0x3213");
        ck(r.xcheck == 1u, "real layout armed: objid cross-check agrees (1)");
        ck(same(buf, want, S), "real layout armed: entry 0 is the USB-C entry, byte for byte");
        ck(tail_zero(buf, S), "real layout armed: entries 1..5 are zero");
        wb = diffbytes(pre, buf, BUFB);
        ck(r.wbytes == wb && wb > 0u, "real layout armed: wbytes equals the independent before/after diff");
        ck(r.obj[0] == 0x3114u && r.obj[1] == 0x3113u && r.obj[2] == 0x3213u &&
           r.obj[3] == 0x3313u && r.obj[4] == 0x3413u && r.obj[5] == 0x7103u,
           "real layout armed: objids published BEFORE the filter, all six");
    }

    /* ---- case 2: real layout, DISARMED: selection published, no write -- */
    {
        uint8_t buf[BUFB], pre[BUFB];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        memcpy(pre, buf, BUFB);
        rb_clf_filter(&r, buf, &n, 0u, 0u, 1u);
        ck(r.verdict == RB_CLF_V_OK_DISARMED, "real layout disarmed: verdict OK_DISARMED");
        ck(r.keptIdx == 2u && r.keptObj == 0x3213u && r.matches == 1u,
           "real layout disarmed: the selection is still computed and published");
        ck(n == 6u && r.nout == 6u, "real layout disarmed: count untouched, read back 6");
        ck(same(buf, pre, BUFB), "real layout disarmed: buffer byte-identical to Apple's");
        ck(r.wbytes == 0u, "real layout disarmed: wbytes 0");
    }

    /* ---- case 3: match at index 0 (no-overlap-free, src == dst) -------- */
    {
        uint8_t buf[BUFB], pre[BUFB], want[S];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        /* make entry 0 the only match: UNIPHY_C with the caps bit */
        mkdesc(buf + 0 * S, 0x3114, 2, 2, 0, 1, 0x33);
        /* and clear the real match at index 2 so it is not a second match */
        mkdesc(buf + 2 * S, 0x3213, 2, 0, 2, 3, 0x13);
        memcpy(pre, buf, BUFB);
        memcpy(want, buf, S);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_OK && r.keptIdx == 0u, "match at index 0: OK, kept index 0");
        ck(same(buf, want, S) && tail_zero(buf, S), "match at index 0: entry 0 kept in place, tail zeroed");
        ck(r.wbytes == diffbytes(pre, buf, BUFB), "match at index 0: wbytes equals the diff");
        ck(n == 1u, "match at index 0: count 1");
    }

    /* ---- case 4: match at index 5, the last entry ---------------------- */
    {
        uint8_t buf[BUFB], pre[BUFB], want[S];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        mkdesc(buf + 2 * S, 0x3213, 2, 0, 2, 3, 0x13);  /* clear index 2 */
        mkdesc(buf + 5 * S, 0x7103, 2, 2, 0, 0, 0x20);  /* the match at index 5 */
        memcpy(pre, buf, BUFB);
        memcpy(want, buf + 5 * S, S);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_OK && r.keptIdx == 5u, "match at index 5: OK, kept index 5");
        ck(r.keptObj == 0x7103u, "match at index 5: kept objid is what the entry held");
        ck(same(buf, want, S), "match at index 5: entry 5 moved to index 0 byte for byte");
        ck(tail_zero(buf, S), "match at index 5: the old entry 5 position is cleared with the tail");
        ck(r.wbytes == diffbytes(pre, buf, BUFB), "match at index 5: wbytes equals the diff");
    }

    /* ---- case 5: zero matches -> NO_MATCH, nothing written ------------- */
    {
        uint8_t buf[BUFB], pre[BUFB];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        mkdesc(buf + 2 * S, 0x3213, 3, 3, 2, 3, 0x33); /* UNIPHY 3, not C */
        memcpy(pre, buf, BUFB);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_NO_MATCH, "zero matches: NO_MATCH");
        ck(r.matches == 0u && r.keptIdx == RB_CLF_NONE, "zero matches: no kept index published");
        ck(n == 6u && r.nout == 6u, "zero matches: count untouched");
        ck(same(buf, pre, BUFB), "zero matches: no write at all (whole buffer compared)");
    }

    /* ---- case 6: two matches -> MULTI, nothing written ------------------ */
    {
        uint8_t buf[BUFB], pre[BUFB];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        mkdesc(buf + 3 * S, 0x3313, 3, 2, 3, 4, 0x33); /* UNIPHY 2 + caps: second match */
        memcpy(pre, buf, BUFB);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_MULTI, "two matches: MULTI");
        ck(r.matches == 2u, "two matches: both counted");
        ck(r.keptIdx == RB_CLF_NONE, "two matches: no kept index is published");
        ck(n == 6u, "two matches: count untouched");
        ck(same(buf, pre, BUFB), "two matches: no write (whole buffer compared)");
    }

    /* ---- case 7: the caps bit alone is not a match (M1) ----------------- */
    {
        uint8_t buf[BUFB], pre[BUFB];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        mkdesc(buf + 2 * S, 0x3213, 2, 2, 2, 3, 0x13); /* UNIPHY_C, NO USB-C caps bit */
        memcpy(pre, buf, BUFB);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_NO_MATCH, "UNIPHY_C without the caps bit is not a match (M1)");
        ck(same(buf, pre, BUFB), "UNIPHY_C without the caps bit: no write");
    }

    /* ---- case 8: the UNIPHY term alone is not a match (M2) -------------- */
    {
        uint8_t buf[BUFB];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        /* real layout: entries 3 and 4 carry the USB-C caps bit but UNIPHY 3 and 4 */
        rb_clf_filter(&r, buf, &n, 0u, 0u, 1u);
        ck(r.matches == 1u && r.keptIdx == 2u,
           "caps bit set on UNIPHY_D and UNIPHY_E does not match (M2)");
    }

    /* ---- case 9: count 0 -> NIN_EMPTY ---------------------------------- */
    {
        uint8_t buf[BUFB], pre[BUFB];
        uint32_t n = 0u;
        rb_clf_result r;
        real_layout(buf);
        memcpy(pre, buf, BUFB);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_NIN_EMPTY, "count 0: NIN_EMPTY");
        ck(n == 0u && r.nout == 0u, "count 0: count untouched");
        ck(same(buf, pre, BUFB), "count 0: no write");
    }

    /* ---- case 10: count 7 and 16 -> NIN_RANGE, no read, no write -------- */
    {
        uint8_t buf7[7 * S], pre7[7 * S];
        uint8_t buf16[16 * S], pre16[16 * S];
        uint32_t n7 = 7u, n16 = 16u;
        rb_clf_result r;
        uint32_t i;
        for (i = 0u; i < 7u * S; i++) { buf7[i] = 0u; }
        mkdesc(buf7 + 6 * S, 0x3213, 2, 2, 2, 3, 0x33); /* a match past the cap */
        memcpy(pre7, buf7, sizeof(buf7));
        rb_clf_filter(&r, buf7, &n7, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_NIN_RANGE, "count 7: NIN_RANGE");
        ck(r.nin == 7u && n7 == 7u, "count 7: published, count untouched");
        ck(obj_all_none_from(&r, 0u), "count 7: no objid is read");
        ck(same(buf7, pre7, sizeof(buf7)), "count 7: the whole 7-entry buffer is untouched");

        for (i = 0u; i < 16u * S; i++) { buf16[i] = 0u; }
        mkdesc(buf16 + 2 * S, 0x3213, 2, 2, 2, 3, 0x33);
        memcpy(pre16, buf16, sizeof(buf16));
        rb_clf_filter(&r, buf16, &n16, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_NIN_RANGE, "count 16 (the clamp): NIN_RANGE");
        ck(same(buf16, pre16, sizeof(buf16)), "count 16: the whole buffer is untouched");
    }

    /* ---- case 11: original returned non-zero ---------------------------- */
    {
        uint8_t buf[BUFB], pre[BUFB];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        memcpy(pre, buf, BUFB);
        rb_clf_filter(&r, buf, &n, 0xE00002BCu, 1u, 1u);
        ck(r.verdict == RB_CLF_V_ORIG_FAILED, "original returned 0xE00002BC: ORIG_FAILED (armed)");
        ck(n == 6u && r.nout == 6u, "original failed: count untouched");
        ck(same(buf, pre, BUFB), "original failed: no write, even armed");
        ck(r.matches == 0u && r.keptIdx == RB_CLF_NONE, "original failed: no selection is published");
        ck(r.obj[0] == 0x3114u, "original failed: objids read (nothing written) and published");
    }
    {
        /* ORIG_FAILED takes precedence over a count of 0 */
        uint8_t buf[BUFB];
        uint32_t n = 0u;
        rb_clf_result r;
        real_layout(buf);
        rb_clf_filter(&r, buf, &n, 1u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_ORIG_FAILED, "original failed with count 0: ORIG_FAILED takes precedence");
    }

    /* ---- case 12: pointer refused -> PTR_REFUSED, nothing touched -------- */
    {
        uint8_t buf[BUFB], pre[BUFB];
        uint32_t n = 6u, nbefore = 6u;
        rb_clf_result r;
        real_layout(buf);
        memcpy(pre, buf, BUFB);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 0u);
        ck(r.verdict == RB_CLF_V_PTR_REFUSED, "ptrsOk 0: PTR_REFUSED");
        ck(r.nin == RB_CLF_NONE && r.nout == RB_CLF_NONE, "ptrsOk 0: count not read, published as NONE");
        ck(obj_all_none_from(&r, 0u), "ptrsOk 0: no objid read");
        ck(n == nbefore, "ptrsOk 0: count untouched");
        ck(same(buf, pre, BUFB), "ptrsOk 0: buffer untouched");
    }
    {
        /* NULL pointers with ptrsOk 0: the function must return before any dereference */
        rb_clf_result r;
        rb_clf_filter(&r, NULL, NULL, 0u, 1u, 0u);
        ck(r.verdict == RB_CLF_V_PTR_REFUSED, "NULL pointers with ptrsOk 0: PTR_REFUSED, no dereference");
    }

    /* ---- case 13: one match, count 1 -> nothing changes, wbytes 0 -------- */
    {
        uint8_t buf[BUFB], pre[BUFB];
        uint32_t n = 1u;
        rb_clf_result r;
        memset(buf, 0, BUFB);
        mkdesc(buf, 0x3213, 2, 2, 2, 3, 0x33);
        memcpy(pre, buf, BUFB);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_OK && n == 1u && r.nout == 1u, "count 1, match at 0: OK, count 1");
        ck(r.wbytes == 0u && same(buf, pre, BUFB),
           "count 1, match at 0: nothing changed, so wbytes is 0 (rule 20: changed, not applied)");
    }

    /* ---- case 14: tail zeroing beyond a count of 3 --------------------- */
    {
        uint8_t buf[BUFB], pre[BUFB], want[S];
        uint32_t n = 3u;
        rb_clf_result r;
        uint32_t i;
        for (i = 0u; i < BUFB; i++) { buf[i] = 0xAAu; }   /* garbage beyond the count */
        mkdesc(buf + 0 * S, 0x3114, 0, 0, 0, 1, 0x13);
        mkdesc(buf + 1 * S, 0x3213, 2, 2, 2, 3, 0x33);     /* the one match, index 1 */
        mkdesc(buf + 2 * S, 0x3313, 3, 3, 3, 4, 0x33);
        memcpy(pre, buf, BUFB);
        memcpy(want, buf + 1 * S, S);
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_OK && r.keptIdx == 1u, "count 3, match at 1: OK");
        ck(same(buf, want, S), "count 3, match at 1: entry 1 moved to index 0");
        /* 3bnd-ec: only the count's own entries (1..2) are zeroed. Entries 3..5 lie beyond
         * what the caller wrote, so they are not ours to write; Apple reads one entry
         * after *nptr = 1, so nothing downstream changes. */
        {
            uint32_t j, zeroed = 1u;
            for (j = S; j < 3u * S; j++) { if (buf[j] != 0u) zeroed = 0u; }
            ck(zeroed, "count 3: entries 1..2, the count's own, are zeroed (3bnd-ec)");
            zeroed = 1u;
            for (j = 3u * S; j < BUFB; j++) { if (buf[j] != 0xAAu) zeroed = 0u; }
            ck(zeroed, "count 3: entries 3..5, beyond the count, are NOT written (3bnd-ec)");
        }
        ck(r.wbytes == diffbytes(pre, buf, BUFB), "count 3: wbytes equals the diff");
        ck(r.obj[3] == RB_CLF_NONE && r.obj[4] == RB_CLF_NONE && r.obj[5] == RB_CLF_NONE,
           "count 3: objids beyond the count are published as NONE");
    }

    /* ---- case 15: cross-check disagrees, selection stays structural ---- */
    {
        uint8_t buf[BUFB];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        mkdesc(buf + 2 * S, 0x3113, 2, 2, 2, 3, 0x33);   /* structurally C, objid not 0x3213 */
        rb_clf_filter(&r, buf, &n, 0u, 1u, 1u);
        ck(r.verdict == RB_CLF_V_OK && r.keptIdx == 2u, "objid disagrees: selection is still structural (OK)");
        ck(r.xcheck == 2u, "objid disagrees: xcheck publishes 2, not 1");
        ck(r.keptObj == 0x3113u, "objid disagrees: kept objid published as read");
    }

    /* ---- case 16: the disarmed path never reports OK ------------------ */
    {
        uint8_t buf[BUFB];
        uint32_t n = 6u;
        rb_clf_result r;
        real_layout(buf);
        rb_clf_filter(&r, buf, &n, 0u, 0u, 1u);
        ck(r.verdict != RB_CLF_V_OK, "disarmed never reports OK (which means written)");
    }

    if (fails == 0) { printf("clfilter: ok\n"); }
    return fails;
}
