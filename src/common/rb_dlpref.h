/* rb_dlpref.h - 3dlp: -rbgpudallinkpref, the DP link preference for EXTERNAL links.
 *
 * WHY. At boot the external sink is trained at 1 lane, rate 0x06 (RBR), while its
 * DPCD cap reads 2 lanes, rate 0x14. The training code takes the preference at
 * dc_link+0x9c (lane dword) / +0xa0 (rate dword) when both are non-zero, and the
 * cap at +0x70 otherwise (getter VA 0xc0c8134). Changing the preference at runtime
 * (3dls) does not retrain the link, so the preference has to be right before boot
 * training. This dial-free route sets it from the start.
 *
 * WHAT IS ROUTED (25G342, build/re/fb.dis; both stripped, found from the named
 * anchor initWithController by fixed deltas, prologue bytes checked, rule 41):
 *   SET  VA 0xc0c7fd0  dc_link_set_preferred_training_settings
 *        rdi = dc, rsi = dc_link_settings (16 bytes, lane dword at +0, rate dword
 *        at +4) or NULL, rdx = lt overrides, rcx = dc_link, r8b = skip retrain.
 *        It copies rsi to link+0x9c..+0xab (NULL zeroes it), then, when skip is 0,
 *        tail-calls c0c7f13, which retrains from link+0x9c. Callers: 0xbfbc0c1 and
 *        0xbfbc194 only, both in the srv->vt[0xb8] function (0xbfbbfea).
 *   GET  VA 0xc0c8134  preferred-or-cap getter (rdi = dc_link). Callers 0xbfbcf29
 *        and 0xc0e7057; each passes the result to 0xc0c8086, the link programmer.
 *
 * WHY THE GETTER TOO. Other code writes link+0x9c/+0xa0 before training and is not
 * reached by the setter: the fail-safe verify path 0xbfbef40 zeroes both after it
 * calls srv->vt[0xb8] with NULL (stores at 0xbfbf1a4 and 0xbfbf1ab), and block copies
 * 0xbfe14e4 and 0xbfe27f6 write the same words. A zero there makes the getter return
 * the cap, so the setter alone does not hold the value. The getter is the one read
 * that every training path goes through, so it is where the value is held: for an
 * external DP link the getter returns a kext buffer holding the same 16 bytes with
 * the lane and rate dwords replaced. The link is not written.
 *
 * WHAT THIS FILE DECIDES. Pure logic only: the plan, the merge, the index search,
 * the prologue table. src/plugin/kern_start.cpp reads memory and routes.
 *
 * Guards (named for the break-it sweep, rule 48; tools/hosttest/dlpref_test.c):
 *   Q1 disarmed refuses          Q2 OS not measured refuses
 *   Q3 function text refused     Q4 prologue mismatch refused
 *   Q5 link pointer refused      Q6 eDP / LVDS refused (the internal panel)
 *   Q7 non-DP signal refused     Q8 DP and DP MST replaced
 *   M1 merge: NULL input zeroes the other 8 bytes; non-NULL keeps them
 *   M2 merge: lanes at +0, rate at +4, little-endian
 *   I1 index search: found, absent, and count 0
 *   S1 the default lanes and rate are table values (plan refuses otherwise)
 *   A1 anchor + delta is the verified VA for both functions
 *   R1 prologue tables equal the bytes in build/re (skipped when absent)
 */
#ifndef RB_DLPREF_H
#define RB_DLPREF_H

#include <stdint.h>
#include <string.h>
#include "rb_fbstubs.h"    /* RB_FBSTUBS_TEXT_FLOOR, RB_FBSTUBS_HEAP_FLOOR */
#include "rb_dplinkset.h"  /* anchor, ptr rule, link sig constants, lanes/rate tables */

