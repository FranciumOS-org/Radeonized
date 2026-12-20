/* rb_dplinkset.h - 3dls: -rbgpudallinkset, a runtime dial that asks Apple's own
 * AmdDalServices::setPreferredDpLinkSettings to retrain one DC link at a chosen
 * lane count and link rate.
 *
 * WHY. Our macOS only ever trains the external sink at RBR x1 (3bnd-ah). The
 * sink's DPCD says HBR x2. -rbgpudallinkcap (3dlc) fixes the fail-safe cap at
 * boot. This dial asks the DC for a preferred setting on a live link, with no
 * restart per try.
 *
 * HOW APPLE CALLS IT (25G342, build/re/fb.dis, journal 3bnd-ai). The caller is
 * AMDRadeonX6000_AmdDpTestCommandParser::setTrainingParameters (VA 0xbf8804e):
 *     ctrl = parser->[+0x10]                     (set by initWithController)
 *     X    = ctrl->vt[0x950]()
 *     srv  = X->vt[0x120]()                       AmdDalServices
 *     idx  = link->vt[0x218]()
 *     srv->vt[0xb8](srv, idx, cfg_or_NULL, 1)     setPreferredDpLinkSettings
 * The 4th argument is 1 in Apple's own call. It means "retrain now": the callee
 * inverts it, and a zero there makes dc_link_set_preferred_training_settings
 * return after storing the preference. cfg NULL is Apple's clear path.
 *
 * THE FUNCTION (VA 0xbfbbfea, stripped, found by its prologue). Its `this` is
 * srv. srv+0x648 = dc. dc+0x378 = link_count (byte). dc+0x380[idx] = dc_link*.
 * cfg is an AmdDpLinkConfig: rate dword at +0x4 (identity for 0x6, 0xa, 0x14),
 * lane count byte at +0xc (table 1->1, 2->2, 4->4), flags word at +0x28 (0 means
 * no optional fields). The callee stores the lane and rate into link+0x9c and
 * link+0xa0 and retrains.
 *
 * WHAT THIS FILE DECIDES. Pure logic only: the plan, the cfg bytes, the packed
 * dial argument, the pointer rules, the prologue. src/plugin/kern_start.cpp
 * reads memory and makes the call. Every refusal is a distinct code (rule 14).
 *
 * Guards (named for the break-it sweep, rule 48; tools/hosttest/dplinkset_test.c):
 *   P1 disarmed refuses          P2 OS not measured refuses
 *   P3 unknown op refuses        P4 no controller captured refuses
 *   P5 chain refused             P6 function text refused
 *   P7 prologue mismatch         P8 vtable slot is not the function
 *   P9 dc refused                P10 link index >= link_count
 *   P11 link pointer refused     P12 lanes not in {1,2,4}
 *   P13 rate not in {6,0xa,0x14} P14 LIST goes no further than dc
 *   U1 packed argument: bits above 23 refuse; fields unpack exactly
 *   C1 cfg bytes: rate LE at +4, lanes byte at +0xc, flags 0, the rest zero
 *   A1 anchor-relative address: anchor + delta is the verified VA
 *   K1 pointer rule: kalloc band only, aligned, nonzero
 *   P15 set/clear refuse eDP and LVDS   P16 set/clear refuse any non-DP signal
 */
#ifndef RB_DPLINKSET_H
#define RB_DPLINKSET_H

#include <stdint.h>
#include <string.h>
#include "rb_fbstubs.h"   /* RB_FBSTUBS_TEXT_FLOOR, RB_FBSTUBS_HEAP_FLOOR */

/* Static facts, AMDRadeonX6000Framebuffer 25G342. The anchor is the named
 * symbol AmdDpTestCommandParser::initWithController, which is routed. The
 * function is computed from it, never taken as a literal runtime address. */
