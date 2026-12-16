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

/* ===== 3ext-h: the four fields of Navi21's createControllerCoreServices ====
 *
 * The CoreServices bail (csg_ccsret 0xE00002C9, boot 641) has four NULL guards,
 * and its result cannot say which one fired. The fields are stored in this
 * order on the success path, each UNCONDITIONALLY before its guard is tested:
 *
 *   path 0  +0x78f8  createDeviceMemoryManager   G1  bf5e6f3 store, bf5e6fd test
 *   path 1  +0x78f0  createRegisterAccess        G2  bf5e76a store, bf5e774 test
 *   path 2  +0x7908  createBiosParser            G3  bf5e7a3 store, bf5e7ad test
 *   path 3  +0x7900  createAsicInfo              G4  bf5e7b7 store, bf5e7c6 cmov
 *
 * So a field the call REACHED is stored by it, and a bail at guard b leaves
 * every later field unreached. The hook reads the four fields BEFORE the
 * original and AFTER it: the fields are outside initializeInternals' cleared
 * range, so an exit read alone cannot tell a store from pre-existing contents.
 * `chg` (exit != entry) is the store test; the guard tests use the exit value.
 *
 * A field that did NOT change was either not reached or stored the same value.
 * The derivation below resolves that with the path order, and names the
 * states the path cannot produce as CONTAMINATED (rule 20).
 *
 * The field values are only compared and classified, never dereferenced. The
 * controller `this` is the only pointer the hook dereferences, and it is bounded
 * by rb_csg_heap_ok before the first read. */
#define RB_CSH_OFF_F8   0x78f8ULL   /* path 0, G1 */
#define RB_CSH_OFF_F0   0x78f0ULL   /* path 1, G2 */
#define RB_CSH_OFF_G8   0x7908ULL   /* path 2, G3 */
#define RB_CSH_OFF_G0   0x7900ULL   /* path 3, G4 */

/* Per-read class of a field value. Refusal publishes the raw value beside it
 * (the hook does that); the class itself is the code (rule 14). */
#define RB_CSH_C_NOTREAD  0u   /* the read did not run                    */
#define RB_CSH_C_NULL     1u   /* zero: the creator returned NULL         */
#define RB_CSH_C_OK       2u   /* a kalloc'd pointer, 8-aligned           */
#define RB_CSH_C_REFUSED  3u   /* non-zero and not a kalloc pointer       */

/* csh_<field>st packs both reads: entry class * 4 + exit class. Decode as
 * `st >> 2` (entry) and `st & 3` (exit). A seeded 0 is NOTREAD / NOTREAD. */
#define RB_CSH_ST(entc, exitc) ((uint32_t)((entc) * 4u + (exitc)))

/* csh_stage: which guard the call stopped at, or why no guard can be named.
 * 0 is never published by the hook; it is the seed (rule 14). */
#define RB_CSH_S_UNSET        0u   /* seeded at route time, hook never returned */
#define RB_CSH_S_NOTRET       1u   /* CoreServices entered, no exit reads yet   */
#define RB_CSH_S_CTL_REFUSED  2u   /* the controller `this` is not a heap object */
#define RB_CSH_S_OK           3u   /* all four stored, all non-NULL, return 0   */
#define RB_CSH_S_G1           4u   /* DMM NULL: bail at +0x78f8                 */
#define RB_CSH_S_G2           5u   /* RegisterAccess NULL: bail at +0x78f0      */
#define RB_CSH_S_G3           6u   /* BiosParser NULL: bail at +0x7908          */
#define RB_CSH_S_G4           7u   /* AsicInfo NULL: bail at +0x7900            */
#define RB_CSH_S_REFUSED      8u   /* a reached field holds a non-pointer value;
                                      the guard is still decidable but the stage
                                      is not named, so no guard is claimed      */
#define RB_CSH_S_CONTAM       9u   /* the readings cannot both be true          */

