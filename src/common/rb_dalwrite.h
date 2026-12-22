/* rb_dalwrite.h - 3daw: DAL write safety wall & scoped AUX2 pass-through.
 *
 * Pure freestanding C shared between the plugin and hosttest.
 * Every boundary and invariant is tested in tools/hosttest/dalwrite_test.c.
 */
#ifndef RB_DALWRITE_H
#define RB_DALWRITE_H

#include <stdint.h>
#include "rb_dcn_addr.h"
#include "rb_dig2_allow.h"   /* 3bnd-r: DIG2 / DP2 allowlist */
#include "rb_portmap.h"
#include "rb_pipe_allow.h"   /* 3bnd-t: display pipes 1..3 allowlist */

/* Always-on write safety wall reason codes. */
#define RB_DAW_WALL_NONE  0u
#define RB_DAW_WALL_PHY   1u  /* DPCS/RDPCS wedge band [0x5de8..0x624e]        */
#define RB_DAW_WALL_DMCUB 2u  /* Pre-OS DMCUB [0x3638..0x36ff]                 */
#define RB_DAW_WALL_SMU   3u  /* Navi21 SMU11 mailbox (0x16273/0x16274/0x1628a)*/
#define RB_DAW_WALL_PANEL 4u  /* Pipe 0 / eDP panel owned by RBAMDFramebuffer  */
#define RB_DAW_WALL_PIPE  5u  /* 3bnd-u: OTG1 H/V totals, the pipe arm only    */

/* Unified write gate outcomes. */
#define RB_DAW_DEC_DROP           0u
#define RB_DAW_DEC_WALL           1u
#define RB_DAW_DEC_PASS           2u
#define RB_DAW_DEC_REDIRECT       3u
#define RB_DAW_DEC_BLOCK          4u
#define RB_DAW_DEC_UNTRANSLATABLE 5u

/* Non-zero wall reason if `abs_dw` must NEVER be written by Apple's DAL. */
static inline uint32_t rb_daw_wall_reason(uint32_t abs_dw)
{
    /* 1. RDPCS/DPCS wedge band (undefined DPCS 3.0.0 offsets + PHY regs). */
    if (abs_dw >= 0x5de8u && abs_dw <= 0x624eu)
        return RB_DAW_WALL_PHY;

    /* 2. DMCUB block (BASE_IDX 2 0x0178..0x023f -> abs 0x3638..0x36ff). */
    if (abs_dw >= 0x3638u && abs_dw <= 0x36ffu)
        return RB_DAW_WALL_DMCUB;

    /* 3. Navi21 SMU11 mailbox registers (rembrandt uses SMU13). */
    if (abs_dw == 0x16273u || abs_dw == 0x16274u || abs_dw == 0x1628au)
        return RB_DAW_WALL_SMU;

    /* 4. Pipe 0 / internal eDP panel owned by RBAMDFramebuffer. */
    if ((abs_dw >= 0x5410u && abs_dw <= 0x542bu) || /* DP_AUX0              */
        (abs_dw >= 0x4feau && abs_dw <= 0x5062u) || /* OTG0 (BASE_IDX 2): 0x4fea..0x5062 (3bnd-u; was 0x5000..0x506f, which walled OTG1 H/V and left 0x4fea..0x4fff open) */
        abs_dw == 0x3616u ||                        /* OTG0_INTERRUPT_DEST (3bnd-u) */
        (abs_dw >= 0x0140u && abs_dw <= 0x0143u) || /* OTG0 pixel rate (b1) */
        (abs_dw >= 0x3aa0u && abs_dw <= 0x3b3fu) || /* HUBP0/HUBPREQ0/RET0  */
        (abs_dw >= 0x5540u && abs_dw <= 0x563fu) || /* DIG0 + DP0           */
        (abs_dw >= 0x63d0u && abs_dw <= 0x63efu) || /* PWRSEQ0              */
        (abs_dw >= 0x5d48u && abs_dw <= 0x5d4bu) || /* DCN 3.0.2 BL_PWM     */
        (abs_dw >= 0x5d90u && abs_dw <= 0x5d93u) || /* DC_GPIO_DDC1         */
        abs_dw == 0x5dd6u)                          /* DC_GPIO_AUX_CTRL_0   */
        return RB_DAW_WALL_PANEL;

    return RB_DAW_WALL_NONE;
}

/* Surgical AUX2 allowlist for USB-C external display DPCD/EDID probing. */
static inline int rb_daw_is_aux2(uint32_t abs_dw)
{
    if (abs_dw >= 0x5448u && abs_dw <= 0x545fu)     /* DP_AUX2_*            */
        return 1;
    if (abs_dw >= 0x5d98u && abs_dw <= 0x5d9bu)     /* DC_GPIO_DDC3_*       */
        return 1;
    if (abs_dw == 0x5dd8u)                          /* DC_GPIO_AUX_CTRL_2   */
        return 1;
    return 0;
}

