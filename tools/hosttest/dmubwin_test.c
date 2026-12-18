/* 3bnd-n: the DMCUB window write log and snapshot table (src/common/rb_dmubwin.h).
 *
 * The table is checked against the upstream header entry by entry, not against
 * our own transcription (rule 26): dcn_3_1_2_offset.h is the file Linux builds
 * from, fetched by tools/fetch_linux_ref.sh. Each guard in the log has a
 * break-it case run by hand (rule 48); see the journal entry 3bnd-n.
 */
#include <stdio.h>
#include <stdint.h>

#include "dcn_3_1_2_offset.h"
#include "../../src/common/rb_dmubwin.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dmubwin: %s\n", what); fails++; }
}

int dmubwin_tests(void);

/* Each mailbox/window register, in table order, from the upstream header. */
static const uint32_t want[RB_DMUBWIN_COUNT] = {
    regDMCUB_INBOX1_BASE_ADDRESS, regDMCUB_INBOX1_SIZE,
    regDMCUB_OUTBOX1_BASE_ADDRESS, regDMCUB_OUTBOX1_SIZE,
    regDMCUB_OUTBOX1_WPTR, regDMCUB_OUTBOX1_RPTR,
    regDMCUB_REGION3_CW0_BASE_ADDRESS, regDMCUB_REGION3_CW1_BASE_ADDRESS,
    regDMCUB_REGION3_CW2_BASE_ADDRESS, regDMCUB_REGION3_CW3_BASE_ADDRESS,
    regDMCUB_REGION3_CW4_BASE_ADDRESS, regDMCUB_REGION3_CW5_BASE_ADDRESS,
    regDMCUB_REGION3_CW6_BASE_ADDRESS,
    regDMCUB_REGION3_CW0_TOP_ADDRESS, regDMCUB_REGION3_CW1_TOP_ADDRESS,
    regDMCUB_REGION3_CW2_TOP_ADDRESS, regDMCUB_REGION3_CW3_TOP_ADDRESS,
    regDMCUB_REGION3_CW4_TOP_ADDRESS, regDMCUB_REGION3_CW5_TOP_ADDRESS,
    regDMCUB_REGION3_CW6_TOP_ADDRESS,
    regDMCUB_REGION3_CW0_OFFSET, regDMCUB_REGION3_CW0_OFFSET_HIGH,
    regDMCUB_REGION3_CW1_OFFSET, regDMCUB_REGION3_CW1_OFFSET_HIGH,
    regDMCUB_REGION3_CW2_OFFSET, regDMCUB_REGION3_CW2_OFFSET_HIGH,
    regDMCUB_REGION3_CW3_OFFSET, regDMCUB_REGION3_CW3_OFFSET_HIGH,
    regDMCUB_REGION3_CW4_OFFSET, regDMCUB_REGION3_CW4_OFFSET_HIGH,
    regDMCUB_REGION3_CW5_OFFSET, regDMCUB_REGION3_CW5_OFFSET_HIGH,
    regDMCUB_REGION3_CW6_OFFSET, regDMCUB_REGION3_CW6_OFFSET_HIGH,
    regDMCUB_REGION4_OFFSET, regDMCUB_REGION4_OFFSET_HIGH,
    regDMCUB_REGION5_OFFSET, regDMCUB_REGION5_OFFSET_HIGH,
    regDMCUB_REGION4_TOP_ADDRESS, regDMCUB_REGION5_TOP_ADDRESS,
    regDMCUB_SEC_CNTL,
};

/* A fresh log is the only way to be sure no count carries over. */
static rb_dmubwlog_t lg;

static int invariant_ok(const rb_dmubwlog_t *l) {
    return l->seen == l->n + l->elided + l->dropped;
}