typedef struct {
    uint32_t chg;    /* 1 when exit != entry, both reads having run          */
    uint32_t entc;   /* RB_CSH_C_* of the entry read                         */
    uint32_t exitc;  /* RB_CSH_C_* of the exit read                          */
} rb_csh_field;

/* rb_csh_class: classify a field value. Bounded below by the kalloc floor, the
 * same test as the controller pointer (rule 19: a NULL check is not a pointer
 * check, so the non-zero case must still pass the floor). */
static inline uint32_t rb_csh_class(uint64_t v) {
    if (v == 0u) { return RB_CSH_C_NULL; }
    if (rb_csg_heap_ok(v)) { return RB_CSH_C_OK; }
    return RB_CSH_C_REFUSED;
}

/* rb_csh_stage: the verdict. `ctlOk` is rb_csg_heap_ok(controller). `ccsRet`
 * is the CoreServices return, 0 or the bail code. `f` is in PATH order. */
static inline uint32_t rb_csh_stage(uint32_t ctlOk, uint32_t ccsRet,
                                    const rb_csh_field f[4]) {
    uint32_t nNot = 0u;
    uint32_t j;
    uint32_t m = 0u;
    uint32_t b = 4u;      /* the first NULL exit, 4 = none */
    uint32_t hasRef = 0u;

    if (!ctlOk) { return RB_CSH_S_CTL_REFUSED; }                          /* H1 */

    for (j = 0u; j < 4u; j++) {                                           /* H2 */
        if (f[j].exitc == RB_CSH_C_NOTREAD) { nNot++; }
        if (f[j].entc == RB_CSH_C_NOTREAD && f[j].exitc != RB_CSH_C_NOTREAD) {
            return RB_CSH_S_CONTAM;                                       /* H3 */
        }
    }
    if (nNot == 4u) { return RB_CSH_S_NOTRET; }                           /* H4 */
    if (nNot != 0u) { return RB_CSH_S_CONTAM; }                           /* H5 */

    if (ccsRet != 0u && ccsRet != RB_CSV_IORET_BAIL) {                    /* H6 */
        return RB_CSH_S_CONTAM;
    }

    while (m < 4u && f[m].chg) { m++; }                                   /* H7 */
    for (j = m; j < 4u; j++) {
        if (f[j].chg) { return RB_CSH_S_CONTAM; }
    }

    for (j = 0u; j < 4u; j++) {
        if (b == 4u && f[j].exitc == RB_CSH_C_NULL) { b = j; }
    }

    if (ccsRet == 0u) {                                                   /* H8 */
        if (m != 4u) { return RB_CSH_S_CONTAM; }
        for (j = 0u; j < 4u; j++) {                                       /* H9 */
            if (f[j].exitc == RB_CSH_C_NULL) { return RB_CSH_S_CONTAM; }
            if (f[j].exitc == RB_CSH_C_REFUSED) { hasRef = 1u; }
        }
        return hasRef ? RB_CSH_S_REFUSED : RB_CSH_S_OK;
    }

    if (b == 4u) { return RB_CSH_S_CONTAM; }                              /* H10 */
    for (j = 0u; j < b; j++) {                                            /* H11 */
        if (!f[j].chg) { return RB_CSH_S_CONTAM; }
    }
    for (j = b + 1u; j < 4u; j++) {                                       /* H12 */
        if (f[j].chg) { return RB_CSH_S_CONTAM; }
    }
    for (j = 0u; j < b; j++) {                                            /* H13 */
        if (f[j].exitc == RB_CSH_C_REFUSED) { hasRef = 1u; }
    }
    if (hasRef) { return RB_CSH_S_REFUSED; }
    return RB_CSH_S_G1 + b;                                               /* H14 */
}