/* 3bnd-d: -rbgpudaldmub. The DMCUB block is the wall range
 * [0x3638..0x36ff] = DMU segment 2 base 0x34c0 + BASE_IDX 2 offsets
 * 0x178..0x23f. Offsets below are third_party/linux-ref/dcn_3_1_2_offset.h
 * regDMCUB_* at BASE_IDX 2, verified by tools/hosttest (dalwrite_test.c). The
 * window also holds DP_DPHY registers (0x36d4 = regDP_DPHY_SYM320_..._STATUS3),
 * RBBMIF_* and the holes 0x186..0x18d, 0x194..0x195, 0x1f3..0x1f5, 0x1fe, and
 * the MPCC block's offsets 0x201..0x23f: none of those is allowed. */
#define RB_DMUB_SEG2_BASE        0x34c0u
#define RB_DMUB_CNTL_ABS         0x36b6u  /* DMCUB_CNTL    0x1f6 */
#define RB_DMUB_CNTL2_ABS        0x36c0u  /* DMCUB_CNTL2   0x200 */
#define RB_DMUB_SCRATCH0_ABS     0x36a3u  /* DMCUB_SCRATCH0 0x1e3 */
#define RB_DMUB_SCRATCH7_ABS     0x36aau  /* DMCUB_SCRATCH7 0x1ea - the version word (3bnd-h, read only) */
#define RB_DMUB_SCRATCH14_ABS    0x36b1u  /* DMCUB_SCRATCH14 0x1f1 - boot options word (3bnd-bb, read only) */
#define RB_DMUB_INBOX1_WPTR_ABS  0x3696u  /* DMCUB_INBOX1_WPTR 0x1d6 */
#define RB_DMUB_INBOX1_RPTR_ABS  0x3697u  /* DMCUB_INBOX1_RPTR 0x1d7 */
#define RB_DMUB_CNTL_ENABLE      0x00010000u /* DMCUB_CNTL bit 16 DMCUB_ENABLE */
#define RB_DMUB_CNTL2_SOFT_RESET 0x00000001u /* DMCUB_CNTL2 bit 0 */

/* Release statuses published as dmub_rel_status. 0 = never reached. */
#define RB_DMUB_REL_NONE     0u  /* no DMCUB_CNTL enable write seen yet   */
#define RB_DMUB_REL_CLEARED  1u  /* bit 0 was set and was cleared          */
#define RB_DMUB_REL_ALREADY  2u  /* bit 0 already clear; nothing written  */
#define RB_DMUB_REL_NOSELF   3u  /* no register-access object to read with */
#define RB_DMUB_REL_NOROUTE  4u  /* enable came through a non-writeReg32 route */
#define RB_DMUB_REL_STILLSET 5u  /* cleared write read back with bit 0 set */

/* True when a DMCUB_CNTL write value carries DMCUB_ENABLE (bit 16). */
static inline int rb_dmub_enable_set(uint32_t cntl_val)
{
    return (cntl_val & RB_DMUB_CNTL_ENABLE) != 0u;
}

/* Inside the DMCUB wall window [0x3638..0x36ff]. */
static inline int rb_daw_is_dmub_window(uint32_t abs_dw)
{
    return (abs_dw >= 0x3638u && abs_dw <= 0x36ffu) ? 1 : 0;
}

/* Allowlist: every regDMCUB_* at BASE_IDX 2, as contiguous offset ranges:
 *   0x17a            DMCUB_RBBMIF_SEC_CNTL
 *   0x18e..0x193     REGION0..2 OFFSET (+HIGH)
 *   0x196..0x1f2     REGION4..7, TOP_ADDRESS, REGION3 CW*, INTERRUPT, INBOX/
 *                    OUTBOX, TIMER, SCRATCH0..15
 *   0x1f6..0x1fd     DMCUB_CNTL, GPINT_DATAIN0/1, DATAOUT, faults, LS_WAKE,
 *                    MEM_PWR, TIMER_CURRENT
 *   0x1ff            DMCUB_PROC_ID
 *   0x200            DMCUB_CNTL2
 * Not allowed: 0x17f..0x185 (RBBMIF_*), every hole, 0x201..0x23f. */
static inline int rb_daw_dmub_allowed(uint32_t abs_dw)
{
    uint32_t off;
    if (!rb_daw_is_dmub_window(abs_dw))
        return 0;
    off = abs_dw - RB_DMUB_SEG2_BASE;
    if (off == 0x17au)
        return 1;
    if (off >= 0x18eu && off <= 0x193u)
        return 1;
    if (off >= 0x196u && off <= 0x1f2u)
        return 1;
    if (off >= 0x1f6u && off <= 0x1fdu)
        return 1;
    if (off == 0x1ffu || off == 0x200u)
        return 1;
    return 0;
}