int dmubwin_tests(void) {
    uint32_t i, k;
    int r;
    fails = 0;

    /* ---- the window table ------------------------------------------------ */
    ck(RB_DMUBWIN_COUNT == 41u, "snapshot is 41 registers");
    ck(sizeof(want) / sizeof(want[0]) == RB_DMUBWIN_COUNT, "upstream list length matches the count");
    for (i = 0; i < RB_DMUBWIN_COUNT; i++) {
        if (rb_dmubwin_dw(i) != want[i]) {
            printf("FAIL dmubwin: table[%u] %#x != upstream %#x\n",
                   (unsigned)i, (unsigned)rb_dmubwin_dw(i), (unsigned)want[i]);
            fails++;
        }
        ck(RB_DMUBWIN_SEG2 + rb_dmubwin_dw(i) >= RB_DMUBWIN_LO &&
           RB_DMUBWIN_SEG2 + rb_dmubwin_dw(i) <= RB_DMUBWIN_HI,
           "every snapshot register is inside the DMCUB wall window");
    }
    ck(rb_dmubwin_dw(RB_DMUBWIN_COUNT) == 0u, "index past the table is refused as 0");
    ck(RB_DMUBWIN_WPTR == RB_DMUBWIN_SEG2 + regDMCUB_INBOX1_WPTR,
       "the WPTR constant is INBOX1_WPTR, seg2 0x1d6");

    /* ---- the dword an (arg, enc) pair addresses -------------------------- */
    ck(rb_dmubwlog_dw(0x3696u, RB_DCN_ENC_DWORD) == 0x3696u, "DWORD arg is the dword");
    ck(rb_dmubwlog_dw(0xd8e4u, RB_DCN_ENC_BYTE) == 0x3639u, "BYTE arg 0xd8e4 is dword 0x3639");
    ck(rb_dmubwlog_dw(0xd8e5u, RB_DCN_ENC_BYTE) == 0xffffffffu, "an unaligned BYTE arg is refused");
    ck(rb_dmubwlog_dw(0x3696u, RB_DCN_ENC_NONE) == 0xffffffffu, "no encoding is refused");

    /* ---- outside the window: not logged, not counted ------------------- */
    lg.seen = 0; lg.n = 0; lg.denied = 0; lg.elided = 0; lg.dropped = 0; lg.wptr_passes = 0;
    r = rb_dmubwlog_note(&lg, 0x3637u, 0x3637u, 1u, 1u, RB_DCN_ENC_DWORD, 0u);
    ck(r == RB_DMUBWLOG_OUT, "a dword below the window is not logged");
    r = rb_dmubwlog_note(&lg, 0x3700u, 0x3700u, 1u, 1u, RB_DCN_ENC_DWORD, 0u);
    ck(r == RB_DMUBWLOG_OUT, "a dword above the window is not logged");
    ck(lg.seen == 0 && lg.n == 0, "refused writes leave the counts at zero");

    /* ---- one passed write is stored with its fields ---------------------- */
    r = rb_dmubwlog_note(&lg, 0x36b6u, 0x36b6u, 0x0010u, 2u, RB_DCN_ENC_DWORD, 0u);
    ck(r == RB_DMUBWLOG_STORED, "an in-window write is stored");
    ck(lg.n == 1 && lg.seen == 1, "one stored, one seen");
    ck(lg.ent[0][0] == 1u, "entry 0 carries seq 1");
    ck(lg.ent[0][1] == (0x36b6u | (0x36b6u << 16)), "entry 1 packs req and wr");
    ck(lg.ent[0][2] == 0x0010u, "entry 2 is the value");
    ck((lg.ent[0][3] & 0xffu) == 2u, "entry 3 carries the route");
    ck(((lg.ent[0][3] >> 8) & 0xffu) == RB_DCN_ENC_DWORD, "entry 3 carries the encoding");
    ck(((lg.ent[0][3] >> 16) & 1u) == 0u, "a passed write is not marked denied");
    ck(invariant_ok(&lg), "seen == stored + elided + dropped after one write");

    /* ---- a denied window write is recorded, and marked ------------------ */
    r = rb_dmubwlog_note(&lg, 0x36e0u, 0x36e0u, 0xdeadu, 3u, RB_DCN_ENC_DWORD, 1u);
    ck(r == RB_DMUBWLOG_STORED, "a denied in-window write is stored");
    ck(lg.denied == 1u, "denied is counted");
    ck(((lg.ent[1][3] >> 16) & 1u) == 1u, "the stored entry is marked denied");
    ck(invariant_ok(&lg), "seen == stored + elided + dropped after a denial");

    /* ---- a redirect that moves a write out of the window is still logged - */
    r = rb_dmubwlog_note(&lg, 0x3650u, 0x0100u, 0x1u, 4u, RB_DCN_ENC_DWORD, 0u);
    ck(r == RB_DMUBWLOG_STORED, "a window request redirected elsewhere is logged");
    ck(((lg.ent[2][1] >> 16) & 0xffffu) == 0x0100u, "the redirected dword is what was written");

    /* ---- INBOX1_WPTR: the first 8 kept, the rest elided ------------------ */
    rb_dmubwlog_t w;
    w.seen = 0; w.n = 0; w.denied = 0; w.elided = 0; w.dropped = 0; w.wptr_passes = 0;
    for (k = 0; k < 20u; k++) {
        r = rb_dmubwlog_note(&w, RB_DMUBWIN_WPTR, RB_DMUBWIN_WPTR, k, 2u, RB_DCN_ENC_DWORD, 0u);
        if (k < RB_DMUBWLOG_WPTR_KEEP) {
            if (r != RB_DMUBWLOG_STORED) { ck(0, "an early INBOX1_WPTR write is kept"); }
        } else {
            if (r != RB_DMUBWLOG_ELIDED) { ck(0, "a late INBOX1_WPTR write is elided"); }
        }
    }
    ck(w.n == RB_DMUBWLOG_WPTR_KEEP, "exactly the first 8 INBOX1_WPTR writes are stored");
    ck(w.elided == 12u, "the other 12 are counted as elided");
    ck(w.dropped == 0u, "elision is not a drop");
    ck(invariant_ok(&w), "seen == stored + elided + dropped with elision");

    /* A DENIED INBOX1_WPTR is never elided: the elision is for passed writes only. */
    r = rb_dmubwlog_note(&w, RB_DMUBWIN_WPTR, RB_DMUBWIN_WPTR, 99u, 2u, RB_DCN_ENC_DWORD, 1u);
    ck(r == RB_DMUBWLOG_STORED, "a denied INBOX1_WPTR is stored even after the keep count");
    ck(w.denied == 1u, "the denied WPTR is counted as denied");

    /* ---- the cap: stored at 400, the rest dropped and counted ----------- */
    rb_dmubwlog_t c;
    c.seen = 0; c.n = 0; c.denied = 0; c.elided = 0; c.dropped = 0; c.wptr_passes = 0;
    for (k = 0; k < RB_DMUBWLOG_CAP + 25u; k++) {
        r = rb_dmubwlog_note(&c, 0x3640u + (k & 0x3fu), 0x3640u + (k & 0x3fu),
                             k, 2u, RB_DCN_ENC_DWORD, 0u);
        if (k < RB_DMUBWLOG_CAP && r != RB_DMUBWLOG_STORED) {
            ck(0, "writes under the cap are stored");
        }
        if (k >= RB_DMUBWLOG_CAP && r != RB_DMUBWLOG_DROPPED) {
            ck(0, "writes past the cap are dropped, not stored");
        }
    }
    ck(c.n == RB_DMUBWLOG_CAP, "the log stores exactly the cap");
    ck(c.dropped == 25u, "the 25 past the cap are counted as dropped");
    ck(invariant_ok(&c), "seen == stored + elided + dropped at the cap");
    ck(c.ent[RB_DMUBWLOG_CAP - 1][2] == RB_DMUBWLOG_CAP - 1u, "the last stored value is intact");

    printf("dmubwin: %s (%d fail)\n", fails ? "FAILED" : "ok", fails);
    return fails;
}