/* ===== 3ext-i: AmdAsicInfo::populateMemoryConfig APU fallback =============
 *
 * Boot 642 (3ext-h) separated the CoreServices bail to G4 (`csh_stage 7`):
 *   +0x78f8 createDeviceMemoryManager  NULL -> OK (chg 1)
 *   +0x78f0 createRegisterAccess       NULL -> OK (chg 1)
 *   +0x7908 createBiosParser           NULL -> OK (chg 1)
 *   +0x7900 createAsicInfo             NULL -> NULL (chg 0)
 *
 * Static disassembly of AmdAsicInfoNavi21::createAsicInfo (0xbf6127c) ->
 * AmdAsicInfo::initWithController (0xbf8f918) -> AmdAsicInfo::refresh
 * (0xbf8fa82) plus boot 642's own dal_tr0 (`rd31`, `rde3`, `rde7`, `rde8` -
 * 4 reads stopping before populateFbLocation's 0x1a867) pins the failure to
 * AmdAsicInfo::populateMemoryConfig (0xbf8ff12):
 *   - calls BiosParserHelper::getVideoMemoryType (+0x10058) and
 *     getVideoMemoryBitWidth (+0x1005c);
 *   - if either is 0, logs "!!! Invalid Memory Type/Width from VBIOS" and
 *     returns 0xE00002BC (the ONLY method in refresh() that returns non-zero);
 *   - otherwise stores them to this+0x130 / this+0x134 and returns 0.
 *
 * On Rembrandt (unified DDR5/LPDDR5 APU), the VBIOS carries no discrete GDDR6
 * VRAM info table, so one or both read 0. Supplying DDR4 (VideoMemoryType=4,
 * verified against AmdStringUtilities::stringifyMemoryType at 0xc17b358:
 * 1=DDR2, 2=GDDR5, 3=DDR3, 4=DDR4, 5=HBM, 6=GDDR6) and 128-bit width for any
 * 0 field lets refresh() proceed to populateFbLocation(), createAsicInfo()
 * return the object, and AmdRadeonController::start() advance into MCIL /
 * createControllerServices / createLinks / createFbStubs.
 */
#define RB_CSI_OFF_BIOS         0x38ULL     /* AmdAsicInfo::m_pBiosParserHelper */
#define RB_CSI_OFF_MTYPE        0x130ULL    /* AmdAsicInfo::m_memoryType        */
#define RB_CSI_OFF_MWIDTH       0x134ULL    /* AmdAsicInfo::m_memoryWidth       */
#define RB_CSI_BIOS_OFF_MTYPE   0x10058ULL  /* AmdBiosParserHelper::m_memType   */
#define RB_CSI_BIOS_OFF_MWIDTH  0x1005cULL  /* AmdBiosParserHelper::m_memWidth  */
#define RB_CSI_IORET_ERR        0xE00002BCu /* populateMemoryConfig bail code   */
#define RB_CSI_FALLBACK_MTYPE   4u          /* VideoMemoryType::DDR4            */
#define RB_CSI_FALLBACK_MWIDTH  128u        /* Rembrandt 128-bit DDR5 bus       */

#define RB_CSI_V_UNSET          0u  /* seeded at route time, never called       */
#define RB_CSI_V_ORIG_OK        1u  /* original returned 0; nothing touched     */
#define RB_CSI_V_DISARMED       2u  /* original failed, patch disarmed          */
#define RB_CSI_V_PTR_REFUSED    3u  /* self or bios helper failed heap bound    */
#define RB_CSI_V_UNEXP_ERR      4u  /* original returned unexpected error code  */
#define RB_CSI_V_CONTAM         5u  /* 0xE00002BC with both VBIOS fields != 0   */
#define RB_CSI_V_PATCHED        6u  /* 0 field(s) filled, returning 0           */

/* Decide whether hooked_csi_memcfg may apply the APU fallback and return 0.
 * Pure logic; writes setMtype/setMwidth ONLY on RB_CSI_V_PATCHED (0 otherwise).
 * Each guard carries a tag for the Rule 48 break-it sweep. */