/* Static facts, AMDRadeonX6000Framebuffer 25G342. */
#define RB_DLP_SET_VA          0xc0c7fd0ULL
#define RB_DLP_GET_VA          0xc0c8134ULL
#define RB_DLP_SET_DELTA       (RB_DLP_SET_VA - RB_DLS_ANCHOR_VA)   /* A1 */
#define RB_DLP_GET_DELTA       (RB_DLP_GET_VA - RB_DLS_ANCHOR_VA)   /* A1 */
#define RB_DLP_SET_PROLOGUE_N  20u   /* ends after `lea 0xb0(%rcx),%rdi`, whole insns  */
#define RB_DLP_GET_PROLOGUE_N  14u   /* ends after `cmpl $0,0x9c(%rdi)`, whole insn   */

/* The bytes at the two functions (R1). SET: push rbp; mov rsp,rbp; mov rcx,rax;
 * mov rsi,r9; mov rdi,r10; lea 0xb0(%rcx),%rdi. GET: push rbp; mov rsp,rbp;
 * mov rdi,rax; cmpl $0,0x9c(%rdi). Neither holds a branch or a RIP-relative
 * operand in the displaced bytes. */
static const uint8_t rb_dlp_set_prologue[RB_DLP_SET_PROLOGUE_N] = {
    0x55, 0x48, 0x89, 0xe5, 0x48, 0x89, 0xc8, 0x49, 0x89, 0xf1,
    0x49, 0x89, 0xfa, 0x48, 0x8d, 0xb9, 0xb0, 0x00, 0x00, 0x00
};
static const uint8_t rb_dlp_get_prologue[RB_DLP_GET_PROLOGUE_N] = {
    0x55, 0x48, 0x89, 0xe5, 0x48, 0x89, 0xf8, 0x83, 0xbf, 0x9c,
    0x00, 0x00, 0x00, 0x00
};

/* The replacement: 2 lanes, rate 0x0a (HBR, 2.7 Gbps). Boot-arg -rbgpudallinkpref. */
#define RB_DLP_LANES_DEF       2u
#define RB_DLP_RATE_DEF        0x0au
/* 3bnd-fk: -rbgpudalhbr2 asks for HBR2 (0x14, 5.4 Gbps): 4.32 Gbps of HBR x2 payload
 * does not carry 1080p above 60 Hz. The fail-safe cap (rb_dallink.h) stays HBR. */
#define RB_DLP_RATE_HBR2       0x14u
static inline uint32_t rb_dlp_rate(uint32_t hbr2) { return hbr2 ? RB_DLP_RATE_HBR2 : RB_DLP_RATE_DEF; }
#define RB_DLP_BUF_BYTES      16u   /* the dc_link_settings the callee copies       */
#define RB_DLP_SLOTS           4u   /* getter return buffers, used round robin      */
#define RB_DLP_IDX_NONE        0xffu

/* Verdicts. */
#define RB_DLP_V_UNSET         0u
#define RB_DLP_V_DISARMED      1u
#define RB_DLP_V_OS_UNMEASURED 2u
#define RB_DLP_V_FN_TEXT       3u
#define RB_DLP_V_PROLOGUE      4u
#define RB_DLP_V_LINK_PTR      5u
#define RB_DLP_V_PANEL         6u     /* Q6: eDP or LVDS, the internal panel          */
#define RB_DLP_V_NOT_DP        7u     /* Q7: any signal that is not DP / DP MST       */
#define RB_DLP_V_REPLACE       8u     /* Q8: replace the lanes and rate               */
#define RB_DLP_V_CFG_BAD       9u     /* S1: a default is not a table value           */

/* The plan's input. Each flag is 0 or 1, computed by the kext. */
struct rb_dlp_in {
    uint32_t armed;
    uint32_t osOk;
    uint32_t fnTextOk;     /* the function is inside kext text                  */
    uint32_t prologueOk;   /* its bytes match the table                         */
    uint32_t linkPtrOk;    /* the dc_link pointer is sane                       */
    uint32_t linkSig;      /* dc_link+0x38, the connector signal                */
};

