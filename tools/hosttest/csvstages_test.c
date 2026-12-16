/* 3ext-f: which stage of Navi21's createControllerServices stopped before
 * createLinks, as a verdict over counts.
 *
 * Each case pins a verdict the path can actually produce, or a contradiction
 * the path cannot produce. A break-it sweep removes one guard at a time in
 * src/common/rb_csvstages.h and requires a FAIL for each (rule 48).
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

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
            RB_CSV_V_PDI_NOT_ENTERED, RB_CSV_V_PDI_NOT_RETURNED,
            RB_CSV_V_PDI_BAILED, RB_CSV_V_CCS_NOT_ENTERED,
            RB_CSV_V_CCS_NOT_RETURNED, RB_CSV_V_CCS_BAILED,
            RB_CSV_V_F118_ELIMINATED,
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

    /* ================= 3ext-g: the window, with the 3ext-g routes ========
     * window() is the state just after createFeatureManager returned clean:
     * the logger and FM entered, nothing else. Each case adds exactly the
     * stage it names. */
    {
        rb_csv_counts c = clean();
        c.csgRouted = 1; c.pdiE = 1; c.pdiDone = 1; c.ccsE = 1; c.ccsDone = 1;
        ck(v(c) == RB_CSV_V_NOTHING,
           "the full chain with the 3ext-g routes is NOTHING: K1-K4 hold on a "
           "clean path, so none of them is a false contradiction");
    }
    /* The brief's premise, tested: CoreServices returned zero and MCIL never
     * entered is the 0x118 guard's reading (B8), NOT a contradiction. */
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = 0;
        c.ccsE = 1; c.ccsDone = 1; c.ccsRet = 0;
        ck(v(c) == RB_CSV_V_F118_ELIMINATED,
           "CoreServices returned zero with MCIL never entered is the 0x118 "
           "guard's window, not CONTAMINATED (W7)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 0;
        ck(v(c) == RB_CSV_V_PDI_NOT_ENTERED,
           "feature manager clean, populateDeviceInfo never entered (W1)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 0;
        ck(v(c) == RB_CSV_V_PDI_NOT_RETURNED,
           "populateDeviceInfo entered, no return (W2)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_PDI_BAILED,
           "populateDeviceInfo returned non-zero: B6 (W3)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = 0; c.ccsE = 0;
        ck(v(c) == RB_CSV_V_CCS_NOT_ENTERED,
           "populateDeviceInfo returned zero, CoreServices never entered (W4)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = 0;
        c.ccsE = 1; c.ccsDone = 0;
        ck(v(c) == RB_CSV_V_CCS_NOT_RETURNED,
           "CoreServices entered, no return (W5)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = 0;
        c.ccsE = 1; c.ccsDone = 1; c.ccsRet = 0xE00002BCu;
        ck(v(c) == RB_CSV_V_CCS_BAILED,
           "CoreServices returned non-zero: B7 (W6)");
    }
    /* Contradictions on the 3ext-g counters (K1-K4). Each is isolated: the
     * other stage counters are set so that no EARLIER check can fire first. */
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 2;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "populateDeviceInfo returned more often than it was entered (K1)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = 0;
        c.ccsE = 1; c.ccsDone = 2;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "CoreServices returned more often than it was entered (K2)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 0; c.ccsE = 1;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "CoreServices entered while populateDeviceInfo has not returned (K3)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = RB_CSV_IORET_BAIL; c.ccsE = 1;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "CoreServices entered after populateDeviceInfo bailed (K3, return)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.mcilE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = 0;
        c.ccsE = 1; c.ccsDone = 1; c.ccsRet = RB_CSV_IORET_BAIL;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "MCIL entered after CoreServices bailed (K4, return)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.mcilE = 1; c.csgRouted = 1;
        c.pdiE = 1; c.pdiDone = 1; c.pdiRet = 0; c.ccsE = 0;
        ck(v(c) == RB_CSV_V_CONTAMINATED,
           "MCIL entered with CoreServices never entered (K4, entry)");
    }
    /* The gates. With csgRouted 0 the csg counters are zero in production, so
     * these pin the gate by setting the counters the gate is there to ignore. */
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.mcilE = 1; c.csgRouted = 0;
        ck(v(c) == RB_CSV_V_CS_NOT_RUN,
           "MCIL entered, unrouted csg: K4 must not read the csg counters, so "
           "the window answers as 3ext-f did (K4 gate)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 0;
        c.ccsE = 1; c.pdiDone = 0;
        ck(v(c) == RB_CSV_V_MCIL_NOT_RUN,
           "unrouted csg with CoreServices counts set: K3 must not read them "
           "(K3 gate)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 0;
        c.pdiDone = 1;
        ck(v(c) == RB_CSV_V_MCIL_NOT_RUN,
           "unrouted csg with a populateDeviceInfo return set: K1 must not "
           "read it (K1 gate)");
    }
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 0;
        c.ccsE = 1; c.ccsDone = 2;
        ck(v(c) == RB_CSV_V_MCIL_NOT_RUN,
           "unrouted csg with a CoreServices return count set: K2 must not "
           "read it (K2 gate)");
    }
    /* The window answers 5 when the csg routes are absent, as before. */
    {
        rb_csv_counts c = {0};
        c.routed = 1; c.logE = 1; c.fmE = 1; c.csgRouted = 0;
        ck(v(c) == RB_CSV_V_MCIL_NOT_RUN,
           "csgRouted 0 keeps 3ext-f's MCIL_NOT_RUN as the fallback");
    }

    /* ================= 3ext-g: the pointer bounds ============================
     * rule 19: a NULL check is not a pointer check. These pin the floors the
     * 0x118 read depends on, in the sense the read needs them (heap bounded
     * below; the vtable band bounded both ways, the whole slot inside it). */
    {
        ck(!rb_csg_heap_ok(0), "NULL is not a heap object (rule 19)");
        ck(rb_csg_heap_ok(0xffffff8000000000ULL),
           "the kalloc floor itself is a heap object");
        ck(!rb_csg_heap_ok(0xffffff7f80000000ULL),
           "a kext text address is not a heap object");
        ck(!rb_csg_heap_ok(0xffffff8000000004ULL),
           "a misaligned heap pointer is refused");
    }
    {
        ck(!rb_csg_vtable_ok(0), "NULL vtable refused");
        ck(rb_csg_vtable_ok(0xffffff7f80000000ULL),
           "the bottom of the kext band is a vtable");
        ck(!rb_csg_vtable_ok(0xffffff7f7ffffff8ULL),
           "below the kext band is refused");
        ck(!rb_csg_vtable_ok(0xffffff8000000000ULL),
           "the kalloc floor is not a vtable");
        ck(!rb_csg_vtable_ok(0xffffff7fffffff00ULL),
           "a vtable whose 0x118 slot would cross the kalloc floor is refused");
        ck(!rb_csg_vtable_ok(0xffffffffffffff00ULL),
           "a vtable near the top of the address space is refused: vt+0x11f "
           "wraps to a small value, so only the vt < kalloc floor term stops it");
    }
    {
        ck(RB_CSG_F118_SLOT == 0x118ULL,
           "the vcall slot is 0x118 (bf9f9b5)");
        ck(RB_CSG_OBJ_OFFSET == 0x78f8ULL,
           "the object is at +0x78f8 (bf9f9ab)");
    }

    /* ================= 3ext-h: the CoreServices field derivation ============
     * Each case is a state the path can produce, or one it cannot. Fields are in
     * PATH order: [0] +0x78f8 G1, [1] +0x78f0 G2, [2] +0x7908 G3, [3] +0x7900 G4.
     * `chg` is exit != entry. A NULL entry with a NULL exit is chg 0: the call
     * stored NULL over NULL, which is the case the derivation has to resolve. */
    {
        const uint32_t N = RB_CSH_C_NULL, O = RB_CSH_C_OK, R = RB_CSH_C_REFUSED;
        const uint32_t X = RB_CSH_C_NOTREAD;
        const uint32_t BAIL = RB_CSV_IORET_BAIL;
        rb_csh_field f[4];
#define CSH_SET(a,b,c,d) do { \
            rb_csh_field t_[4] = { a, b, c, d }; \
            for (int k_ = 0; k_ < 4; k_++) { f[k_] = t_[k_]; } } while (0)
#define CSH_F(chg_, ent_, exi_) ((rb_csh_field){ (chg_), (ent_), (exi_) })

        /* success: every field stored, every exit non-NULL, CS returns 0 */
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O));
        ck(rb_csh_stage(1, 0, f) == RB_CSH_S_OK,
           "success: all four stored and non-NULL, return 0, is OK");

        /* G1: the DMM returned NULL over a NULL entry (chg 0), or over garbage */
        CSH_SET(CSH_F(0,N,N), CSH_F(0,N,N), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G1,
           "bail at G1: +0x78f8 NULL over NULL, later fields unreached");
        CSH_SET(CSH_F(1,O,N), CSH_F(0,N,N), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G1,
           "bail at G1: +0x78f8 changed to NULL, later fields unreached");

        /* G2: RegisterAccess NULL, after a non-NULL DMM store */
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,N), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G2,
           "bail at G2: +0x78f0 NULL, DMM stored non-NULL, later unreached");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,O,N), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G2,
           "bail at G2: +0x78f0 changed to NULL from a garbage entry");

        /* G3: BiosParser NULL, after two non-NULL stores */
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G3,
           "bail at G3: +0x7908 NULL after two non-NULL stores");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G3,
           "bail at G3: +0x7908 NULL over NULL (chg 0), later unreached");

        /* G4: AsicInfo NULL, after three non-NULL stores */
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,O,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G4,
           "bail at G4: +0x7900 changed to NULL after three non-NULL stores");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G4,
           "bail at G4: +0x7900 NULL over NULL (chg 0)");

        /* CONTAMINATED: the states the path cannot produce */
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_CONTAM,
           "ccsRet nonzero but all four changed and non-NULL is CONTAMINATED");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,N));
        ck(rb_csh_stage(1, 0, f) == RB_CSH_S_CONTAM,
           "ccsRet 0 with a NULL exit is CONTAMINATED: success has no NULL");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(0,O,O));
        ck(rb_csh_stage(1, 0, f) == RB_CSH_S_CONTAM,
           "success with an unchanged last field is CONTAMINATED (a fresh "
           "allocation cannot equal its entry)");
        CSH_SET(CSH_F(0,O,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O));
        ck(rb_csh_stage(1, 0, f) == RB_CSH_S_CONTAM,
           "a later field changed while +0x78f8 did not is CONTAMINATED");
        CSH_SET(CSH_F(0,O,O), CSH_F(0,N,N), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_CONTAM,
           "bail with an unchanged +0x78f8 that is non-NULL and no changed "
           "field is CONTAMINATED: a bail needs a NULL store");
        CSH_SET(CSH_F(1,N,O), CSH_F(0,N,N), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_G2,
           "bail with a NULL that is unchanged at +0x78f0 (NULL over NULL) is G2");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,N), CSH_F(1,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_CONTAM,
           "a field changed after the first NULL exit is CONTAMINATED");
        CSH_SET(CSH_F(0,O,O), CSH_F(0,N,N), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_CONTAM,
           "an unchanged non-NULL +0x78f8 before a NULL +0x78f0 is CONTAMINATED: "
           "the earlier store must have happened to reach G2");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O));
        ck(rb_csh_stage(1, 0xE00002BCu, f) == RB_CSH_S_CONTAM,
           "a CoreServices return that is neither 0 nor the bail code is CONTAMINATED");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,O,N));
        ck(rb_csh_stage(1, 0xE00002BCu, f) == RB_CSH_S_CONTAM,
           "a G4 bail carrying the createLinks code is CONTAMINATED: CS only returns the bail constant");

        /* REFUSED: a reached field holds a non-pointer; the stage is not named */
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,R), CSH_F(1,N,O), CSH_F(1,N,O));
        ck(rb_csh_stage(1, 0, f) == RB_CSH_S_REFUSED,
           "success with a refused (non-pointer) exit is REFUSED, not OK");
        CSH_SET(CSH_F(1,N,R), CSH_F(1,N,N), CSH_F(0,N,N), CSH_F(0,N,N));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_REFUSED,
           "a refused exit before the NULL is REFUSED, not G2");

        /* NOTREAD: the entry/exit reads are not both present */
        CSH_SET(CSH_F(0,O,X), CSH_F(0,O,X), CSH_F(0,O,X), CSH_F(0,O,X));
        ck(rb_csh_stage(1, 0, f) == RB_CSH_S_NOTRET,
           "all four exit reads not run is NOTRET (CS entered, not returned)");
        CSH_SET(CSH_F(1,X,O), CSH_F(1,X,O), CSH_F(1,X,O), CSH_F(1,X,O));
        ck(rb_csh_stage(1, 0, f) == RB_CSH_S_CONTAM,
           "an entry read not run with the exit read run is CONTAMINATED");
        CSH_SET(CSH_F(1,N,O), CSH_F(1,N,O), CSH_F(1,N,N), CSH_F(0,X,X));
        ck(rb_csh_stage(1, BAIL, f) == RB_CSH_S_CONTAM,
           "a partial exit read (one NOTREAD) is CONTAMINATED: the exit reads are one block");

        /* controller `this` not a heap object */
        CSH_SET(CSH_F(0,X,X), CSH_F(0,X,X), CSH_F(0,X,X), CSH_F(0,X,X));
        ck(rb_csh_stage(0, 0, f) == RB_CSH_S_CTL_REFUSED,
           "a controller that fails the heap bound is CTL_REFUSED");