static inline uint32_t rb_csi_decide(uint32_t armed, uint32_t ptrsOk,
                                     uint32_t origRet,
                                     uint32_t vbMtype, uint32_t vbMwidth,
                                     uint32_t *setMtypeOut,
                                     uint32_t *setMwidthOut)
{
    if (setMtypeOut)  { *setMtypeOut  = 0u; }
    if (setMwidthOut) { *setMwidthOut = 0u; }

    if (origRet == 0u)                 { return RB_CSI_V_ORIG_OK; }        /* I1 */
    if (!armed)                        { return RB_CSI_V_DISARMED; }       /* I2 */
    if (!ptrsOk)                       { return RB_CSI_V_PTR_REFUSED; }    /* I3 */
    if (origRet != RB_CSI_IORET_ERR)   { return RB_CSI_V_UNEXP_ERR; }      /* I4 */
    if (vbMtype != 0u && vbMwidth != 0u) { return RB_CSI_V_CONTAM; }       /* I5 */

    if (setMtypeOut)  { *setMtypeOut  = vbMtype  ? vbMtype  : RB_CSI_FALLBACK_MTYPE; }  /* I6 */
    if (setMwidthOut) { *setMwidthOut = vbMwidth ? vbMwidth : RB_CSI_FALLBACK_MWIDTH; } /* I7 */
    return RB_CSI_V_PATCHED;
}

/* ===== 3ext-j: AtomBIOS initDataTables non-fatal skip for APU-absent tables =
 *
 * Boot 644 (3ext-i) cleared CoreServices (csh_stage 3, csg_ccsret 0), MCIL,
 * GpuStatusMonitor, BootModeParser, PowerPlayHelper, DalHelper, and all 6
 * cursors, reaching AmdRadeonController::createLinks() for the first time
 * (`clk_calls 1`, `clk_ret 0xE00002BC`, `clk_links 0`).
 *
 * Disassembly of InnerParser::initDataTables (0xbfa9250 in 25G342) shows a
 * sequential chain of 8 AtomBIOS data table constructors; the first NULL bails
 * immediately and leaves all later pointers NULL:
 *   0x70 m_fwInfo      (md+0x0c, Rembrandt rev 3.4 -> supported)
 *   0x78 m_dcInfo      (md+0x3a, Rembrandt rev 4.4 -> supported)
 *   0x80 m_smuInfo     (md+0x14, Rembrandt rev 3.1 -> Apple requires 3.2..3.6 -> NULL, BAILS at 0xbfa92b0)
 *   0x88 m_pspDirectory(md+0x16, Rembrandt ABSENT  -> NULL, BAILS at 0xbfa92d1)
 *   0x90 m_vramInfo    (md+0x3c, Rembrandt ABSENT  -> NULL, BAILS at 0xbfa92f2)
 *   0x98 m_vramUsage   (md+0x1a, Rembrandt rev 2.1 -> supported, never reached)
 *   0xa8 m_objectInfo  (md+0x30, Rembrandt rev 1.4 -> supported, never reached -> m_objectInfo == NULL!)
 *   0xa0 m_gpioPinLut  (md+0x1c, Rembrandt rev 2.1 -> supported, never reached)
 *
 * Because m_objectInfo stayed NULL, InnerParser::getConnectorList returned
 * 0xE00002BC without zeroing *n (= 6), and createLinks() ignored the return
 * value and passed a zeroed AmdLinkDescriptor[0] to AmdLink::createLink -> NULL
 * -> 0xE00002BC.
 *
 * Patching the three 6-byte `je` bails (at deltas +0xb68, +0xb89, +0xbaa from
 * exported symbol AmdAgdcServices::setSPINotificationsState at 0xbfa873e) to
 * 6x NOP (0x90) lets initDataTables continue past the three APU-absent/old
 * tables and construct m_vramUsage, m_objectInfo (all 5 real display
 * connectors, skipping GENERIC:0x03 device_tag=0), and m_gpioPinLut.
 * All three 16-byte sequences occur ONCE in the 9.5 MB binary and are verified
 * byte-for-byte before any byte is written (all-or-nothing).
 */
