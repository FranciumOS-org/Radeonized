/* rb_csvstages.h - which stage of Navi21's createControllerServices stopped
 * before createLinks (3ext-f).
 *
 * READ-ONLY. No setter here and no write anywhere in the path it instruments.
 * The kext counts entries and NULL returns; this file turns those counts into
 * one verdict.
 *
 * WHY THIS EXISTS. 3ext-e's boot read: AmdRadeonController::start returned
 * TRUE, and createLinks recorded ZERO calls. Static reading (3ext-f) showed
 * that start returns TRUE on nearly every bail (only B1 and B2 return FALSE),
 * so TRUE says nothing about whether createControllerServices ran. Before
 * createLinks, Navi21's override makes five creator calls, each of which bails
 * to 0xE00002C9 on NULL, and start has four more upstream creators (logger,
 * feature manager, MCIL helper) plus two unrouted windows. The verdict must
 * name which one, from counts, in one boot.
 *
 * THE ORDER OF THE STAGES (from the 3ext-f disassembly, 25G342):
 *
 *   start (AmdRadeonController::start, base class):
 *     createAmdLogger                      -> NULL bails, returns TRUE
 *     createFeatureManager                 -> NULL bails, returns TRUE
 *     [unrouted: populateDeviceInfo, CoreServices vcall 0xa78, 0x118 vcall]
 *     createMCILHelper                     -> NULL bails, returns TRUE
 *     [unrouted: readProjectName, vcall 0x120]
 *     createControllerServices (vcall 0xa90)
 *       Navi21 override:
 *         createGpuStatusMonitor           -> NULL bails to 0xE00002C9
 *         createBootModeParser             -> NULL bails
 *         createPowerPlayHelper            -> NULL bails
 *         createDalHelper                  -> NULL bails
 *         createCursor x 6 (i = 0..5)      -> NULL bails
 *         createLinks                      (3ext-e's route)
 *
 * Every stage after the first is reachable ONLY through the stage before it,
 * which is what makes the chain checks below meaningful (rule 39: a count that
 * cannot happen under the path is a contradiction, not a finding).
 *
 * COUNTING CONVENTION. `*E` is ENTRIES, incremented before the original runs,
 * so a boot that wedges inside a stage reads as entered-not-returned rather
 * than as never called (rule 14). `*N` is NULL RETURNS, recorded after the
 * original returns. `csDone` counts returns from createControllerServices, so
 * `csRet` is a return value only when `csDone` is non-zero: an unset csRet is
 * otherwise indistinguishable from success.
 *
 * 3ext-g: THE WINDOW BETWEEN createFeatureManager AND createMCILHelper, NARROWED.
 * Boot 640 read csv_mcil 0 with both upstream creators clean, so the abort is in
 * base start's three guards in that window (build/re/3ext-f-createlinks-xref.md,
 * section 6, B6-B8). Measured now, in the same file's counters:
 *
 *   populateDeviceInfo (base, direct call)      csg_pdi / csg_pdidone / csg_pdiret
 *     bf9f79e  je -> success; nonzero bails (B6)
 *   createControllerCoreServices (Navi21, vcall 0xa78)
 *                                               csg_ccs / csg_ccsdone / csg_ccsret
 *     bf9f93d  je -> success; nonzero bails (B7)
 *   the 0x118 check (B8). NOT A FIELD OF THIS: bf9f9ab loads 0x78f8(%rbx), then
 *     calls slot 0x118 of THAT OBJECT. The object is written by the Navi21
 *     CoreServices at bf5e6f3 (createDeviceMemoryManager). Its return value is
 *     not measured: no routed function, no return to read. What is measured is
 *     the object pointer and its vtable slot, read through bounds checks.
 *
 * Between CoreServices returning zero and createMCILHelper there is NO code
 * but the 0x118 vcall and its guard (bf9f93d -> bf9f9ab -> bf9f9bd -> bf9fa23),
 * so `ccsRet == 0` with MCIL never entered is the B8 reading, not a
 * contradiction. A contradiction is `ccsRet != 0` with MCIL entered.
 *
 * WHAT IS NOT MEASURED. readProjectName / the 0x120 vcall, and the 0x118
 * call's return value. A verdict naming those names a WINDOW, not a function.
 */
#ifndef RB_CSVSTAGES_H
#define RB_CSVSTAGES_H

#include <stdint.h>

/* Kernel pointer floors, the same two rb_fbstubs.h uses (rule 19). A heap
 * object is bounded BELOW by the kalloc floor. A kext vtable is bounded to the
 * band [kext floor, kalloc floor): the inverse of the text check's sense, since
 * a heap value must be above the floor and a text value below it. There is no
 * established ceiling for kalloc'd memory, so none is applied. */