#define RB_DLS_ANCHOR_VA       0xbf876d0ULL   /* initWithController (named)     */
#define RB_DLS_FN_VA           0xbfbbfeaULL   /* setPreferredDpLinkSettings     */
#define RB_DLS_FN_DELTA        (RB_DLS_FN_VA - RB_DLS_ANCHOR_VA)   /* 0x3491a    */
#define RB_DLS_PROLOGUE_N      24u

#define RB_DLS_VT_CTRL         0x950u  /* ctrl->vt[0x950]() -> X                */
#define RB_DLS_VT_DALSRV       0x120u  /* X->vt[0x120]()    -> AmdDalServices   */
#define RB_DLS_VT_SETPREF      0xb8u   /* srv->vt[0xb8] is setPreferred...      */
#define RB_DLS_SRV_DC_OFF      0x648u  /* srv+0x648 = dc                        */
#define RB_DLS_DC_COUNT_OFF    0x378u  /* dc+0x378 = link_count (byte)          */
#define RB_DLS_DC_LINKS_OFF    0x380u  /* dc+0x380[idx] = dc_link*              */
#define RB_DLS_LINK_CAP_LANES  0x70u   /* verified cap: lane count (dword)      */
#define RB_DLS_LINK_CAP_RATE   0x74u   /* verified cap: rate (dword), 3dlc stores
                                          the qword at +0x70, so rate is +0x74  */
#define RB_DLS_LINK_PREF_LANES 0x9cu   /* preferred lt settings, lane (dword)   */
#define RB_DLS_LINK_PREF_RATE  0xa0u   /* preferred lt settings, rate (dword)   */
/* 3bnd-ak: dc_link (the object in dc->links[], not Apple's AmdLink class).
 * +0x34 is the connection type the callee tests (0 = nothing connected), +0x38 is
 * the connector signal. 25G342 compares +0x38 of a dc->links[] element with 0x80
 * (eDP) at 38 sites and with 0x20 (DP) at 6, the loops that find the panel
 * (e.g. VA 0xc049b8b). Values are Linux's enum signal_type. */
#define RB_DLS_LINK_TYPE_OFF   0x34u
#define RB_DLS_LINK_SIG_OFF    0x38u
#define RB_DLS_SIG_LVDS        0x08u
#define RB_DLS_SIG_DP          0x20u
#define RB_DLS_SIG_DP_MST      0x40u
#define RB_DLS_SIG_EDP         0x80u

/* 3bnd-ak: the controller, by class name, when no creator offered it. 25G342:
 * AmdRadeonControllerNavi21::createControllerServices (bf5e7de) hands its own
 * `this` unadjusted to every creator, and IAmdRadeonController derives from
 * IOService (MetaClass size 0x98 = IOService 0x88 + two interface vptrs), so the
 * IOService the registry returns is that same pointer. */
#define RB_DLS_CTRL_CLASS      "AMDRadeonX6000_AmdRadeonControllerNavi21"

#define RB_DLS_CFG_BYTES       0x40u   /* the cfg we build; the callee reads 0x2a */
#define RB_DLS_CFG_RATE_OFF    0x4u
#define RB_DLS_CFG_LANES_OFF   0xcu
#define RB_DLS_CFG_FLAGS_OFF   0x28u

#define RB_DLS_MAX_LINKS_PUB   8u      /* per-link diag keys published          */

/* Ops. */
#define RB_DLS_OP_LIST         1u      /* read only: link readouts, no call     */
#define RB_DLS_OP_SET          2u      /* packed link|lanes<<8|rate<<16         */
#define RB_DLS_OP_CLEAR        3u      /* link index; Apple's clear path        */

/* Verdicts. READY means "go": the kext makes the call and then reports CALLED
 * or CLEARED. LISTED is the list op's success. */
