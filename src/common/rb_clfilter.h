/* rb_clfilter.h - 3ext-n: post-filter of AmdBiosParserHelper::getConnectorList,
 * so that Apple's createLinks is handed ONE link: the USB-C DP path.
 *
 * Pure and freestanding. The kext hook calls rb_clf_filter() on the caller's
 * descriptor buffer and count AFTER the original returns; tools/hosttest calls
 * the same function on a plain byte buffer. Every number here is taken from
 * build/re/3ext-n-connector-filter.md:
 *
 *   sec 1  descriptor is 0x24 bytes; objid at +0x00, transmitter index at +0x08,
 *          UNIPHY index at +0x0c, HPD at +0x10, AUX at +0x14, caps byte at +0x18
 *          (0x20 = USB_C_TYPE).
 *   sec 5  the ROM's six entries: index 2 (objid 0x3213, UNIPHY_C = phyid 2) is
 *          the only one with +0x0c == 2. The caps bit alone is NOT unique (paths
 *          2, 3 and 4 all carry it), which is why the match needs both terms.
 *
 * WHY 6 IS THE BOUND. createLinks (bfa0602) zeroes a descriptor buffer of 0xd8
 * bytes (= 6 * 0x24) and seeds the in/out count with `movl $6` (bfa0602 ..
 * bfa0646). getConnectorList clamps its input to min(in, 16) (bf6b280), so the
 * count it can leave for THIS caller is at most 6. Report sec 3 finds no other
 * caller. A count above 6 is refused before a single byte is touched.
 *
 * COUNT AND TAIL. createLinks reads the count only from its in/out argument
 * (bfa066e, bfa06a8), so shrinking it here is consistent for createLinks. It
 * never calls getConnectorCount (slot 0x188), so that call would still report
 * the unfiltered count. Report sec 3 leaves external callers of
 * getBiosParser() unenumerated; that is not established here.
 *
 * THE ERROR PATH. A non-zero return from the original means the count was not
 * trusted, so nothing is selected and nothing is written. Report sec 3 says the
 * zeroed entries then reach createLinks, which fails on the first one
 * (0xE00002BC). That is left to the original's behaviour, not changed here.
 *
 * WHAT THE ARM DOES. The selection is computed in EVERY configuration where the
 * route stands, armed or not, because it is read-only and the disarmed boot is
 * the control for the armed one (rule 39). `armed` gates only the write. A
 * disarmed boot therefore publishes what the filter WOULD have kept, and its
 * buffer is byte-identical to Apple's.
 *
 * Refusals are CODES (rule 14). Pointer floors are the caller's job (rule 19,
 * rb_clf_ptr_ok below); when ptrsOk is 0 this file dereferences neither pointer.
 */
#ifndef RB_CLFILTER_H
#define RB_CLFILTER_H

#include <stdint.h>

/* AmdLinkDescriptor and its fields (report sec 1). */
#define RB_CLF_DESC_STRIDE    0x24u
#define RB_CLF_BUF_ENTRIES    6u                                   /* 0xd8 = 6 * 0x24 */
#define RB_CLF_BUF_BYTES      (RB_CLF_BUF_ENTRIES * RB_CLF_DESC_STRIDE)
#define RB_CLF_OFF_OBJ        0x00u   /* dword: packed connector objid           */
#define RB_CLF_OFF_UNIPHY     0x0cu   /* dword: transmitter index, 0=A .. 4=E     */
#define RB_CLF_OFF_CAPS       0x18u   /* byte: encoder caps (report sec 1)        */
#define RB_CLF_CAPS_USBC      0x20u   /* USB_C_TYPE, desc +0x18 bit 5             */
#define RB_CLF_UNIPHY_C       2u      /* UNIPHY_C = phyid 2 = DIG2 = the USB-C port */
#define RB_CLF_OBJ_USBC_DP    0x3213u /* cross-check ONLY, never selection         */
#define RB_CLF_NONE           0xffffffffu

/* Kernel heap floor (rule 19). The caller's buffer and count are stack
 * locals, which live in the kernel map, above this floor. */