/* DMCUB_CNTL2 decision. Returns RB_DMUB_REL_CLEARED with *out = the value to
 * write (bit 0 cleared, every other bit kept), or RB_DMUB_REL_ALREADY with
 * *out = the input and no write. */
static inline uint32_t rb_dmub_release_decide(uint32_t cntl2, uint32_t *out)
{
    if (out) { *out = cntl2; }
    if ((cntl2 & RB_DMUB_CNTL2_SOFT_RESET) == 0u)
        return RB_DMUB_REL_ALREADY;
    if (out) { *out = cntl2 & ~RB_DMUB_CNTL2_SOFT_RESET; }
    return RB_DMUB_REL_CLEARED;
}

/* A readback after the clearing write. 1 when bit 0 is now clear. */
static inline int rb_dmub_readback_ok(uint32_t cntl2_after)
{
    return (cntl2_after & RB_DMUB_CNTL2_SOFT_RESET) == 0u ? 1 : 0;
}

/* 3bnd-f: the release can run from ANY route that carries the DMCUB_CNTL
 * enable write. Every route is published, because a route that says nothing
 * is indistinguishable from one that was never taken (rule 14).
 *
 * The register-access object is the one `this` of AmdRegisterAccess::writeReg32
 * (2- and 4-arg) and readValidateReg32, which are all methods of the SAME
 * class, so one captured object serves all three. The atom and BIOS routes
 * are different classes (AmdDalHelper, AmdBiosParserHelper) and never supply
 * it. Their OFFSET units are the accessor's units, `enc` of the gate, not the
 * units of the route that carried the write: a BIOS write arrives as a byte
 * offset, and the accessor it would be read back through takes dwords. */
#define RB_DMUB_ROUTE_NONE   0xffffffffu /* no enable write seen yet           */
#define RB_DMUB_ROUTE_W2     2u          /* AmdRegisterAccess::writeReg32 2-arg */
#define RB_DMUB_ROUTE_W4     4u          /* AmdRegisterAccess::writeReg32 4-arg */
#define RB_DMUB_ROUTE_ATOM   6u          /* AmdDalHelper::dalAtomWriteRegister32 */
#define RB_DMUB_ROUTE_BIOS   8u          /* AmdBiosParserHelper::writeReg32      */

/* Published wherever a value was never read: a seed must not look like a
 * reading. Also the rejected-arg sentinel (unknown units). */
#define RB_DMUB_UNREAD       0xffffffffu
#define RB_DMUB_ARG_BAD      0xffffffffu

/* Self capture. Floors: rule 19 (kalloc'd objects and kext symbols). */
#define RB_DMUB_SELF_FLOOR   0xffffff8000000000ull
#define RB_DMUB_VT_FLOOR     0xffffff7f80000000ull
#define RB_DMUB_VT_CEIL      0xffffff8000000000ull
#define RB_DMUB_SELF_NONE    0u  /* never captured                          */
#define RB_DMUB_SELF_NULL    1u  /* NULL self                               */
#define RB_DMUB_SELF_HEAP    2u  /* below the kalloc floor or misaligned    */
#define RB_DMUB_SELF_VT      3u  /* vtable word not inside the kext band    */
#define RB_DMUB_SELF_OK      4u  /* captured                                */
#define RB_DMUB_SELF_GONE    5u  /* vtable word changed since capture       */

/* Bounds. A retry is one release attempt; a sample is one periodic read set. */
#define RB_DMUB_RETRY_MAX    64u
#define RB_DMUB_SAMPLE_MAX   32u

/* Arg for one DMCUB register in the accessor's units. Only the two real units
 * are answered; NONE (or an unknown value) is RB_DMUB_ARG_BAD, never a dword. */
static inline uint32_t rb_dmub_arg(uint32_t abs_dw, uint32_t enc)
{
    if (enc == RB_DCN_ENC_DWORD)
        return abs_dw;
    if (enc == RB_DCN_ENC_BYTE)
        return abs_dw << 2;
    return RB_DMUB_ARG_BAD;
}

/* Why a captured object is or is not usable. The vtable word is read by the
 * caller only after the self floor and alignment hold, so `vt` is 0 when it
 * was not read. */
static inline uint32_t rb_dmub_self_why(uint64_t self, uint64_t vt)
{
    if (self == 0u)
        return RB_DMUB_SELF_NULL;
    if (self < RB_DMUB_SELF_FLOOR || (self & 7u) != 0u)
        return RB_DMUB_SELF_HEAP;
    if (vt < RB_DMUB_VT_FLOOR || vt >= RB_DMUB_VT_CEIL)
        return RB_DMUB_SELF_VT;
    return RB_DMUB_SELF_OK;
}

/* Before every use: the object's vtable word must still be the one captured.
 * A captured vtable of 0 never matches. */
static inline int rb_dmub_self_still(uint64_t vt_now, uint64_t vt_captured)
{
    return (vt_captured != 0u && vt_now == vt_captured) ? 1 : 0;
}