#define RB_DLS_V_UNSET         0u
#define RB_DLS_V_DISARMED      1u
#define RB_DLS_V_OS_UNMEASURED 2u
#define RB_DLS_V_OP_BAD        3u
#define RB_DLS_V_NO_CONTROLLER 4u
#define RB_DLS_V_CHAIN_REFUSED 5u
#define RB_DLS_V_FN_TEXT       6u
#define RB_DLS_V_PROLOGUE      7u
#define RB_DLS_V_VTABLE        8u
#define RB_DLS_V_DC_REFUSED    9u
#define RB_DLS_V_LINK_IDX      10u
#define RB_DLS_V_LINK_PTR      11u
#define RB_DLS_V_LANES         12u
#define RB_DLS_V_RATE          13u
#define RB_DLS_V_READY         14u
#define RB_DLS_V_LISTED        15u
#define RB_DLS_V_CALLED        16u
#define RB_DLS_V_CLEARED       17u
#define RB_DLS_V_PACKED_BAD    18u     /* U1: packed argument has bits above 23 */
/* 3bnd-aj: the chain split, so one `list` names the stage that stopped. */
#define RB_DLS_V_CTRL_VT       19u     /* ctrl's vtable is outside the kext band      */
#define RB_DLS_V_CTRL_SLOT     20u     /* ctrl->vt[0x950] is not kext text (getDal)   */
#define RB_DLS_V_X_PTR         21u     /* X = ctrl->getDal() is not a sane pointer   */
#define RB_DLS_V_X_VT          22u     /* X's vtable is outside the kext band         */
#define RB_DLS_V_X_SLOT        23u     /* X->vt[0x120] is not kext text (getDal)      */
#define RB_DLS_V_SRV_PTR       24u     /* srv = X->getDal() is not a sane pointer     */
/* 3bnd-ak: the link identity, from AmdLink::initializeLink (25G342). */
#define RB_DLS_V_PANEL         25u     /* P15: the internal panel link (eDP/LVDS); refused  */
#define RB_DLS_V_NOT_DP        26u     /* P16: the signal is not DP, so set/clear refuse    */

/* 3bnd-aj: the chain stage, reported by the reader. 0 means the chain is good. */
#define RB_DLS_CS_OK           0u
#define RB_DLS_CS_CTRL_VT      1u
#define RB_DLS_CS_CTRL_SLOT    2u
#define RB_DLS_CS_X_PTR        3u
#define RB_DLS_CS_X_VT         4u
#define RB_DLS_CS_X_SLOT       5u
#define RB_DLS_CS_SRV_PTR      6u
#define RB_DLS_CS_NONE         7u      /* seed: the chain was never read this boot   */

/* 3bnd-aj: where the controller pointer came from. 0 means nothing captured.
 * Every source is a named function whose FIRST argument is the
 * IAmdRadeonController* that initWithController also receives (rdi). Those are
 * the existing csv routes (no second RouteRequest, rule 3) and initWithController
 * itself. The journal (3ext-f, boots 583 and later) shows these creators run at
 * startup. createControllerServices is NOT a source: its `this` is the Navi21
 * object, not the interface pointer the parser stores, so it stays reserved and
 * unoffered. */
#define RB_DLS_SRC_NONE        0u
#define RB_DLS_SRC_INITWITH    1u      /* AmdDpTestCommandParser::initWithController  */
#define RB_DLS_SRC_CS          2u      /* reserved: Navi21 this, never offered        */
#define RB_DLS_SRC_BMP         3u      /* AmdBootModeParser::createBootModeParser     */
#define RB_DLS_SRC_PPL         4u      /* AmdPowerPlayHelper::createPowerPlayHelper   */
#define RB_DLS_SRC_FM          5u      /* AmdProjectFeatures::createFeatureManager    */
#define RB_DLS_SRC_MCIL        6u      /* AmdMCILHelper::createMCILHelper             */
#define RB_DLS_SRC_GSM         7u      /* AmdGpuStatusMonitor::createGpuStatusMonitor */
#define RB_DLS_SRC_DAL         8u      /* AmdDalHelper::createDalHelper               */
#define RB_DLS_SRC_SVC         9u      /* IOService class match, verified by vtable (3bnd-ak) */
#define RB_DLS_SRC_N           10u