#define RB_CLF_HEAP_FLOOR     0xffffff8000000000ULL

/* ---- verdicts: codes, not bools (rule 14). 0 is the seed value. ------- */
#define RB_CLF_V_UNSET        0u  /* the hook never ran: seed, not a reading       */
#define RB_CLF_V_OK           1u  /* one match, compacted to index 0, count = 1     */
#define RB_CLF_V_OK_DISARMED  2u  /* one match, WOULD compact; not armed, nothing written */
#define RB_CLF_V_NO_MATCH     3u  /* zero matches among the count, nothing written  */
#define RB_CLF_V_MULTI        4u  /* more than one match, nothing written           */
#define RB_CLF_V_ORIG_FAILED  5u  /* original returned non-zero, nothing selected   */
#define RB_CLF_V_NIN_RANGE    6u  /* count above 6 (or the clamp's 16): refused, no read */
#define RB_CLF_V_NIN_EMPTY    7u  /* count 0: nothing to select                     */
#define RB_CLF_V_PTR_REFUSED  8u  /* a pointer failed the floor: nothing touched    */
#define RB_CLF_V_READBACK_BAD 9u  /* the write did not read back as written        */

typedef struct {
    uint32_t verdict;
    uint32_t nin;       /* count the original left (NONE if not read)              */
    uint32_t nout;      /* count read back after the decision (NONE if not read)   */
    uint32_t matches;   /* structural matches among entries 0..nin-1               */
    uint32_t keptIdx;   /* the one match's index (NONE unless exactly one)          */
    uint32_t keptObj;   /* objid of that entry, read before compaction             */
    uint32_t xcheck;    /* 0 not evaluated, 1 objid == 0x3213, 2 objid != 0x3213   */
    uint32_t wbytes;    /* buffer bytes the write changed (0 if nothing written)   */
    uint32_t obj[RB_CLF_BUF_ENTRIES]; /* objid per entry before the filter; NONE
                                         beyond nin or where not read            */
} rb_clf_result;

/* Pointer floor (rule 19): at or above the heap floor, and 4-aligned (the count
 * is a uint32 and the buffer is a descriptor array). */
static inline int rb_clf_ptr_ok(uint64_t v) {
    return v >= RB_CLF_HEAP_FLOOR && (v & 3u) == 0u;
}

static inline uint32_t rb_clf_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* The readbacks go through volatile so the compiler cannot forward the value
 * it just stored and report the check as a tautology. */
