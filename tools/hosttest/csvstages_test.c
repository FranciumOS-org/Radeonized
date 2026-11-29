/* 3ext-f: which stage of Navi21's createControllerServices stopped before
 * createLinks, as a verdict over counts.
 *
 * Each case pins a verdict the path can actually produce, or a contradiction
 * the path cannot produce. A break-it sweep removes one guard at a time in
 * src/common/rb_csvstages.h and requires a FAIL for each (rule 48).
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_csvstages.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL csvstages: %s\n", what); fails++; }
}

int csvstages_tests(void);

/* A fully clean pass: every stage entered once, nothing NULL, CS returned 0
 * after createLinks ran. Every other case is this with one thing changed. */
static rb_csv_counts clean(void) {
    rb_csv_counts c = {0};
    c.routed = 1; c.linkRouted = 1;
    c.logE = 1;  c.fmE = 1;  c.mcilE = 1;
    c.csE = 1;   c.csDone = 1; c.csRet = 0;
    c.gsmE = 1;  c.bmpE = 1; c.pplE = 1; c.dalE = 1;
    c.curE = RB_CSV_CURSOR_N; c.curN = 0;
    c.linkE = 1;
    return c;
}

static uint32_t v(rb_csv_counts c) { return rb_csv_verdict(&c); }