/* The 24 bytes at setPreferredDpLinkSettings in 25G342:
 *   push rbp; mov rsp,rbp; push r15; push r14; push r12; push rbx;
 *   sub $0x70,rsp; mov ecx,ebx; mov 0x648(rdi),rcx */
static const uint8_t rb_dls_prologue[RB_DLS_PROLOGUE_N] = {
    0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x53, 0x48,
    0x83, 0xec, 0x70, 0x89, 0xcb, 0x48, 0x8b, 0x8f, 0x48, 0x06, 0x00, 0x00
};

/* The input to the plan. Each flag is 0 or 1, computed by the kext. */
struct rb_dls_in {
    uint32_t op;
    uint32_t armed;
    uint32_t osOk;
    uint32_t ctrlOk;       /* controller captured and pointer-sane          */
    uint32_t chainOk;      /* X and srv resolved, pointer-sane              */
    uint32_t chainStage;   /* RB_DLS_CS_*: the first failing stage, 0 if ok */
    uint32_t fnTextOk;     /* computed function inside kext text           */
    uint32_t prologueOk;   /* bytes at the function match the table        */
    uint32_t vtableOk;     /* srv->vt[0xb8] == the computed function       */
    uint32_t dcOk;         /* dc pointer-sane                               */
    uint32_t linkCount;
    uint32_t idx;
    uint32_t linkPtrOk;    /* dc->links[idx] pointer-sane                  */
    uint32_t linkSig;      /* dc_link+0x38, the connector signal (3bnd-ak) */
    uint32_t lanes;
    uint32_t rate;
};

static inline uint32_t rb_dls_lanes_ok(uint32_t l) {                 /* P12 */
    return (l == 1u || l == 2u || l == 4u) ? 1u : 0u;
}

static inline uint32_t rb_dls_rate_ok(uint32_t r) {                  /* P13 */
    return (r == 0x06u || r == 0x0au || r == 0x14u) ? 1u : 0u;
}

/* K1: a kernel object pointer: at or above the heap floor, below the top page,
 * 8-aligned. 3bnd-al: the bound is XNU's VM_MAX_KERNEL_ADDRESS (0xffffffffffffefff).
 * Lower bounds refused live objects: the 0x8998-byte controller is a large
 * allocation, seen at 0xfffffffffa5b0000; zone objects were seen at
 * 0xffffffdc990c1000. Kext text and vtables were seen at 0xffffff7f9a...., inside
 * the band the two tests below use. */
#define RB_DLS_PTR_END 0xfffffffffffff000ULL
static inline uint32_t rb_dls_ptr_ok(uint64_t p) {
    return (p >= RB_FBSTUBS_HEAP_FLOOR && p < RB_DLS_PTR_END &&
            (p & 7u) == 0u) ? 1u : 0u;
}

/* 3bnd-ak: may set/clear touch a link with this signal? Fail closed: only DP and
 * DP MST pass (RB_DLS_V_UNSET = no refusal). */
static inline uint32_t rb_dls_sig_verdict(uint32_t sig) {
    if (sig == RB_DLS_SIG_EDP || sig == RB_DLS_SIG_LVDS) { return RB_DLS_V_PANEL; }  /* P15 */
    if (sig != RB_DLS_SIG_DP && sig != RB_DLS_SIG_DP_MST) { return RB_DLS_V_NOT_DP; } /* P16 */
    return RB_DLS_V_UNSET;
}

/* A vtable lives in the kext image band, not the heap (3ext-j: 0xffffff7f...). */
static inline uint32_t rb_dls_vt_ok(uint64_t vt) {
    return (vt >= RB_FBSTUBS_TEXT_FLOOR && vt < RB_FBSTUBS_HEAP_FLOOR &&
            (vt & 7u) == 0u) ? 1u : 0u;
}