#define RB_CSJ_SITE_COUNT       3u
#define RB_CSJ_PAT_LEN          16u
#define RB_CSJ_NOP_OFF          10u
#define RB_CSJ_NOP_LEN          6u
#define RB_CSJ_FULL_MASK        0x7u /* (1u << 3) - 1 */

#define RB_CSJ_DELTA_SMU        0xb68ULL /* 0xbfa92a6 - 0xbfa873e */
#define RB_CSJ_DELTA_PSP        0xb89ULL /* 0xbfa92c7 - 0xbfa873e */
#define RB_CSJ_DELTA_VRAM       0xbaaULL /* 0xbfa92e8 - 0xbfa873e */

#define RB_CSJ_V_UNSET          0u
#define RB_CSJ_V_DISARMED       1u
#define RB_CSJ_V_OS_UNMEASURED  2u
#define RB_CSJ_V_SYM_FAILED     3u
#define RB_CSJ_V_MISMATCH       4u
#define RB_CSJ_V_PATCHED        5u

static inline uint32_t rb_csj_match_site(const uint8_t *live,
                                         const uint8_t *expect,
                                         uint32_t len)
{
    uint32_t i;
    if (!live || !expect || len != RB_CSJ_PAT_LEN) { return 0u; }          /* J1 */
    for (i = 0u; i < len; i++) {
        if (live[i] != expect[i]) { return 0u; }                           /* J2 */
    }
    return 1u;
}

static inline uint32_t rb_csj_decide(uint32_t armed, uint32_t osOk,
                                     uint32_t symOk, uint32_t matchMask)
{
    if (!armed)                          { return RB_CSJ_V_DISARMED; }      /* J3 */
    if (!osOk)                           { return RB_CSJ_V_OS_UNMEASURED; } /* J4 */
    if (!symOk)                          { return RB_CSJ_V_SYM_FAILED; }    /* J5 */
    if (matchMask != RB_CSJ_FULL_MASK)   { return RB_CSJ_V_MISMATCH; }      /* J6 */
    return RB_CSJ_V_PATCHED;
}

/* ===== 3ext-k: PowerPlay non-fatal disable + doGPUPanic shield + powerUp()
 * stage localizer.
 *
 * Boot 645 (3ext-j) proved m_objectInfo constructed, createLinks() and
 * createFbStubs() succeeded, and WindowServer opened an
 * AMDRadeonX6000_AmdRadeonFramebuffer -> enableController() ->
 * AmdRadeonController::powerUp() -> AmdPowerPlayHelper::powerUp(). That sent
 * PPLIB IRI type 3 to the Accelerator, failed, and called
 * AmdRadeonController::doGPUPanic().
 *
 * Apple's AmdRadeonController::powerUp() (0xbfa17ce..0xbfa1a0b in 25G342) has
 * a built-in PowerPlay-disabled continuation path: when
 * AmdPowerPlayHelper::powerUp() returns non-zero (0xE00002C7
 * kIOReturnUnsupported), powerUp() logs and continues directly into
 * AmdDalHelper::powerUp() -> setupCursors() -> setupLinks() ->
 * setupHdcpServices() -> detectAllDisplays() -> establishBootDisplay() ->
 * createAgdc(). Meanwhile AmdPowerPlayHelper::isSupported() -> false prevents
 * powerDown()/sleep()/isReady() from touching SMU/PPLIB or panicking, and
 * routing AmdRadeonController::doGPUPanic provides a panic shield.
 */
#define RB_CSK_IORET_UNSUP      0xE00002C7u /* kIOReturnUnsupported */

#define RB_CSK_PPL_UNSET        0u
#define RB_CSK_PPL_DISARMED     1u
#define RB_CSK_PPL_SKIPPED      2u

#define RB_CSK_GPUP_UNSET       0u
#define RB_CSK_GPUP_DISARMED    1u
#define RB_CSK_GPUP_ACTIVE      2u
#define RB_CSK_GPUP_FAILED      3u

