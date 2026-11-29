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
 * WHAT IS NOT MEASURED. populateDeviceInfo, the CoreServices vcall, the 0x118
 * check, and readProjectName / the 0x120 vcall are not routed. A verdict that
 * names one of those windows names a WINDOW, not a function.
 */
#ifndef RB_CSVSTAGES_H
#define RB_CSVSTAGES_H

#include <stdint.h>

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

typedef struct {
    uint32_t routed;      /* 1 = every hook installed, 0 = the route refused */
    uint32_t linkRouted;  /* 1 = 3ext-e's createLinks route is installed     */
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

    if (c->logE == 0u) { return RB_CSV_V_NOT_RUN; }                                  /* G16 */
    if (c->logN != 0u) { return RB_CSV_V_LOG_NULL; }                                 /* G17 */
    if (c->fmN != 0u) { return RB_CSV_V_FM_NULL; }                                   /* G18 */
    if (c->mcilN != 0u) { return RB_CSV_V_MCIL_NULL; }                               /* G19 */
    if (c->csE == 0u && c->mcilE == 0u) { return RB_CSV_V_MCIL_NOT_RUN; }            /* G20 */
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