#undef CSH_F
#undef CSH_SET
    }
    {
        /* the classes: NULL, a kalloc pointer, and two refusals */
        ck(rb_csh_class(0) == RB_CSH_C_NULL, "zero is NULL");
        ck(rb_csh_class(0xffffff8000000000ULL) == RB_CSH_C_OK,
           "the kalloc floor is an OK pointer");
        ck(rb_csh_class(0xffffff8000000008ULL) == RB_CSH_C_OK,
           "an aligned kalloc pointer is OK");
        ck(rb_csh_class(0xffffff7ffffffff8ULL) == RB_CSH_C_REFUSED,
           "a value just below the kalloc floor is REFUSED, not OK (rule 19)");
        ck(rb_csh_class(0xffffff7f80000000ULL) == RB_CSH_C_REFUSED,
           "a kext text address is REFUSED");
        ck(rb_csh_class(0xffffff8000000004ULL) == RB_CSH_C_REFUSED,
           "a misaligned pointer is REFUSED");
        ck(rb_csh_class(1ULL) == RB_CSH_C_REFUSED, "a small non-zero value is REFUSED");
    }
    {
        ck(RB_CSH_ST(RB_CSH_C_OK, RB_CSH_C_NULL) == 9u,
           "st packs entry * 4 + exit: OK/NULL is 9");
        ck(RB_CSH_ST(RB_CSH_C_NOTREAD, RB_CSH_C_NOTREAD) == 0u,
           "the seed 0 is NOTREAD/NOTREAD");
        ck(RB_CSH_OFF_F8 == 0x78f8ULL && RB_CSH_OFF_F0 == 0x78f0ULL &&
           RB_CSH_OFF_G8 == 0x7908ULL && RB_CSH_OFF_G0 == 0x7900ULL,
           "the four field offsets are the ones the disassembly stores to");
    }
    {
        const uint32_t codes[] = {
            RB_CSH_S_UNSET, RB_CSH_S_NOTRET, RB_CSH_S_CTL_REFUSED, RB_CSH_S_OK,
            RB_CSH_S_G1, RB_CSH_S_G2, RB_CSH_S_G3, RB_CSH_S_G4,
            RB_CSH_S_REFUSED, RB_CSH_S_CONTAM,
        };
        int distinct = 1;
        for (unsigned i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
            for (unsigned j = i + 1; j < sizeof(codes) / sizeof(codes[0]); j++) {
                if (codes[i] == codes[j]) { distinct = 0; }
            }
        }
        ck(distinct, "csh_stage codes are distinct");
    }

    /* 3ext-i: populateMemoryConfig APU fallback decision (I1-I7). */
    {
        uint32_t mt = 99u, mw = 99u;
        /* I1: original succeeded -> ORIG_OK, outputs cleared */
        ck(rb_csi_decide(1, 1, 0u, 6u, 256u, &mt, &mw) == RB_CSI_V_ORIG_OK &&
           mt == 0u && mw == 0u,
           "original 0 returns ORIG_OK without patching (I1)");
        /* I2: disarmed -> DISARMED even on 0xE00002BC with 0/0 */
        ck(rb_csi_decide(0, 1, RB_CSI_IORET_ERR, 0u, 0u, &mt, &mw) == RB_CSI_V_DISARMED &&
           mt == 0u && mw == 0u,
           "disarmed hook preserves error (I2)");
        /* I3: bad pointer -> PTR_REFUSED */
        ck(rb_csi_decide(1, 0, RB_CSI_IORET_ERR, 0u, 0u, &mt, &mw) == RB_CSI_V_PTR_REFUSED &&
           mt == 0u && mw == 0u,
           "refused pointer must never write (I3)");
        /* I4: unexpected error code -> UNEXP_ERR */
        ck(rb_csi_decide(1, 1, 0xE00002C9u, 0u, 0u, &mt, &mw) == RB_CSI_V_UNEXP_ERR &&
           mt == 0u && mw == 0u,
           "error other than 0xE00002BC is not patched (I4)");
        /* I5: 0xE00002BC while both fields non-zero -> CONTAM */
        ck(rb_csi_decide(1, 1, RB_CSI_IORET_ERR, 6u, 256u, &mt, &mw) == RB_CSI_V_CONTAM &&
           mt == 0u && mw == 0u,
           "0xE00002BC with both VBIOS fields non-zero is CONTAM (I5)");
        /* I6/I7: both zero -> DDR4 (4) + 128-bit */
        ck(rb_csi_decide(1, 1, RB_CSI_IORET_ERR, 0u, 0u, &mt, &mw) == RB_CSI_V_PATCHED &&
           mt == RB_CSI_FALLBACK_MTYPE && mw == RB_CSI_FALLBACK_MWIDTH,
           "both 0 -> DDR4 (4) and 128-bit (I6/I7)");
        /* I6: preserve real non-zero memType when only memWidth is 0 */
        ck(rb_csi_decide(1, 1, RB_CSI_IORET_ERR, 6u, 0u, &mt, &mw) == RB_CSI_V_PATCHED &&
           mt == 6u && mw == RB_CSI_FALLBACK_MWIDTH,
           "non-zero memType preserved when only width is 0 (I6)");
        /* I7: preserve real non-zero memWidth when only memType is 0 */
        ck(rb_csi_decide(1, 1, RB_CSI_IORET_ERR, 0u, 256u, &mt, &mw) == RB_CSI_V_PATCHED &&
           mt == RB_CSI_FALLBACK_MTYPE && mw == 256u,
           "non-zero memWidth preserved when only type is 0 (I7)");
        /* Pin offsets and distinct verdict codes */
        ck(RB_CSI_OFF_BIOS == 0x38ULL && RB_CSI_OFF_MTYPE == 0x130ULL &&
           RB_CSI_OFF_MWIDTH == 0x134ULL &&
           RB_CSI_BIOS_OFF_MTYPE == 0x10058ULL &&
           RB_CSI_BIOS_OFF_MWIDTH == 0x1005cULL,
           "3ext-i offsets match disassembly of populateMemoryConfig / BiosParserHelper");
        const uint32_t vc[] = {
            RB_CSI_V_UNSET, RB_CSI_V_ORIG_OK, RB_CSI_V_DISARMED,
            RB_CSI_V_PTR_REFUSED, RB_CSI_V_UNEXP_ERR, RB_CSI_V_CONTAM,
            RB_CSI_V_PATCHED,
        };
        int vdist = 1;
        for (unsigned i = 0; i < sizeof(vc) / sizeof(vc[0]); i++) {
            for (unsigned j = i + 1; j < sizeof(vc) / sizeof(vc[0]); j++) {
                if (vc[i] == vc[j]) { vdist = 0; }
            }
        }
        ck(vdist, "csi_verdict codes are distinct");
    }

    /* 3ext-j: AtomBIOS initDataTables non-fatal bail patch decision (J1-J6). */
    {
        static const uint8_t pat[RB_CSJ_PAT_LEN] = {
            0x48, 0x89, 0x83, 0x80, 0x00, 0x00, 0x00, 0x48,
            0x85, 0xc0, 0x0f, 0x84, 0xb9, 0x00, 0x00, 0x00,
        };
        uint8_t badpat[RB_CSJ_PAT_LEN];
        memcpy(badpat, pat, RB_CSJ_PAT_LEN);
        badpat[12] ^= 0x01;
        ck(rb_csj_match_site(pat, pat, RB_CSJ_PAT_LEN) == 1u,
           "exact 16-byte pattern matches");
        ck(rb_csj_match_site(NULL, pat, RB_CSJ_PAT_LEN) == 0u &&
           rb_csj_match_site(pat, NULL, RB_CSJ_PAT_LEN) == 0u &&
           rb_csj_match_site(pat, pat, 15u) == 0u,
           "NULL or wrong-length site refused (J1)");
        ck(rb_csj_match_site(badpat, pat, RB_CSJ_PAT_LEN) == 0u,
           "single-byte mismatch refused (J2)");

        ck(rb_csj_decide(0, 1, 1, RB_CSJ_FULL_MASK) == RB_CSJ_V_DISARMED,
           "disarmed refuses (J3)");
        ck(rb_csj_decide(1, 0, 1, RB_CSJ_FULL_MASK) == RB_CSJ_V_OS_UNMEASURED,
           "unmeasured OS refuses (J4)");
        ck(rb_csj_decide(1, 1, 0, RB_CSJ_FULL_MASK) == RB_CSJ_V_SYM_FAILED,
           "unresolved anchor symbol refuses (J5)");
        ck(rb_csj_decide(1, 1, 1, 0x3u) == RB_CSJ_V_MISMATCH &&
           rb_csj_decide(1, 1, 1, 0x5u) == RB_CSJ_V_MISMATCH &&
           rb_csj_decide(1, 1, 1, 0x6u) == RB_CSJ_V_MISMATCH &&
           rb_csj_decide(1, 1, 1, 0x0u) == RB_CSJ_V_MISMATCH,
           "partial match refuses all-or-nothing (J6)");
        ck(rb_csj_decide(1, 1, 1, RB_CSJ_FULL_MASK) == RB_CSJ_V_PATCHED,
           "all 3 sites matched + armed + measured OS -> PATCHED");
        ck(RB_CSJ_DELTA_SMU == 0xb68ULL && RB_CSJ_DELTA_PSP == 0xb89ULL &&
           RB_CSJ_DELTA_VRAM == 0xbaaULL &&
           RB_CSJ_NOP_OFF + RB_CSJ_NOP_LEN == RB_CSJ_PAT_LEN,
           "3ext-j deltas and NOP window match 25G342 disassembly");
    }

    /* 3ext-k: PowerPlay Safe-Mode skip, doGPUPanic shield, powerUp() localizer (K1-K15). */
    {
        uint32_t retOut = 0x12345678u;
        ck(rb_csk_ppl_decide(0u, &retOut) == RB_CSK_PPL_DISARMED && retOut == 0u,
           "disarmed ppl hook returns DISARMED and clears retOut (K1)");
        ck(rb_csk_ppl_decide(1u, &retOut) == RB_CSK_PPL_SKIPPED &&
           retOut == RB_CSK_IORET_UNSUP && retOut == 0xE00002C7u,
           "armed ppl hook returns SKIPPED with 0xE00002C7 (K2)");
        ck(rb_csk_ppl_decide(1u, NULL) == RB_CSK_PPL_SKIPPED &&
           rb_csk_ppl_decide(0u, NULL) == RB_CSK_PPL_DISARMED,
           "ppl_decide tolerates NULL retOut");

        ck(rb_csk_gpup_decide(0u, 1u) == RB_CSK_GPUP_DISARMED &&
           rb_csk_gpup_decide(0u, 0u) == RB_CSK_GPUP_DISARMED,
           "disarmed panic shield returns DISARMED (K3)");
        ck(rb_csk_gpup_decide(1u, 0u) == RB_CSK_GPUP_FAILED,
           "armed but unrouted panic shield returns FAILED (K4)");
        ck(rb_csk_gpup_decide(1u, 1u) == RB_CSK_GPUP_ACTIVE,
           "armed and routed panic shield returns ACTIVE");

        /* K5: NULL and unrouted */
        ck(rb_csk_stage_verdict(NULL) == RB_CSK_S_UNROUTED,
           "NULL stage counts -> UNROUTED (K5)");
        {
            rb_csk_counts c = {0};
            c.puE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_UNROUTED,
               "routed=0 ignores counts -> UNROUTED (K5)");
        }

        /* K6: each done > calls individually */
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.puD = 2u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "puD > puE -> CONTAM (K6)");
        }
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.dalpuE = 1u; c.dalpuD = 2u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "dalpuD > dalpuE -> CONTAM (K6)");
        }
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.dalpuE = 1u; c.dalpuD = 1u; c.detE = 1u; c.detD = 2u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "detD > detE -> CONTAM (K6)");
        }
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.dalpuE = 1u; c.dalpuD = 1u;
            c.detE = 1u; c.detD = 1u; c.bootE = 1u; c.bootD = 2u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "bootD > bootE -> CONTAM (K6)");
        }
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.dalpuE = 1u; c.dalpuD = 1u;
            c.detE = 1u; c.detD = 1u; c.bootE = 1u; c.bootD = 1u;
            c.agdcE = 1u; c.agdcD = 2u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "agdcD > agdcE -> CONTAM (K6)");
        }

        /* K7-K10: out-of-order stage entries */
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.dalpuE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "dalpuE without puE -> CONTAM (K7)");
        }
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.detE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "detE without dalpuD -> CONTAM (K8)");
        }
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.dalpuE = 1u; c.dalpuD = 1u; c.bootE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "bootE without detD -> CONTAM (K9)");
        }
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.dalpuE = 1u; c.dalpuD = 1u;
            c.detE = 1u; c.detD = 1u; c.agdcE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM, "agdcE without bootD -> CONTAM (K10)");
        }

        /* K11: det entered despite non-zero dalpuRet */
        {
            rb_csk_counts c = {0};
            c.routed = 1u; c.puE = 1u; c.dalpuE = 1u; c.dalpuD = 1u;
            c.dalpuRet = 0xE00002BCu; c.detE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM,
               "detE after non-zero dalpuRet -> CONTAM (K11)");
        }

        /* Progression states (K12-K15) */
        {
            rb_csk_counts c = {0};
            c.routed = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_NOT_RUN, "puE=0 -> NOT_RUN");

            c.puE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_PRE_DAL_HUNG,
               "puE=1 puD=0 dalpuE=0 -> PRE_DAL_HUNG (K12)");
            c.puD = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_PRE_DAL_BAIL,
               "puE=1 puD=1 dalpuE=0 -> PRE_DAL_BAIL (K12)");

            c.puD = 0u; c.dalpuE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_DAL_HUNG,
               "dalpuE=1 dalpuD=0 -> DAL_HUNG (K13)");

            c.dalpuD = 1u; c.dalpuRet = 0xE00002BCu;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_DAL_FAIL,
               "dalpuRet != 0 -> DAL_FAIL (K14)");

            c.dalpuRet = 0u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_MID_HUNG,
               "dalpu OK, detE=0, pu still inside -> MID_HUNG");
            c.puD = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_MID_BAIL,
               "dalpu OK, detE=0, pu returned -> MID_BAIL");

            c.puD = 0u; c.detE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_DET_HUNG,
               "detE=1 detD=0 -> DET_HUNG");
            c.detD = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_DET_HUNG,
               "detD=1 bootE=0 while pu still running -> DET_HUNG");
            c.puD = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM,
               "detD=1 bootE=0 after pu returned -> CONTAM");

            c.puD = 0u; c.bootE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_BOOT_HUNG,
               "bootE=1 bootD=0 -> BOOT_HUNG");
            c.bootD = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_BOOT_HUNG,
               "bootD=1 agdcE=0 while pu still running -> BOOT_HUNG");
            c.puD = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_CONTAM,
               "bootD=1 agdcE=0 after pu returned -> CONTAM");

            c.puD = 0u; c.agdcE = 1u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_AGDC_HUNG,
               "agdcE=1 agdcD=0 -> AGDC_HUNG");
            c.agdcD = 1u; c.agdcRet = 0xE00002BCu;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_AGDC_FAIL,
               "agdcRet != 0 -> AGDC_FAIL (K15)");

            c.agdcRet = 0u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_POST_AGDC,
               "agdcRet=0 while puD=0 -> POST_AGDC");
            c.puD = 1u; c.puRet = 0xE00002BCu;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_POST_AGDC,
               "agdcRet=0 with non-zero puRet -> POST_AGDC");

            c.puRet = 0u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_OK,
               "all stages succeeded -> OK");
            c.puE = 5u; c.puD = 5u;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_OK,
               "multi-FB subsequent powerUp calls preserve OK");
        }

        /* Code distinctness checks */
        {
            const uint32_t pplc[] = { RB_CSK_PPL_UNSET, RB_CSK_PPL_DISARMED, RB_CSK_PPL_SKIPPED };
            const uint32_t gpupc[] = { RB_CSK_GPUP_UNSET, RB_CSK_GPUP_DISARMED, RB_CSK_GPUP_ACTIVE, RB_CSK_GPUP_FAILED };
            const uint32_t sc[] = {
                RB_CSK_S_UNROUTED, RB_CSK_S_CONTAM, RB_CSK_S_NOT_RUN,
                RB_CSK_S_PRE_DAL_HUNG, RB_CSK_S_PRE_DAL_BAIL,
                RB_CSK_S_DAL_HUNG, RB_CSK_S_DAL_FAIL,
                RB_CSK_S_MID_HUNG, RB_CSK_S_MID_BAIL,
                RB_CSK_S_DET_HUNG, RB_CSK_S_BOOT_HUNG,
                RB_CSK_S_AGDC_HUNG, RB_CSK_S_AGDC_FAIL,
                RB_CSK_S_OK, RB_CSK_S_POST_AGDC,
            };
            int ok = 1;
            for (unsigned i = 0; i < sizeof(pplc) / sizeof(pplc[0]); i++)
                for (unsigned j = i + 1; j < sizeof(pplc) / sizeof(pplc[0]); j++)
                    if (pplc[i] == pplc[j]) { ok = 0; }
            for (unsigned i = 0; i < sizeof(gpupc) / sizeof(gpupc[0]); i++)
                for (unsigned j = i + 1; j < sizeof(gpupc) / sizeof(gpupc[0]); j++)
                    if (gpupc[i] == gpupc[j]) { ok = 0; }
            for (unsigned i = 0; i < sizeof(sc) / sizeof(sc[0]); i++)
                for (unsigned j = i + 1; j < sizeof(sc) / sizeof(sc[0]); j++)
                    if (sc[i] == sc[j]) { ok = 0; }
            ck(ok, "3ext-k verdict code sets are distinct");
        }
    }

    /* nopu: AmdDalHelper::powerUp refusal (-rbgpudalnopu). Guards N1-N4 in
     * rb_csvstages.h. Every refusal must leave retOut 0 and must NOT be ARMED. */
    {
        const uint64_t textIn  = RB_CSG_TEXT_FLOOR + 0x1000ULL;  /* kext text */
        const uint64_t heapIn  = RB_CSG_HEAP_FLOOR + 0x1000ULL;  /* kalloc    */
        uint32_t r;

        /* Band edges of rb_csk_fn_ok (rule 19: a range, not a NULL test). */
        ck(rb_csk_fn_ok(RB_CSG_TEXT_FLOOR) == 1u,
           "text band accepts its lower edge");
        ck(rb_csk_fn_ok(RB_CSG_TEXT_FLOOR - 1u) == 0u,
           "text band refuses one byte below its lower edge");
        ck(rb_csk_fn_ok(RB_CSG_HEAP_FLOOR - 1u) == 1u,
           "text band accepts the last byte below the kalloc floor");
        ck(rb_csk_fn_ok(RB_CSG_HEAP_FLOOR) == 0u,
           "text band refuses the kalloc floor (N3 upper bound)");
        ck(rb_csk_fn_ok(0u) == 0u,
           "text band refuses NULL (N3 lower bound, rule 19)");
        ck(rb_csk_fn_ok(heapIn) == 0u,
           "text band refuses a kalloc address as a function");

        /* N1: the arm is checked first. Disarmed is DISARMED whatever else holds. */
        r = 0x12345678u;
        ck(rb_csk_nopu_decide(0u, 1u, textIn, &r) == RB_CSK_NOPU_DISARMED && r == 0u,
           "disarmed nopu returns DISARMED and clears retOut (N1)");
        ck(rb_csk_nopu_decide(0u, 0u, 0u, NULL) == RB_CSK_NOPU_DISARMED,
           "disarmed beats no hook and NULL original (N1 precedes N2, N3)");

        /* N2: an armed decision with no route refuses, and does not reach N3. */
        r = 0x12345678u;
        ck(rb_csk_nopu_decide(1u, 0u, textIn, &r) == RB_CSK_NOPU_NO_HOOK && r == 0u,
           "armed, no route, valid original -> NO_HOOK (N2)");
        ck(rb_csk_nopu_decide(1u, 0u, 0u, NULL) == RB_CSK_NOPU_NO_HOOK,
           "armed, no route, NULL original -> NO_HOOK, not NO_ORIG (N2 before N3)");

        /* N3: an armed, routed decision with an unusable original refuses. */
        r = 0x12345678u;
        ck(rb_csk_nopu_decide(1u, 1u, 0u, &r) == RB_CSK_NOPU_NO_ORIG && r == 0u,
           "armed, routed, NULL original -> NO_ORIG, retOut 0 (N3 lower bound)");
        ck(rb_csk_nopu_decide(1u, 1u, RB_CSG_TEXT_FLOOR - 8u, &r) == RB_CSK_NOPU_NO_ORIG && r == 0u,
           "original just below the text band -> NO_ORIG (N3 lower bound)");
        ck(rb_csk_nopu_decide(1u, 1u, heapIn, &r) == RB_CSK_NOPU_NO_ORIG && r == 0u,
           "original on the kalloc side of the band -> NO_ORIG (N3 upper bound)");
        ck(rb_csk_nopu_decide(1u, 1u, RB_CSG_HEAP_FLOOR, &r) == RB_CSK_NOPU_NO_ORIG && r == 0u,
           "original at the kalloc floor -> NO_ORIG (N3 upper bound, edge)");
        ck(rb_csk_nopu_decide(1u, 1u, 0x1000u, &r) == RB_CSK_NOPU_NO_ORIG && r == 0u,
           "user-space address as the original -> NO_ORIG (N3)");

        /* N4: the one state that skips, and the status it returns. */
        r = 0x12345678u;
        ck(rb_csk_nopu_decide(1u, 1u, textIn, &r) == RB_CSK_NOPU_ARMED && r == 0xE00002C7u,
           "armed, routed, usable original -> ARMED with 0xE00002C7 (N4)");
        ck(rb_csk_nopu_decide(1u, 1u, textIn, NULL) == RB_CSK_NOPU_ARMED,
           "ARMED tolerates NULL retOut (N4)");
        ck(RB_CSK_IORET_UNSUP == 0xE00002C7u,
           "the skip status is kIOReturnUnsupported");

        /* The booking the hook makes on a skip (dalpu entered and returned with
         * the failure status) must read as DAL_FAIL, not as a hang or a contradiction. */
        {
            rb_csk_counts c = {0};
            c.routed = 1u;
            c.puE = 1u; c.puD = 1u; c.puRet = 0u;
            c.dalpuE = 1u; c.dalpuD = 1u; c.dalpuRet = RB_CSK_IORET_UNSUP;
            ck(rb_csk_stage_verdict(&c) == RB_CSK_S_DAL_FAIL,
               "skipped dalpu booked as entered and returned reads DAL_FAIL (K14)");
        }

        /* Code distinctness: a refusal that shares a code with ARMED would look like a skip. */
        {
            const uint32_t nc[] = {
                RB_CSK_NOPU_UNSET, RB_CSK_NOPU_DISARMED, RB_CSK_NOPU_ARMED,
                RB_CSK_NOPU_NO_HOOK, RB_CSK_NOPU_NO_ORIG,
            };
            int ok = 1;
            for (unsigned i = 0; i < sizeof(nc) / sizeof(nc[0]); i++)
                for (unsigned j = i + 1; j < sizeof(nc) / sizeof(nc[0]); j++)
                    if (nc[i] == nc[j]) { ok = 0; }
            ck(ok, "nopu decision codes are distinct");
        }
    }

    if (fails == 0) { printf("csvstages: ok\n"); }
    return fails;
}