static inline uint32_t rb_clf_rd32_v(const volatile uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* The structural match (report sec 5): the USB-C caps bit AND UNIPHY_C. Both
 * terms are required; neither alone is unique in the ROM. */
static inline int rb_clf_entry_matches(const uint8_t *e) {
    return ((e[RB_CLF_OFF_CAPS] & RB_CLF_CAPS_USBC) != 0u) &&                      /* M1 */
           rb_clf_rd32(e + RB_CLF_OFF_UNIPHY) == RB_CLF_UNIPHY_C;                  /* M2 */
}

/* rb_clf_filter: decide and, when armed and exactly one entry matches, compact
 * it to index 0, zero the tail up to RB_CLF_BUF_ENTRIES, and set the count to 1.
 *
 * buf    the caller's descriptor buffer, RB_CLF_BUF_BYTES long, valid only if
 *        ptrsOk
 * nptr   the caller's in/out count, valid only if ptrsOk
 * origRet the original's return value
 * armed  1 = write allowed (-rbgpudalusbc); 0 = select and publish only
 * ptrsOk 1 only when the caller has bounds-checked buf and nptr (rule 19)
 */
static inline void rb_clf_filter(rb_clf_result *r, uint8_t *buf, uint32_t *nptr,
                                 uint32_t origRet, uint32_t armed, uint32_t ptrsOk) {
    uint32_t i, nin, matches, firstIdx, want, wbytes;
    uint8_t tmp[RB_CLF_DESC_STRIDE];

    r->verdict = RB_CLF_V_UNSET;
    r->nin = RB_CLF_NONE;
    r->nout = RB_CLF_NONE;
    r->matches = 0u;
    r->keptIdx = RB_CLF_NONE;
    r->keptObj = RB_CLF_NONE;
    r->xcheck = 0u;
    r->wbytes = 0u;
    for (i = 0u; i < RB_CLF_BUF_ENTRIES; i++) { r->obj[i] = RB_CLF_NONE; }

    if (!ptrsOk) { r->verdict = RB_CLF_V_PTR_REFUSED; return; }                      /* P0 */

    nin = *nptr;
    r->nin = nin;
    r->nout = nin;
    if (nin > RB_CLF_BUF_ENTRIES) { r->verdict = RB_CLF_V_NIN_RANGE; return; }        /* R2 */

    /* Reads only; no write has happened and none can, this far down. */
    for (i = 0u; i < nin; i++) {
        r->obj[i] = rb_clf_rd32(buf + i * RB_CLF_DESC_STRIDE + RB_CLF_OFF_OBJ);
    }

    if (origRet != 0u) { r->verdict = RB_CLF_V_ORIG_FAILED; return; }                /* R1 */
    if (nin == 0u)     { r->verdict = RB_CLF_V_NIN_EMPTY; return; }                  /* R3 */

    matches = 0u;
    firstIdx = RB_CLF_NONE;
    for (i = 0u; i < nin; i++) {
        if (rb_clf_entry_matches(buf + i * RB_CLF_DESC_STRIDE)) {                    /* M0 */
            matches++;
            if (firstIdx == RB_CLF_NONE) { firstIdx = i; }
        }
    }
    r->matches = matches;

    if (matches == 0u) { r->verdict = RB_CLF_V_NO_MATCH; return; }                  /* N0 */
    if (matches > 1u)   { r->verdict = RB_CLF_V_MULTI; return; }                    /* N1 */

    r->keptIdx = firstIdx;
    r->keptObj = r->obj[firstIdx];
    r->xcheck = (r->keptObj == RB_CLF_OBJ_USBC_DP) ? 1u : 2u;                       /* X1 */

    if (!armed) { r->verdict = RB_CLF_V_OK_DISARMED; return; }                       /* D1 */

    /* Copy the kept entry out first, so the write below cannot clobber it. For
     * firstIdx 0 the source and destination are the same entry; for any other
     * index they do not overlap (the stride is the entry size). Either way the
     * copy through tmp is overlap-safe. */
    for (i = 0u; i < RB_CLF_DESC_STRIDE; i++) {
        tmp[i] = buf[firstIdx * RB_CLF_DESC_STRIDE + i];                             /* C2 */
    }
    /* Entry 0 becomes the kept entry; the tail of the entries the caller's count covers
     * (1..nin-1) is zeroed. 3bnd-ec: the bound is nin, not BUF_ENTRIES. The caller
     * wrote nin entries, so only those are known to be its memory; a count of 1 used
     * to zero 216 bytes. nin is at most BUF_ENTRIES (R2), and nin is at least 1 here. */
    wbytes = 0u;
    for (i = 0u; i < nin * RB_CLF_DESC_STRIDE; i++) {
        want = (i < RB_CLF_DESC_STRIDE) ? tmp[i] : 0u;
        if (buf[i] != (uint8_t)want) {                                              /* C1 */
            buf[i] = (uint8_t)want;
            wbytes++;
        }
    }
    r->wbytes = wbytes;

    *nptr = 1u;
    r->nout = *(const volatile uint32_t *)nptr;                                     /* RB1 */
    if (r->nout != 1u) { r->verdict = RB_CLF_V_READBACK_BAD; return; }
    if (rb_clf_rd32_v((const volatile uint8_t *)buf + RB_CLF_OFF_OBJ) != r->keptObj) { /* RB2 */
        r->verdict = RB_CLF_V_READBACK_BAD;
        return;
    }
    r->verdict = RB_CLF_V_OK;
}

#endif /* RB_CLFILTER_H */