/* The value to publish for a CNTL2 reading: the value only if it was read. */
static inline uint32_t rb_dmub_cntl2_publish(uint32_t read_ok, uint32_t value)
{
    return read_ok ? value : RB_DMUB_UNREAD;
}

/* One retry of a release that found no usable self. Runs only while the last
 * CNTL value still carries ENABLE, and stops at RB_DMUB_RETRY_MAX attempts. */
static inline int rb_dmub_retry_go(uint32_t pending, uint32_t enable_last,
                                   uint32_t have_self, uint32_t retries)
{
    return (pending != 0u && enable_last != 0u && have_self != 0u &&
            retries < RB_DMUB_RETRY_MAX) ? 1 : 0;
}

/* One more periodic sample while the budget lasts. */
static inline int rb_dmub_sample_due(uint32_t samples)
{
    return samples < RB_DMUB_SAMPLE_MAX ? 1 : 0;
}

/* 3bnd-l: the LIVE sampler (uncapped, periodic) runs on this cadence. */
#define RB_DMUB_LIVE_MS 2000u

/* 3bnd-l: did the inbox read pointer MOVE since the previous live sample? Only
 * a change counts; there is no first sample to compare against until one live
 * read has been taken (have_prev 0 is "no previous", never "advanced"). */
static inline uint32_t rb_dmub_live_advanced(uint32_t have_prev, uint32_t prev, uint32_t now)
{
    return (have_prev != 0 && prev != now) ? 1u : 0u;
}

/* 3bnd-r: -rbgpudaldig2. The DIG2 / DP2 allowlist (src/common/rb_dig2_allow.h,
 * generated from dcn_3_1_2_offset.h by tools/re/dig2_allow_gen.py). Input is an
 * absolute BAR5 dword that is already a 3.1.2 destination. */
static inline int rb_dig2_allowed(uint32_t dw)
{
    uint32_t lo = 0u, hi = RB_DIG2_ALLOW_COUNT;

    while (lo < hi) {
        const uint32_t mid = lo + ((hi - lo) / 2u);
        const uint32_t key = rb_dig2_allow_tbl[mid];
        if (key == dw)
            return 1;
        if (key < dw) { lo = mid + 1u; } else { hi = mid; }
    }
    return 0;
}

/* 1 if rb_dig2_allow_tbl is sorted strictly ascending. Takes the table so the
 * hosttest can feed it a broken one (rule 48). */
static inline int rb_dig2_allow_sorted(const uint32_t *tbl, uint32_t count)
{
    uint32_t i;
    if (!tbl || count == 0u)
        return 0;
    for (i = 1u; i < count; i++) {
        if (tbl[i] <= tbl[i - 1u])
            return 0;
    }
    return 1;
}

/* 3bnd-t: -rbgpudalpipe. Membership in rb_pipe_allow_tbl (display pipes 1..3,
 * the DOMAIN1..3 power gates and the DCCG clocks of OTG1..3 / DP DTO 1..3 /
 * DPPCLK1..3 / SYMCLKC). Same binary search as rb_dig2_allowed. Instance 0 and
 * every global register are not in the table, by construction (the generator
 * refuses them). */
static inline int rb_pipe_allowed(uint32_t dw)
{
    uint32_t lo = 0u, hi = RB_PIPE_ALLOW_COUNT;

    while (lo < hi) {
        const uint32_t mid = lo + ((hi - lo) / 2u);
        const uint32_t key = rb_pipe_allow_tbl[mid];
        if (key == dw)
            return 1;
        if (key < dw) { lo = mid + 1u; } else { hi = mid; }
    }
    return 0;
}

/* 3bnd-t: the pipe arm is ON only when the DIG2 route is open AND the units are
 * declared (rbgpudalenc=). Any other combination is refused, and the pipe table
 * is then never consulted. The plugin computes g_dal_pipe with this. */
static inline uint32_t rb_pipe_arm_ok(uint32_t dig2_armed, uint32_t wanted, uint32_t enc)
{
    return (dig2_armed != 0u && wanted != 0u && enc != RB_DCN_ENC_NONE) ? 1u : 0u;
}

/* 3bnd-t: 1 if rb_pipe_allow_tbl is sorted strictly ascending (hosttest feeds
 * this a broken table, rule 48). */
static inline int rb_pipe_allow_sorted(const uint32_t *tbl, uint32_t count)
{
    return rb_dig2_allow_sorted(tbl, count);
}

/* 3bnd-r: the verdict for a DIG2/DP2 candidate whose FINAL destination is
 * `dest`. `allow` is the allowlist answer for `dest`; `moved` says the
 * translation moved the write. A walled destination is WALL, never PASS. */