#define RB_CSG_HEAP_FLOOR   0xffffff8000000000ULL
#define RB_CSG_TEXT_FLOOR   0xffffff7f80000000ULL
/* The vcall at bf9f9b5 is `callq *0x118(%rax)` on the object at +0x78f8. */
#define RB_CSG_F118_SLOT    0x118ULL
#define RB_CSG_OBJ_OFFSET   0x78f8ULL

/* csg_f118st: what the 0x118 read reached. Each value is distinct from every
 * valid pointer, and a refusal also publishes the raw value it refused. */
#define RB_CSG_ST_NOTREAD      0u  /* the read never ran (CoreServices not returned) */
#define RB_CSG_ST_OK           1u  /* slot value read and published                  */
#define RB_CSG_ST_OBJ_NULL     2u  /* the object pointer at +0x78f8 is NULL          */
#define RB_CSG_ST_OBJ_REFUSED  3u  /* object pointer below the kalloc floor          */
#define RB_CSG_ST_VT_REFUSED   4u  /* vtable pointer outside the kext band          */

/* rb_csg_heap_ok: a kalloc'd object pointer. Bounded below only (see above). */
static inline int rb_csg_heap_ok(uint64_t v) {
    return v >= RB_CSG_HEAP_FLOOR && (v & 7u) == 0u;
}
/* rb_csg_vtable_ok: a kext vtable. The whole slot must sit inside the band, so
 * `vt + 0x118 + 7` is checked as well as `vt`: a vtable at the top of the band
 * would otherwise read its slot across the kalloc floor. */
static inline int rb_csg_vtable_ok(uint64_t vt) {
    return vt >= RB_CSG_TEXT_FLOOR
        && vt < RB_CSG_HEAP_FLOOR
        && (vt & 7u) == 0u
        && vt + RB_CSG_F118_SLOT + 7u < RB_CSG_HEAP_FLOOR;
}

/* Every bail in Navi21's createControllerServices returns this, because r14d
 * is loaded with it before the first guard (bf5e7fa). createLinks's own
 * failure is a different code (0xE00002BC), so a NULL creator with any other
 * CS return is a contradiction. */
#define RB_CSV_IORET_BAIL   0xE00002C9u
/* The cursor loop bound: `cmpq $6` at bf5e860. */
#define RB_CSV_CURSOR_N     6u

/* ---- verdicts: codes, not bools (rule 14). Ordered by what must be known
 * first. CONTAMINATED is checked before any finding (310's lesson). */
#define RB_CSV_V_UNROUTED        0u  /* a route refused: nothing here is a reading */
#define RB_CSV_V_NOT_RUN         1u  /* start never reached the logger            */
#define RB_CSV_V_LOG_NULL        2u  /* createAmdLogger returned NULL            */
#define RB_CSV_V_FM_NULL         3u  /* createFeatureManager returned NULL      */
#define RB_CSV_V_MCIL_NULL       4u  /* createMCILHelper returned NULL          */
#define RB_CSV_V_MCIL_NOT_RUN    5u  /* upstream clean, MCIL never entered: the
                                        abort is in the unrouted window before it
                                        (populateDeviceInfo, CoreServices, 0x118) */
#define RB_CSV_V_CS_NOT_RUN      6u  /* MCIL entered and clean, CS never entered:
                                        the abort is in the unrouted window
                                        between them (readProjectName, 0x120)  */
#define RB_CSV_V_GSM_NULL        7u  /* createGpuStatusMonitor returned NULL    */
#define RB_CSV_V_BMP_NULL        8u  /* createBootModeParser returned NULL      */
#define RB_CSV_V_PPL_NULL        9u  /* createPowerPlayHelper returned NULL    */
#define RB_CSV_V_DAL_NULL       10u  /* createDalHelper returned NULL          */
#define RB_CSV_V_CUR_NULL       11u  /* a createCursor returned NULL          */
#define RB_CSV_V_CS_NOT_RETURNED 12u /* CS entered and has not returned: a
                                        wedge or a stage still in progress      */
#define RB_CSV_V_CS_BAILED      13u  /* every creator clean, CS returned non-zero */
#define RB_CSV_V_NOTHING        14u  /* every creator clean, CS returned zero   */
#define RB_CSV_V_CONTAMINATED   15u  /* the counts contradict the path          */
/* 3ext-g: the three windows of base start between createFeatureManager and
 * createMCILHelper. Reached only when csgRouted is 1; with it 0, the window
 * answers 5 as before. Each is a stage that was ENTERED or a return that was
 * recorded, so none is a bare "not run" (rule 14). */