/* A kext text pointer, for the function and for vtable slots. */
static inline uint32_t rb_dls_text_ok(uint64_t p) {
    return rb_fbstubs_text_ok(p) ? 1u : 0u;
}

/* 3bnd-aj: the capture. Pure: the kext stores the first sane controller pointer
 * and says which source gave it. Later sane pointers only set `conflict` when they
 * differ. Every source is a named function, so a source that never runs stays 0
 * in `mask` and the reader can see which path was reached. */
struct rb_dls_cap {
    uint64_t ctrl;        /* first sane controller pointer, 0 if none        */
    uint32_t src;         /* RB_DLS_SRC_* that gave ctrl                      */
    uint32_t mask;        /* bit s set when source s offered a sane pointer  */
    uint32_t offers;      /* sane offers from all sources                     */
    uint32_t conflict;    /* a sane offer differed from ctrl                  */
    uint32_t rej_n;       /* nonzero offers refused by the pointer rule (3bnd-ak) */
    uint32_t rej_src;     /* RB_DLS_SRC_* of the last refused offer           */
    uint64_t rej_ptr;     /* the last refused pointer, raw                    */
};

static inline uint32_t rb_dls_offer(struct rb_dls_cap *c, uint32_t src, uint64_t p) {
    if (src == RB_DLS_SRC_NONE || src >= RB_DLS_SRC_N) { return 0u; }
    if (!rb_dls_ptr_ok(p)) {
        if (p != 0u) { c->rej_n++; c->rej_src = src; c->rej_ptr = p; }
        return 0u;
    }
    c->mask |= 1u << src;
    c->offers++;
    if (c->ctrl == 0u) { c->ctrl = p; c->src = src; }
    else if (c->ctrl != p) { c->conflict = 1u; }
    return 1u;
}

/* The verdict for a chain that stopped at `stage` (chainOk was 0). */
static inline uint32_t rb_dls_chain_verdict(uint32_t stage) {
    switch (stage) {
    case RB_DLS_CS_CTRL_VT:   return RB_DLS_V_CTRL_VT;
    case RB_DLS_CS_CTRL_SLOT: return RB_DLS_V_CTRL_SLOT;
    case RB_DLS_CS_X_PTR:     return RB_DLS_V_X_PTR;
    case RB_DLS_CS_X_VT:      return RB_DLS_V_X_VT;
    case RB_DLS_CS_X_SLOT:    return RB_DLS_V_X_SLOT;
    case RB_DLS_CS_SRV_PTR:   return RB_DLS_V_SRV_PTR;
    default:                  return RB_DLS_V_CHAIN_REFUSED;
    }
}

/* A1: the anchor-relative address. The anchor is the runtime address of the
 * named initWithController. Returns 0 when the anchor is outside text or the
 * sum would leave it. */
static inline uint64_t rb_dls_fn_from_anchor(uint64_t anchor) {
    uint64_t fn;
    if (!rb_dls_text_ok(anchor)) { return 0u; }
    if (anchor < RB_DLS_ANCHOR_VA) { return 0u; }
    fn = anchor + RB_DLS_FN_DELTA;
    /* 3bnd-ec: the sum must still be a text pointer, or no function is given. */
    return rb_dls_text_ok(fn) ? fn : 0u;
}

/* P7: the first 24 bytes at the function equal the table. */
static inline uint32_t rb_dls_prologue_eq(const uint8_t *p) {
    if (!p) { return 0u; }
    return memcmp(p, rb_dls_prologue, RB_DLS_PROLOGUE_N) == 0 ? 1u : 0u;
}

/* U1: a dial's packed argument is link | lanes << 8 | rate << 16. Bits above
 * 23 refuse. Returns 1 when the fields unpack. */