static inline uint32_t rb_daw_dig2_verdict(uint32_t dest, int allow, int moved,
                                           uint32_t *wall_reason)
{
    uint32_t wr;

    if (!allow)
        return RB_DAW_DEC_DROP;
    wr = rb_daw_wall_reason(dest);
    if (wr != RB_DAW_WALL_NONE) {
        if (wall_reason) { *wall_reason = wr; }
        return RB_DAW_DEC_WALL;
    }
    return moved ? RB_DAW_DEC_REDIRECT : RB_DAW_DEC_PASS;
}

/* 3bnd-r: the DIG2/DP2 route. Only reached with pass_all == 0, after the source
 * walls. The destination is the remap target when -rbgpudalremap is on, the
 * source otherwise. A destination the translation refuses (BLOCK: a denied
 * Navi21 offset with no 3.1.2 home) is never looked up in the allowlist, so a
 * Navi21 address that happens to equal an allowed 3.1.2 one cannot slip
 * through. Every non-pass outcome is DROP here, as the pass_all==0 path always
 * was. `dw` is the source dword. */
/* 3bnd-gu: bits of the `pass_dig2` flags beyond "route open" (any non-zero).
 * HPD: the external port's hot-plug interrupt control. Apple's driver enables
 * it through this register; dropped, plug and unplug are never reported. Only
 * HPD2 (this board's USB-C); HPD0, the panel's, stays refused. */
#define RB_DAW_DIG2_ROUTE  1u
#define RB_DAW_DIG2_HPD    2u
#define RB_DAW_HPD2_INT    0x53e5u
/* 3bnd-gx: bits 4..6 of the flags name the external port (0 = 2, this board's).
 * A register is looked up as the port-2 one it corresponds to (rb_portmap), so
 * the allowlists below serve any port; the walls still see the real address. */
#define RB_DAW_DIG2_PORT(p)    ((uint32_t)(p) << 4)
#define RB_DAW_DIG2_PORT_MASK  0x70u
static inline uint32_t rb_daw_port_of(uint32_t flags)
{
    const uint32_t p = (flags & RB_DAW_DIG2_PORT_MASK) >> 4;
    return p == 0u ? RB_PORT_DEFAULT : p;
}
/* 3bnd-gw: bit 0 acknowledges, bit 16 enables. The status is latched from boot
 * and Apple's driver enables without acknowledging, so no interrupt follows.
 * Linux acknowledges when it arms the pin; so does this. */
static inline uint32_t rb_daw_hpd_ack(uint32_t dw, uint32_t val)
{
    return (dw == RB_DAW_HPD2_INT && (val & 0x10000u) != 0u) ? (val | 1u) : val;
}

/* 3bnd-t: the same route with the pipe arm. `pass_pipe` adds the display pipe
 * allowlist (rb_pipe_allow_tbl) to the DIG2 one. The caller only sets it with
 * the DIG2 route open. Walls and the Navi21 BLOCK order are unchanged. */
static inline uint32_t rb_daw_dig2_route_ext(uint32_t arg, uint32_t enc, uint32_t dw,
                                             uint32_t remap, uint32_t pass_pipe,
                                             uint32_t *out, uint32_t *wall_reason)
{
    uint32_t act, dest;
    int moved = 0;
    int allow;

    if (remap != 0u) {
        act = rb_dcn_dal_action_enc(arg, enc, out);
        if (act == RB_DCN_ACT_UNTRANSLATABLE)
            return RB_DAW_DEC_UNTRANSLATABLE;
        if (act == RB_DCN_ACT_BLOCK)
            return RB_DAW_DEC_DROP;
        dest = (enc == RB_DCN_ENC_BYTE) ? (*out >> 2) : *out;
        moved = (act == RB_DCN_ACT_REDIRECT) ? 1 : 0;
    } else {
        if (out) { *out = arg; }
        if (rb_dcn_abs_is_denied(dw))
            return RB_DAW_DEC_DROP;
        dest = dw;
    }
    {
        const uint32_t as2 = rb_portmap(dest, rb_daw_port_of(pass_pipe));
        allow = rb_dig2_allowed(as2) ||
                ((pass_pipe & 1u) != 0u && rb_pipe_allowed(as2)) ||
                ((pass_pipe & RB_DAW_DIG2_HPD) != 0u && as2 == RB_DAW_HPD2_INT) ? 1 : 0;
    }
    return rb_daw_dig2_verdict(dest, allow, moved, wall_reason);
}

static inline uint32_t rb_daw_dig2_route(uint32_t arg, uint32_t enc, uint32_t dw,
                                         uint32_t remap, uint32_t *out,
                                         uint32_t *wall_reason)
{
    return rb_daw_dig2_route_ext(arg, enc, dw, remap, 0u, out, wall_reason);
}

/* Decide what to do with one DAL write (`arg`, encoded per `enc`).
 * `*out` is always written (re-encoded destination on REDIRECT, unchanged input
 * on all other outcomes). `*wall_reason` is always initialized to NONE or the
 * non-zero RB_DAW_WALL_* code when returning RB_DAW_DEC_WALL.
 * 3bnd-r: `pass_dig2` opens the DIG2/DP2 allowlist on the pass_all==0 path. */