#define RB_CSV_V_PDI_NOT_ENTERED 16u /* upstream clean, populateDeviceInfo never
                                        entered. No guard lies between them, so
                                        this is a publish in transit or a path
                                        the disassembly does not show           */
#define RB_CSV_V_PDI_NOT_RETURNED 17u /* populateDeviceInfo entered, no return  */
#define RB_CSV_V_PDI_BAILED      18u /* populateDeviceInfo returned non-zero (B6) */
#define RB_CSV_V_CCS_NOT_ENTERED 19u /* populateDeviceInfo returned zero and the
                                        CoreServices vcall never entered our
                                        hook. No guard lies between them: the
                                        vtable slot went elsewhere, or a publish
                                        is in transit                          */
#define RB_CSV_V_CCS_NOT_RETURNED 20u /* CoreServices entered, no return          */
#define RB_CSV_V_CCS_BAILED      21u /* CoreServices returned non-zero (B7)      */
#define RB_CSV_V_F118_ELIMINATED 22u /* CoreServices returned zero and MCIL never
                                        entered: the 0x118 guard (B8) is the ONLY
                                        code left in the window. Its return is
                                        NOT measured; this is by elimination, and
                                        a wedge inside the 0x118 call publishes
                                        the same state                          */

typedef struct {
    uint32_t routed;      /* 1 = every hook installed, 0 = the route refused */
    uint32_t linkRouted;  /* 1 = 3ext-e's createLinks route is installed     */
    uint32_t csgRouted;   /* 3ext-g: 1 = populateDeviceInfo and CoreServices
                             routes installed. The window verdict and the K
                             contradictions below read only when this is 1  */
    uint32_t pdiE, pdiDone, pdiRet;  /* populateDeviceInfo: entries, returns,
                                        last return (masked to 32 bits)      */
    uint32_t ccsE, ccsDone, ccsRet;  /* createControllerCoreServices (Navi21) */
    uint32_t logE,  logN;     /* createAmdLogger           */
    uint32_t fmE,   fmN;      /* createFeatureManager      */
    uint32_t mcilE, mcilN;    /* createMCILHelper          */
    uint32_t csE,   csDone, csRet; /* createControllerServices */
    uint32_t gsmE,  gsmN;     /* createGpuStatusMonitor    */
    uint32_t bmpE,  bmpN;     /* createBootModeParser      */
    uint32_t pplE,  pplN;     /* createPowerPlayHelper     */
    uint32_t dalE,  dalN;     /* createDalHelper           */
    uint32_t curE,  curN;     /* createCursor              */
    uint32_t linkE;           /* createLinks entries       */
} rb_csv_counts;

/* The window between createFeatureManager and createMCILHelper, for a boot
 * where the 3ext-g routes stand. Called only when no CS-stage counter moved and
 * MCIL was never entered, so every guard tested here is one the path reaches.
 * Each finding is the FIRST guard whose entry or return is missing, in path
 * order. The order matters: a later guard cannot be reached past an earlier
 * one, so reporting the later one would name a window that was never open. */
static inline uint32_t rb_csv_csg_window(const rb_csv_counts *c) {
    if (c->pdiE == 0u)                  { return RB_CSV_V_PDI_NOT_ENTERED; }   /* W1 */
    if (c->pdiDone == 0u)               { return RB_CSV_V_PDI_NOT_RETURNED; }  /* W2 */
    if (c->pdiRet != 0u)                { return RB_CSV_V_PDI_BAILED; }        /* W3 */
    if (c->ccsE == 0u)                  { return RB_CSV_V_CCS_NOT_ENTERED; }   /* W4 */
    if (c->ccsDone == 0u)               { return RB_CSV_V_CCS_NOT_RETURNED; }  /* W5 */
    if (c->ccsRet != 0u)                { return RB_CSV_V_CCS_BAILED; }        /* W6 */
    return RB_CSV_V_F118_ELIMINATED;                                           /* W7 */
}

/* Each guard line carries its tag, so a break-it sweep can remove exactly one
 * (rule 48). Each guard is one line for the same reason. */