/* Q1..Q8, in priority order. */
static inline uint32_t rb_dlp_plan(const struct rb_dlp_in *in) {
    if (!in->armed)                       { return RB_DLP_V_DISARMED; }       /* Q1 */
    if (!in->osOk)                        { return RB_DLP_V_OS_UNMEASURED; } /* Q2 */
    if (!in->fnTextOk)                    { return RB_DLP_V_FN_TEXT; }       /* Q3 */
    if (!in->prologueOk)                  { return RB_DLP_V_PROLOGUE; }      /* Q4 */
    if (!in->linkPtrOk)                   { return RB_DLP_V_LINK_PTR; }      /* Q5 */
    {
        const uint32_t sv = rb_dls_sig_verdict(in->linkSig);  /* P15/P16 of 3dls */
        if (sv == RB_DLS_V_PANEL)         { return RB_DLP_V_PANEL; }         /* Q6 */
        if (sv != RB_DLS_V_UNSET)         { return RB_DLP_V_NOT_DP; }        /* Q7 */
    }
    if (!rb_dls_lanes_ok(RB_DLP_LANES_DEF) || !rb_dls_rate_ok(RB_DLP_RATE_DEF)) {
        return RB_DLP_V_CFG_BAD;                                             /* S1 */
    }
    return RB_DLP_V_REPLACE;                                                 /* Q8 */
}

/* M1, M2: the 16 bytes the callee copies. `orig` is NULL or 16 readable bytes.
 * NULL zeroes the rest; a pointer keeps bytes 8..15. Lanes go to +0 and rate to +4,
 * little-endian. */
static inline void rb_dlp_merge(uint8_t out[RB_DLP_BUF_BYTES], const void *orig,
                                uint32_t lanes, uint32_t rate) {
    if (orig) { memcpy(out, orig, RB_DLP_BUF_BYTES); }
    else      { memset(out, 0, RB_DLP_BUF_BYTES); }
    out[0] = (uint8_t)(lanes & 0xffu);
    out[1] = (uint8_t)((lanes >> 8) & 0xffu);
    out[2] = (uint8_t)((lanes >> 16) & 0xffu);
    out[3] = (uint8_t)((lanes >> 24) & 0xffu);
    out[4] = (uint8_t)(rate & 0xffu);
    out[5] = (uint8_t)((rate >> 8) & 0xffu);
    out[6] = (uint8_t)((rate >> 16) & 0xffu);
    out[7] = (uint8_t)((rate >> 24) & 0xffu);
}

/* I1: the index of `link` in dc->links[0..count), or RB_DLP_IDX_NONE. */
static inline uint32_t rb_dlp_find_index(const uint64_t *links, uint32_t count,
                                         uint64_t link) {
    uint32_t i;
    if (!links || link == 0u) { return RB_DLP_IDX_NONE; }
    for (i = 0u; i < count && i < RB_DLS_MAX_LINKS_PUB; i++) {
        if (links[i] == link) { return i; }
    }
    return RB_DLP_IDX_NONE;
}

/* Round-robin slot for the getter's return buffer. */
static inline uint32_t rb_dlp_slot(uint32_t n) { return n % RB_DLP_SLOTS; }

/* Does the 20-byte SET prologue or the 14-byte GET prologue match? */
static inline uint32_t rb_dlp_set_prologue_eq(const uint8_t *p) {
    if (!p) { return 0u; }
    return memcmp(p, rb_dlp_set_prologue, RB_DLP_SET_PROLOGUE_N) == 0 ? 1u : 0u;
}
static inline uint32_t rb_dlp_get_prologue_eq(const uint8_t *p) {
    if (!p) { return 0u; }
    return memcmp(p, rb_dlp_get_prologue, RB_DLP_GET_PROLOGUE_N) == 0 ? 1u : 0u;
}

#endif /* RB_DLPREF_H */