/* 3bnd-t: the pipe arm is honoured only with the DIG2 route open (it is the
 * same machinery), so pass_pipe on its own answers exactly as before. */
/* 3bnd-u: OTG1 H/V totals (0x506a..0x506f, BASE_IDX 2). Not a source wall any
 * more, but only the pipe arm may write them: every other arm keeps the WALL it
 * had before, so -rbgpudalpass alone cannot move OTG1 timing. */
static inline int rb_daw_pipe_only(uint32_t abs_dw)
{
    return (abs_dw >= 0x506au && abs_dw <= 0x506fu) ? 1 : 0;
}

static inline uint32_t rb_daw_decide_ext(uint32_t arg, uint32_t enc,
                                         uint32_t pass_all, uint32_t pass_aux2,
                                         uint32_t pass_dmub, uint32_t pass_dig2,
                                         uint32_t pass_pipe, uint32_t remap,
                                         uint32_t *out, uint32_t *wall_reason)
{
    uint32_t dw, wr, act;
    const uint32_t pipe = (pass_dig2 != 0u && pass_pipe != 0u) ? 1u : 0u;

    if (out) { *out = arg; }
    if (wall_reason) { *wall_reason = RB_DAW_WALL_NONE; }

    if (pass_all == 0u && pass_aux2 == 0u && pass_dmub == 0u && pass_dig2 == 0u)
        return RB_DAW_DEC_DROP;

    /* 3bnd-d: the DMCUB arm ALONE. Only a named DMCUB_* register passes; every
     * other write is DROPPED, walled or not, exactly as with no arm at all, so
     * the PHY and panel walls cannot change the label of a dropped write here. */
    if (pass_all == 0u && pass_aux2 == 0u && pass_dig2 == 0u) {
        uint32_t dmw;
        if (enc == RB_DCN_ENC_DWORD) {
            dmw = arg;
        } else if (enc == RB_DCN_ENC_BYTE && (arg & 3u) == 0u) {
            dmw = arg >> 2;
        } else {
            return RB_DAW_DEC_DROP;
        }
        return rb_daw_dmub_allowed(dmw) ? RB_DAW_DEC_PASS : RB_DAW_DEC_DROP;
    }

    if (enc == RB_DCN_ENC_DWORD) {
        dw = arg;
    } else if (enc == RB_DCN_ENC_BYTE) {
        if (arg & 3u)
            return RB_DAW_DEC_UNTRANSLATABLE;
        dw = arg >> 2;
    } else {
        return RB_DAW_DEC_UNTRANSLATABLE;
    }

    wr = rb_daw_wall_reason(dw);

    /* 3bnd-d: the DMCUB window opens for named DMCUB_ registers only. With
     * the DMCUB arm alone, anything else in the window is dropped exactly as
     * it is today; with another arm also on, it stays a WALL as today. */
    if (wr == RB_DAW_WALL_DMCUB && pass_dmub != 0u && rb_daw_dmub_allowed(dw))
        return RB_DAW_DEC_PASS;

    if (wr != RB_DAW_WALL_NONE) {
        if (wall_reason) { *wall_reason = wr; }
        return RB_DAW_DEC_WALL;
    }

    if (rb_daw_pipe_only(dw) != 0 && pipe == 0u) {
        if (wall_reason) { *wall_reason = RB_DAW_WALL_PIPE; }
        return RB_DAW_DEC_WALL;
    }

    if (pass_all == 0u) {
        if (pass_aux2 != 0u && rb_daw_is_aux2(rb_portmap(dw, rb_daw_port_of(pass_dig2))))
            return RB_DAW_DEC_PASS;
        if (pass_dig2 != 0u)
            return rb_daw_dig2_route_ext(arg, enc, dw, remap, pipe | (pass_dig2 & (RB_DAW_DIG2_HPD | RB_DAW_DIG2_PORT_MASK)),
                                         out, wall_reason);
        return RB_DAW_DEC_DROP;
    }

    if (remap != 0u) {
        act = rb_dcn_dal_action_enc(arg, enc, out);
        if (act == RB_DCN_ACT_REDIRECT)
            return RB_DAW_DEC_REDIRECT;
        if (act == RB_DCN_ACT_BLOCK)
            return RB_DAW_DEC_BLOCK;
        if (act == RB_DCN_ACT_UNTRANSLATABLE)
            return RB_DAW_DEC_UNTRANSLATABLE;
        return RB_DAW_DEC_PASS;
    }

    return rb_dcn_abs_is_denied(dw) ? RB_DAW_DEC_BLOCK : RB_DAW_DEC_PASS;
}