static inline uint32_t rb_csv_verdict(const rb_csv_counts *c) {
    const uint32_t nullStages =
        (uint32_t)(c->logN != 0u) + (uint32_t)(c->fmN != 0u) +
        (uint32_t)(c->mcilN != 0u) + (uint32_t)(c->gsmN != 0u) +
        (uint32_t)(c->bmpN != 0u) + (uint32_t)(c->pplN != 0u) +
        (uint32_t)(c->dalN != 0u) + (uint32_t)(c->curN != 0u);
    const uint32_t anyNull = nullStages != 0u;

    if (!c->routed) { return RB_CSV_V_UNROUTED; }                                    /* G1  */
    if (c->logN > c->logE || c->fmN > c->fmE || c->mcilN > c->mcilE || c->gsmN > c->gsmE || c->bmpN > c->bmpE || c->pplN > c->pplE || c->dalN > c->dalE || c->curN > c->curE) { return RB_CSV_V_CONTAMINATED; } /* G2 */
    if (nullStages > 1u) { return RB_CSV_V_CONTAMINATED; }                           /* G3  */
    if (c->fmE + c->logN > c->logE) { return RB_CSV_V_CONTAMINATED; }                /* G4  */
    if (c->mcilE + c->fmN > c->fmE) { return RB_CSV_V_CONTAMINATED; }                /* G5  */
    if (c->csE + c->mcilN > c->mcilE) { return RB_CSV_V_CONTAMINATED; }              /* G6  */
    if (c->gsmE > c->csE) { return RB_CSV_V_CONTAMINATED; }                          /* G7  */
    if (c->bmpE + c->gsmN > c->gsmE) { return RB_CSV_V_CONTAMINATED; }              /* G8  */
    if (c->pplE + c->bmpN > c->bmpE) { return RB_CSV_V_CONTAMINATED; }              /* G9  */
    if (c->dalE + c->pplN > c->pplE) { return RB_CSV_V_CONTAMINATED; }              /* G10 */
    if (c->curE + RB_CSV_CURSOR_N * c->dalN > RB_CSV_CURSOR_N * c->dalE) { return RB_CSV_V_CONTAMINATED; } /* G11 */
    if (c->csDone > c->csE) { return RB_CSV_V_CONTAMINATED; }                        /* G12 */
    if (c->csDone != 0u && c->csRet == 0u && anyNull) { return RB_CSV_V_CONTAMINATED; } /* G13 */
    if (c->linkRouted && c->csDone != 0u && !anyNull && c->linkE == 0u) { return RB_CSV_V_CONTAMINATED; } /* G14 */
    if (c->curN != 0u && c->linkE != 0u) { return RB_CSV_V_CONTAMINATED; }          /* G15 */
    /* 3ext-g contradictions. Every one holds at ANY publish, not only the last:
     * entries are counted before their originals run and returns after, and
     * each hook publishes after its own counter moves. So none can be tripped
     * by a verdict that was published between two stages. Gated on csgRouted
     * because an unrouted counter stays 0, and K5 would then fire on every boot
     * where MCIL ran. */
    if (c->csgRouted && c->pdiDone > c->pdiE) { return RB_CSV_V_CONTAMINATED; }     /* K1 */
    if (c->csgRouted && c->ccsDone > c->ccsE) { return RB_CSV_V_CONTAMINATED; }     /* K2 */
    if (c->csgRouted && c->ccsE != 0u && (c->pdiDone == 0u || c->pdiRet != 0u)) {
        return RB_CSV_V_CONTAMINATED;                                               /* K3 */
    }
    if (c->csgRouted && c->mcilE != 0u && (c->ccsDone == 0u || c->ccsRet != 0u)) {
        return RB_CSV_V_CONTAMINATED;                                               /* K4 */
    }

    if (c->logE == 0u) { return RB_CSV_V_NOT_RUN; }                                  /* G16 */
    if (c->logN != 0u) { return RB_CSV_V_LOG_NULL; }                                 /* G17 */
    if (c->fmN != 0u) { return RB_CSV_V_FM_NULL; }                                   /* G18 */
    if (c->mcilN != 0u) { return RB_CSV_V_MCIL_NULL; }                               /* G19 */
    if (c->csE == 0u && c->mcilE == 0u) {                                            /* G20 */
        return c->csgRouted ? rb_csv_csg_window(c) : RB_CSV_V_MCIL_NOT_RUN;
    }
    if (c->csE == 0u) { return RB_CSV_V_CS_NOT_RUN; }                                /* G21 */
    if (c->gsmN != 0u) { return RB_CSV_V_GSM_NULL; }                                 /* G22 */
    if (c->bmpN != 0u) { return RB_CSV_V_BMP_NULL; }                                 /* G23 */
    if (c->pplN != 0u) { return RB_CSV_V_PPL_NULL; }                                 /* G24 */
    if (c->dalN != 0u) { return RB_CSV_V_DAL_NULL; }                                 /* G25 */
    if (c->curN != 0u) { return RB_CSV_V_CUR_NULL; }                                 /* G26 */
    if (c->csE > c->csDone) { return RB_CSV_V_CS_NOT_RETURNED; }                     /* G27 */
    if (c->csRet != 0u) { return RB_CSV_V_CS_BAILED; }                               /* G28 */
    return RB_CSV_V_NOTHING;
}

#endif /* RB_CSVSTAGES_H */