#define RB_CSK_S_UNROUTED       0u
#define RB_CSK_S_CONTAM         1u
#define RB_CSK_S_NOT_RUN        2u
#define RB_CSK_S_PRE_DAL_HUNG   3u
#define RB_CSK_S_PRE_DAL_BAIL   4u
#define RB_CSK_S_DAL_HUNG       5u
#define RB_CSK_S_DAL_FAIL       6u
#define RB_CSK_S_MID_HUNG       7u
#define RB_CSK_S_MID_BAIL       8u
#define RB_CSK_S_DET_HUNG       9u
#define RB_CSK_S_BOOT_HUNG      10u
#define RB_CSK_S_AGDC_HUNG      11u
#define RB_CSK_S_AGDC_FAIL      12u
#define RB_CSK_S_OK             13u
#define RB_CSK_S_POST_AGDC      14u

typedef struct rb_csk_counts {
    uint32_t routed;
    uint32_t puE,    puD,    puRet;
    uint32_t dalpuE, dalpuD, dalpuRet;
    uint32_t detE,   detD,   detRet;
    uint32_t bootE,  bootD,  bootRet;
    uint32_t agdcE,  agdcD,  agdcRet;
} rb_csk_counts;

static inline uint32_t rb_csk_ppl_decide(uint32_t armed, uint32_t *retOut)
{
    if (retOut) { *retOut = 0u; }
    if (!armed) { return RB_CSK_PPL_DISARMED; }                            /* K1 */
    if (retOut) { *retOut = RB_CSK_IORET_UNSUP; }                          /* K2 */
    return RB_CSK_PPL_SKIPPED;
}

static inline uint32_t rb_csk_gpup_decide(uint32_t armed, uint32_t routed)
{
    if (!armed)  { return RB_CSK_GPUP_DISARMED; }                          /* K3 */
    if (!routed) { return RB_CSK_GPUP_FAILED; }                            /* K4 */
    return RB_CSK_GPUP_ACTIVE;
}

static inline uint32_t rb_csk_stage_verdict(const rb_csk_counts *c)
{
    if (!c || !c->routed) { return RB_CSK_S_UNROUTED; }                   /* K5 */
    if (c->puD > c->puE || c->dalpuD > c->dalpuE || c->detD > c->detE ||
        c->bootD > c->bootE || c->agdcD > c->agdcE) {
        return RB_CSK_S_CONTAM;                                           /* K6 */
    }
    if (c->dalpuE > 0u && c->puE == 0u)   { return RB_CSK_S_CONTAM; }     /* K7 */
    if (c->detE > 0u && c->dalpuD == 0u)  { return RB_CSK_S_CONTAM; }     /* K8 */
    if (c->bootE > 0u && c->detD == 0u)   { return RB_CSK_S_CONTAM; }     /* K9 */
    if (c->agdcE > 0u && c->bootD == 0u)  { return RB_CSK_S_CONTAM; }     /* K10 */
    if (c->dalpuD > 0u && c->dalpuRet != 0u && c->detE > 0u) {
        return RB_CSK_S_CONTAM;                                           /* K11 */
    }

    if (c->puE == 0u) { return RB_CSK_S_NOT_RUN; }
    if (c->dalpuE == 0u) {
        return (c->puE > c->puD) ? RB_CSK_S_PRE_DAL_HUNG
                                 : RB_CSK_S_PRE_DAL_BAIL;                 /* K12 */
    }
    if (c->dalpuE > c->dalpuD) { return RB_CSK_S_DAL_HUNG; }              /* K13 */
    if (c->dalpuRet != 0u)     { return RB_CSK_S_DAL_FAIL; }              /* K14 */
    if (c->detE == 0u) {
        return (c->puE > c->puD) ? RB_CSK_S_MID_HUNG
                                 : RB_CSK_S_MID_BAIL;
    }
    if (c->detE > c->detD)     { return RB_CSK_S_DET_HUNG; }
    if (c->bootE == 0u) {
        return (c->puE > c->puD) ? RB_CSK_S_DET_HUNG
                                 : RB_CSK_S_CONTAM;
    }
    if (c->bootE > c->bootD)   { return RB_CSK_S_BOOT_HUNG; }
    if (c->agdcE == 0u) {
        return (c->puE > c->puD) ? RB_CSK_S_BOOT_HUNG
                                 : RB_CSK_S_CONTAM;
    }
    if (c->agdcE > c->agdcD)   { return RB_CSK_S_AGDC_HUNG; }
    if (c->agdcRet != 0u)      { return RB_CSK_S_AGDC_FAIL; }             /* K15 */
    if (c->puD > 0u && c->puRet == 0u) { return RB_CSK_S_OK; }
    return RB_CSK_S_POST_AGDC;
}