/* Unchanged for every existing caller: the pipe arm is off. */
static inline uint32_t rb_daw_decide_full(uint32_t arg, uint32_t enc,
                                          uint32_t pass_all, uint32_t pass_aux2,
                                          uint32_t pass_dmub, uint32_t pass_dig2,
                                          uint32_t remap,
                                          uint32_t *out, uint32_t *wall_reason)
{
    return rb_daw_decide_ext(arg, enc, pass_all, pass_aux2, pass_dmub, pass_dig2,
                             0u, remap, out, wall_reason);
}

/* The DIG2-free decision, unchanged for every existing caller. */
static inline uint32_t rb_daw_decide_dmub(uint32_t arg, uint32_t enc,
                                          uint32_t pass_all, uint32_t pass_aux2,
                                          uint32_t pass_dmub, uint32_t remap,
                                          uint32_t *out, uint32_t *wall_reason)
{
    return rb_daw_decide_full(arg, enc, pass_all, pass_aux2, pass_dmub, 0u,
                              remap, out, wall_reason);
}

/* The DMCUB-free decision, unchanged for every existing caller. */
static inline uint32_t rb_daw_decide(uint32_t arg, uint32_t enc,
                                     uint32_t pass_all, uint32_t pass_aux2,
                                     uint32_t remap, uint32_t *out,
                                     uint32_t *wall_reason)
{
    return rb_daw_decide_dmub(arg, enc, pass_all, pass_aux2, 0u, remap,
                              out, wall_reason);
}

typedef struct {
    uint64_t aux2_w;
    uint32_t aux2_first;
    uint32_t aux2_last;
    uint64_t aux2_r;
    uint32_t aux2_stat_last;
    uint32_t wait_armed;
    uint32_t wait_routed;
    uint64_t wait_pass;
    uint64_t wait_skip;
    uint32_t wait_first;
    uint32_t wait_last;
    uint64_t wall_blk;
    uint32_t wall_first;
    uint64_t wall_phy;
    uint64_t wall_dmcub;
    uint64_t wall_smu;
    uint64_t wall_panel;
    uint64_t dmub_pass;       /* DMCUB_* writes passed (3bnd-d)             */
    uint64_t dmub_deny;       /* in-window writes that were not DMCUB_*     */
    uint64_t dmub_rel;        /* DMCUB_CNTL2 bit-0 clears performed         */
    uint32_t dmub_cntl_last;  /* last DMCUB_CNTL value that passed          */
    uint32_t dmub_c2_before;  /* DMCUB_CNTL2 read before the release        */
    uint32_t dmub_c2_after;   /* DMCUB_CNTL2 read after the release         */
    uint32_t dmub_rel_status; /* RB_DMUB_REL_*                              */
    uint32_t dmub_c2_read_ok; /* 1 once DMCUB_CNTL2 has been read (3bnd-f)  */
} rb_daw_state_t;

static inline int rb_daw_publish_due(uint64_t count)
{
    return (count == 1u || (count & 0xffu) == 0u) ? 1 : 0;
}

static inline int rb_daw_need_wait_route(uint32_t nowait_armed,
                                         uint32_t pass_all,
                                         uint32_t pass_aux2,
                                         uint32_t enc)
{
    if (nowait_armed == 0u || enc == RB_DCN_ENC_NONE)
        return 0;
    return (pass_all != 0u || pass_aux2 != 0u) ? 1 : 0;
}

/* 3bnd-d: the wait route is also wanted by the DMCUB arm ALONE, because an
 * allowed DMCUB_* wait must run for real (DAL restarts the DMCUB right after
 * its stop poll, so a short-circuited wait lets it restart before stopping).
 * With the DMCUB arm and no nowait arm the route passes every other wait
 * straight through to the original, which is stock behaviour. */
static inline int rb_daw_need_wait_route_full(uint32_t nowait_armed,
                                              uint32_t pass_all,
                                              uint32_t pass_aux2,
                                              uint32_t pass_dmub,
                                              uint32_t pass_dig2,
                                              uint32_t enc)
{
    if (enc == RB_DCN_ENC_NONE)
        return 0;
    /* 3bnd-r: an allowed DIG2/DP2 wait (link training polls) runs for real too. */
    if (pass_dmub != 0u || pass_dig2 != 0u)
        return 1;
    return rb_daw_need_wait_route(nowait_armed, pass_all, pass_aux2, enc);
}

static inline int rb_daw_need_wait_route_dmub(uint32_t nowait_armed,
                                              uint32_t pass_all,
                                              uint32_t pass_aux2,
                                              uint32_t pass_dmub,
                                              uint32_t enc)
{
    return rb_daw_need_wait_route_full(nowait_armed, pass_all, pass_aux2,
                                       pass_dmub, 0u, enc);
}

/* Decide whether generic_reg_wait(arg) should run for real instead of
 * returning early under -rbgpudalnowait. Returns 1 ONLY when a write to `arg`
 * is allowed to reach hardware under the current policy (PASS or REDIRECT);
 * walled, dropped, blocked and untranslatable registers stay short-circuited. */