static inline uint32_t rb_dls_unpack(uint32_t packed, uint32_t *link,
                                     uint32_t *lanes, uint32_t *rate) {
    if (packed >> 24) { return 0u; }
    *link  = packed & 0xffu;
    *lanes = (packed >> 8) & 0xffu;
    *rate  = (packed >> 16) & 0xffu;
    return 1u;
}

/* C1: the cfg the callee reads. Everything is zero except the rate dword at +4
 * (little-endian), the lane count byte at +0xc, and nothing at +0x28, so no
 * optional field is filled. */
static inline void rb_dls_fill_cfg(uint8_t *cfg, uint32_t lanes, uint32_t rate) {
    uint32_t i;
    for (i = 0u; i < RB_DLS_CFG_BYTES; i++) { cfg[i] = 0u; }
    cfg[RB_DLS_CFG_RATE_OFF + 0] = (uint8_t)(rate & 0xffu);
    cfg[RB_DLS_CFG_RATE_OFF + 1] = (uint8_t)((rate >> 8) & 0xffu);
    cfg[RB_DLS_CFG_RATE_OFF + 2] = (uint8_t)((rate >> 16) & 0xffu);
    cfg[RB_DLS_CFG_RATE_OFF + 3] = (uint8_t)((rate >> 24) & 0xffu);
    cfg[RB_DLS_CFG_LANES_OFF] = (uint8_t)(lanes & 0xffu);
}

/* The plan. Priority is the order below: a refusal earlier in the list wins.
 * LIST needs only the controller chain and the dc; it does not need the
 * function (P14), so the link readout works even when the function check fails.
 * Lanes and rate are looked at for SET only. */
static inline uint32_t rb_dls_plan(const struct rb_dls_in *in) {
    if (!in->armed)                                     { return RB_DLS_V_DISARMED; }
    if (!in->osOk)                                      { return RB_DLS_V_OS_UNMEASURED; }
    if (in->op != RB_DLS_OP_LIST && in->op != RB_DLS_OP_SET &&
        in->op != RB_DLS_OP_CLEAR)                      { return RB_DLS_V_OP_BAD; }      /* P3 */
    if (!in->ctrlOk)                                    { return RB_DLS_V_NO_CONTROLLER; } /* P4 */
    if (!in->chainOk)                                   { return rb_dls_chain_verdict(in->chainStage); } /* P5 */
    if (!in->dcOk)                                      { return RB_DLS_V_DC_REFUSED; }    /* P9 */
    if (in->op == RB_DLS_OP_LIST)                       { return RB_DLS_V_LISTED; }      /* P14 */
    if (!in->fnTextOk)                                  { return RB_DLS_V_FN_TEXT; }     /* P6 */
    if (!in->prologueOk)                                { return RB_DLS_V_PROLOGUE; }    /* P7 */
    if (!in->vtableOk)                                  { return RB_DLS_V_VTABLE; }      /* P8 */
    if (in->idx >= in->linkCount)                       { return RB_DLS_V_LINK_IDX; }    /* P10 */
    if (!in->linkPtrOk)                                 { return RB_DLS_V_LINK_PTR; }    /* P11 */
    if (in->op != RB_DLS_OP_LIST) {
        const uint32_t sv = rb_dls_sig_verdict(in->linkSig);
        if (sv != RB_DLS_V_UNSET)                       { return sv; }                       /* P15, P16 */
    }
    if (in->op == RB_DLS_OP_SET) {
        if (!rb_dls_lanes_ok(in->lanes))                { return RB_DLS_V_LANES; }       /* P12 */
        if (!rb_dls_rate_ok(in->rate))                  { return RB_DLS_V_RATE; }        /* P13 */
    }
    return RB_DLS_V_READY;
}

/* Is a verdict one of the success codes a dial reports as accepted? */
static inline uint32_t rb_dls_accepted(uint32_t v) {
    return (v == RB_DLS_V_LISTED || v == RB_DLS_V_CALLED || v == RB_DLS_V_CLEARED)
           ? 1u : 0u;
}

#endif /* RB_DPLINKSET_H */