/* ===== nopu: AmdDalHelper::powerUp refusal (-rbgpudalnopu, opt-in) =========
 *
 * Boot 651 and the 2026-12-12 hangs (3ext-n), with -rbgpudal -rbgpudalfb
 * rbgpudalenc=dword -rbgpudalremap -rbgpudalusbc: AmdRadeonController::powerUp entered
 * AmdDalHelper::powerUp (csk_dalpu_calls 1) and never returned (csk_dalpu_done 0).
 * The framebuffer open runs under the IOFramebuffer system gate, so the panel's
 * framebuffer blocks behind it and the desktop freezes.
 *
 * This is an EXPERIMENT, not a fix. With the arm present and the original
 * pointer usable, the routed hook does NOT call AmdDalHelper::powerUp and
 * returns kIOReturnUnsupported (0xE00002C7) instead, so the open should fail
 * fast and release the gate. Whether the caller then loops, panics or logs is
 * the static question this arm is meant to answer (see the journal entry).
 *
 * THE HOOK IS THE EXISTING ONE. hooked_csk_dalpu is already routed by the
 * 3ext-k powerUp localizer (rule 3: a second route on the same symbol panics),
 * so the skip is a branch inside it, not a route of its own.
 *
 * Every refusal is a CODE (rule 14). A refusal never skips, and an armed-but-
 * refused state is published as its code rather than as a silent pass-through.
 */
#define RB_CSK_NOPU_UNSET     0u  /* seeded at apply time, no decision made            */
#define RB_CSK_NOPU_DISARMED  1u  /* arm absent: the original runs                     */
#define RB_CSK_NOPU_ARMED     2u  /* armed, hook installed, original usable: SKIP      */
#define RB_CSK_NOPU_NO_HOOK   3u  /* refused: the powerUp route is not installed        */
#define RB_CSK_NOPU_NO_ORIG   4u  /* refused: the original is outside the kext text band */

/* The original's pointer must sit in the kext text band, the same band
 * rb_fbstubs_text_ok accepts. A NULL pointer is outside it, so this is a range
 * test and not a NULL test (rule 19). */
static inline uint32_t rb_csk_fn_ok(uint64_t v) {
    return v >= RB_CSG_TEXT_FLOOR && v < RB_CSG_HEAP_FLOOR;
}

/* Decide whether the powerUp hook may skip the original. Pure logic: writes
 * retOut ONLY on ARMED (kIOReturnUnsupported), 0 otherwise. Each guard carries
 * a tag for the rule 48 break-it sweep. */
static inline uint32_t rb_csk_nopu_decide(uint32_t armed, uint32_t hookInstalled,
                                          uint64_t origPtr, uint32_t *retOut)
{
    if (retOut) { *retOut = 0u; }
    if (!armed)                         { return RB_CSK_NOPU_DISARMED; }   /* N1 */
    if (!hookInstalled)                 { return RB_CSK_NOPU_NO_HOOK; }    /* N2 */
    if (!rb_csk_fn_ok(origPtr))         { return RB_CSK_NOPU_NO_ORIG; }    /* N3 */
    if (retOut) { *retOut = RB_CSK_IORET_UNSUP; }                          /* N4 */
    return RB_CSK_NOPU_ARMED;
}

#endif /* RB_CSVSTAGES_H */