static inline int rb_daw_should_wait_ext(uint32_t arg, uint32_t enc,
                                         uint32_t pass_all, uint32_t pass_aux2,
                                         uint32_t pass_dmub, uint32_t pass_dig2,
                                         uint32_t pass_pipe, uint32_t remap,
                                         uint32_t *dw_out)
{
    uint32_t out = 0u, wr = RB_DAW_WALL_NONE;
    uint32_t dec;
    if (dw_out) { *dw_out = 0u; }
    if (enc == RB_DCN_ENC_DWORD) {
        if (dw_out) { *dw_out = arg; }
    } else if (enc == RB_DCN_ENC_BYTE) {
        if (arg & 3u)
            return 0;
        if (dw_out) { *dw_out = arg >> 2; }
    } else {
        return 0;
    }
    dec = rb_daw_decide_ext(arg, enc, pass_all, pass_aux2, pass_dmub, pass_dig2,
                            pass_pipe, remap, &out, &wr);
    return (dec == RB_DAW_DEC_PASS || dec == RB_DAW_DEC_REDIRECT) ? 1 : 0;
}

/* Unchanged for every existing caller: the pipe arm is off. */
static inline int rb_daw_should_wait_full(uint32_t arg, uint32_t enc,
                                          uint32_t pass_all, uint32_t pass_aux2,
                                          uint32_t pass_dmub, uint32_t pass_dig2,
                                          uint32_t remap, uint32_t *dw_out)
{
    return rb_daw_should_wait_ext(arg, enc, pass_all, pass_aux2, pass_dmub,
                                  pass_dig2, 0u, remap, dw_out);
}

static inline int rb_daw_should_wait_dmub(uint32_t arg, uint32_t enc,
                                          uint32_t pass_all, uint32_t pass_aux2,
                                          uint32_t pass_dmub, uint32_t remap,
                                          uint32_t *dw_out)
{
    return rb_daw_should_wait_full(arg, enc, pass_all, pass_aux2, pass_dmub, 0u,
                                   remap, dw_out);
}

/* Unchanged for every existing caller: the DMCUB arm is off. */
static inline int rb_daw_should_wait(uint32_t arg, uint32_t enc,
                                     uint32_t pass_all, uint32_t pass_aux2,
                                     uint32_t remap, uint32_t *dw_out)
{
    return rb_daw_should_wait_dmub(arg, enc, pass_all, pass_aux2, 0u, remap,
                                   dw_out);
}

static inline int rb_daw_note_wait(rb_daw_state_t *st, uint32_t abs_dw, int passed)
{
    if (!st)
        return 0;
    if (passed) {
        st->wait_pass++;
        if (st->wait_pass == 1u)
            st->wait_first = abs_dw;
        st->wait_last = abs_dw;
        return rb_daw_publish_due(st->wait_pass);
    }
    st->wait_skip++;
    return rb_daw_publish_due(st->wait_skip);
}

static inline int rb_daw_note_aux2_read(rb_daw_state_t *st, uint32_t abs_dw,
                                        uint32_t val)
{
    if (!st || !rb_daw_is_aux2(abs_dw))
        return 0;
    st->aux2_r++;
    if (abs_dw == 0x544cu) {
        st->aux2_stat_last = val;
        if (val & 1u)
            return 1;
    }
    return rb_daw_publish_due(st->aux2_r);
}

static inline int rb_daw_note_aux2(rb_daw_state_t *st, uint32_t abs_dw)
{
    if (!st)
        return 0;
    st->aux2_w++;
    if (st->aux2_w == 1u)
        st->aux2_first = abs_dw;
    st->aux2_last = abs_dw;
    return rb_daw_publish_due(st->aux2_w);
}

static inline int rb_daw_note_dmub_pass(rb_daw_state_t *st)
{
    if (!st)
        return 0;
    st->dmub_pass++;
    return rb_daw_publish_due(st->dmub_pass);
}

static inline int rb_daw_note_dmub_deny(rb_daw_state_t *st)
{
    if (!st)
        return 0;
    st->dmub_deny++;
    return rb_daw_publish_due(st->dmub_deny);
}

static inline int rb_daw_note_wall(rb_daw_state_t *st, uint32_t abs_dw,
                                   uint32_t reason)
{
    if (!st)
        return 0;
    st->wall_blk++;
    if (st->wall_blk == 1u)
        st->wall_first = abs_dw;
    if (reason == RB_DAW_WALL_PHY)
        st->wall_phy++;
    else if (reason == RB_DAW_WALL_DMCUB)
        st->wall_dmcub++;
    else if (reason == RB_DAW_WALL_SMU)
        st->wall_smu++;
    else if (reason == RB_DAW_WALL_PANEL)
        st->wall_panel++;
    return rb_daw_publish_due(st->wall_blk);
}

#endif /* RB_DALWRITE_H */