int csvstages_tests(void) {
    fails = 0;

    /* ---- the constants the disassembly fixed ------------------------- */
    ck(RB_CSV_IORET_BAIL == 0xE00002C9u,
       "the bail code is the value r14d holds before the first Navi21 guard");
    ck(RB_CSV_CURSOR_N == 6u, "the cursor loop bound is six (cmpq $6)");

    /* ---- verdict codes are distinct -------------------------------- */
    {
        const uint32_t codes[] = {
            RB_CSV_V_UNROUTED, RB_CSV_V_NOT_RUN, RB_CSV_V_LOG_NULL,
            RB_CSV_V_FM_NULL, RB_CSV_V_MCIL_NOT_RUN, RB_CSV_V_MCIL_NULL,
            RB_CSV_V_CS_NOT_RUN, RB_CSV_V_GSM_NULL, RB_CSV_V_BMP_NULL,
            RB_CSV_V_PPL_NULL, RB_CSV_V_DAL_NULL, RB_CSV_V_CUR_NULL,
            RB_CSV_V_CS_NOT_RETURNED, RB_CSV_V_CS_BAILED, RB_CSV_V_NOTHING,
            RB_CSV_V_CONTAMINATED,
        };
        int distinct = 1;
        for (unsigned i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
            for (unsigned j = i + 1; j < sizeof(codes) / sizeof(codes[0]); j++) {
                if (codes[i] == codes[j]) { distinct = 0; }
            }
        }
        ck(distinct, "every verdict code is distinct");
        ck(RB_CSV_V_UNROUTED == 0u,
           "UNROUTED is zero: a missing route must never read as a finding");
    }

    /* ---- the clean path ----------------------------------------------- */
    ck(v(clean()) == RB_CSV_V_NOTHING,
       "a full clean pass with CS returning zero is NOTHING");

    /* ---- routed gate (G1) -------------------------------------------- */
    {
        rb_csv_counts z = {0};
        ck(v(z) == RB_CSV_V_UNROUTED,
           "all-zero and unrouted is UNROUTED, not NOT_RUN (G1)");
        rb_csv_counts c = clean();
        c.routed = 0;
        ck(v(c) == RB_CSV_V_UNROUTED,
           "a refused route masks a clean-looking count set (G1)");
    }

    /* ---- never entered (G16) ------------------------------------------ */
    {
        rb_csv_counts z = {0};
        z.routed = 1;
        ck(v(z) == RB_CSV_V_NOT_RUN,
           "routed, nothing entered: start never reached the logger (G16)");
    }

    /* ---- upstream NULLs (G17, G18, G19) ------------------------------- */
    {
        rb_csv_counts c = clean();
        c.logN = 1;
        c.csE = 0; c.csDone = 0; c.csRet = 0; c.gsmE = 0; c.bmpE = 0;
        c.pplE = 0; c.dalE = 0; c.curE = 0; c.linkE = 0; c.fmE = 0; c.mcilE = 0;
        c.fmE = 0; c.logE = 1;
        ck(v(c) == RB_CSV_V_LOG_NULL,
           "createAmdLogger NULL bails start to TRUE with CS never called (G17)");
    }
    {
        rb_csv_counts c = clean();
        c.fmN = 1; c.mcilE = 0; c.mcilN = 0; c.csE = 0; c.csDone = 0; c.csRet = 0;
        c.gsmE = 0; c.bmpE = 0; c.pplE = 0; c.dalE = 0; c.curE = 0; c.linkE = 0;
        ck(v(c) == RB_CSV_V_FM_NULL,
           "createFeatureManager NULL is its own stage (G18)");
    }
    {
        rb_csv_counts c = clean();
        c.mcilN = 1; c.csE = 0; c.csDone = 0; c.csRet = 0;
        c.gsmE = 0; c.bmpE = 0; c.pplE = 0; c.dalE = 0; c.curE = 0; c.linkE = 0;
        ck(v(c) == RB_CSV_V_MCIL_NULL,
           "createMCILHelper NULL is its own stage (G19)");
    }

    /* ---- the unrouted windows (G20, G21) ------------------------------ */
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1;   /* clean, MCIL never entered */
        ck(v(c) == RB_CSV_V_MCIL_NOT_RUN,
           "upstream clean and MCIL never entered names the window BEFORE it "
           "(populateDeviceInfo, CoreServices, 0x118), not CS (G20)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.mcilE = 1;
        ck(v(c) == RB_CSV_V_CS_NOT_RUN,
           "MCIL entered and clean, CS never entered names the window BETWEEN "
           "them (readProjectName, 0x120) (G21)");
    }

    /* ---- CS-stage NULLs (G22..G26) ------------------------------------
     * A NULL at one stage means nothing DOWNSTREAM was entered, so every
     * later stage is zeroed here. Leaving them at "clean" would trip the chain
     * guard instead, and the case would test the wrong guard. */
    {
        rb_csv_counts c = clean();
        c.gsmN = 1; c.bmpE = 0; c.pplE = 0; c.dalE = 0; c.curE = 0; c.linkE = 0;
        c.csRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_GSM_NULL,
           "createGpuStatusMonitor NULL, CS returned the bail code (G22)");
    }
    {
        rb_csv_counts c = clean();
        c.bmpN = 1; c.pplE = 0; c.dalE = 0; c.curE = 0; c.linkE = 0;
        c.csRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_BMP_NULL,
           "createBootModeParser NULL (G23)");
    }
    {
        rb_csv_counts c = clean();
        c.pplN = 1; c.dalE = 0; c.curE = 0; c.linkE = 0;
        c.csRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_PPL_NULL,
           "createPowerPlayHelper NULL (G24)");
    }
    {
        rb_csv_counts c = clean();
        c.dalN = 1; c.curE = 0; c.linkE = 0;
        c.csRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_DAL_NULL,
           "createDalHelper NULL (G25)");
    }
    {
        rb_csv_counts c = clean();
        c.curE = 3; c.curN = 1; c.csRet = RB_CSV_IORET_BAIL; c.linkE = 0;
        ck(v(c) == RB_CSV_V_CUR_NULL,
           "a cursor NULL on the third pass, with createLinks never called "
           "(G26)");
    }

    /* ---- CS entered, not returned, and bailed (G27, G28) -------------- */
    {
        rb_csv_counts c = clean();
        c.csDone = 0; c.csRet = 0; c.linkE = 0;
        ck(v(c) == RB_CSV_V_CS_NOT_RETURNED,
           "CS entered with every creator clean and never returned is a wedge "
           "or an in-progress stage, not NOTHING (G27)");
    }
    {
        rb_csv_counts c = clean();
        c.csRet = 0xE00002BCu;   /* createLink's own failure */
        ck(v(c) == RB_CSV_V_CS_BAILED,
           "every creator clean, CS returned non-zero: bailed AFTER the "
           "creators (G28)");
    }

    /* ---- contradictions the path cannot produce ----------------------- */
    {
        rb_csv_counts c = clean();
        c.gsmN = 1; c.bmpE = 0; c.pplE = 0; c.dalE = 0; c.curE = 0;
        c.linkE = 0; c.csRet = 0;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "CS returned zero with a creator NULL: every bail returns the bail "
           "code, so zero beside a NULL is a contradiction (G13)");
    }
    {
        rb_csv_counts c = clean();
        c.linkE = 0;   /* csRet still zero */
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "CS returned zero but createLinks was never called: the success "
           "path runs through createLinks (G14)");
    }
    {
        rb_csv_counts c = clean();
        c.linkRouted = 0; c.linkE = 0;
        ck(v(c) == RB_CSV_V_NOTHING,
           "createLinks UNROUTED makes its count no reading, so zero linkE is "
           "not a contradiction (G14, its linkRouted term)");
    }
    {
        rb_csv_counts c = clean();
        c.curN = 1; c.curE = 2; c.csRet = RB_CSV_IORET_BAIL; c.linkE = 1;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "a cursor bailed the loop yet createLinks was entered (G15)");
    }
    {
        rb_csv_counts c = clean();
        c.curE = 7;   /* one more than the loop bound, dalE 1 */
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "more cursor calls than the loop bound per CS entry (G11)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.fmE = 1;   /* fm entered, logger never did */
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "feature manager entered with no logger entry - it cannot be "
           "reached past a logger that did not run (G4)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.mcilE = 1;   /* MCIL with no FM pass */
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "MCIL entered without a feature manager pass (G5)");
    }
    {
        rb_csv_counts c = clean();
        c.mcilE = 0; c.csE = 1;
        c.linkRouted = 0; c.linkE = 0; c.csDone = 1;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "CS entered without an MCIL pass (G6)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.mcilE = 1;
        c.gsmE = 1;   /* a creator inside CS with CS never entered */
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "a CS-stage creator entered with CS never entered (G7)");
    }
    {
        rb_csv_counts c = clean();
        c.bmpE = 1; c.gsmN = 1; c.csRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "bmp entered after gsm NULL (G8)");
    }
    {
        rb_csv_counts c = clean();
        c.pplE = 1; c.bmpN = 1; c.csRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "ppl entered after bmp NULL (G9)");
    }
    {
        rb_csv_counts c = clean();
        c.dalE = 1; c.pplN = 1; c.csRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "dal entered after ppl NULL (G10)");
    }
    {
        /* CS-stage zeroed as well: with CS entered and MCIL not, G6 would
         * catch this first and the case would pass for the wrong reason. */
        rb_csv_counts c = {0};
        c.routed = 1;
        c.logE = 2; c.logN = 1; c.fmE = 1; c.fmN = 1;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "two NULL stages in one boot: a NULL bails the whole path, so only "
           "one can ever be recorded (G3). Isolated: no CS-stage entries, so "
           "G6 cannot fire first");
    }
    {
        rb_csv_counts c = clean();
        c.curE = 1; c.curN = 2; c.linkE = 0; c.csRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "more NULL returns than entries is impossible (G2). Isolated on the "
           "cursor: a logger case would be caught by G4 first and pass for the "
           "wrong reason");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.csE = 0; c.csDone = 1;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "CS returned without an entry (G12)");
    }

    if (fails == 0) { printf("csvstages: ok\n"); }
    return fails;
}
