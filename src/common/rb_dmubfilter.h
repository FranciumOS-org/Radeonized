/* rb_dmubfilter.h - 3bnd-p: -rbgpudmubwin, the INBOX1 command filter.
 *
 * Pure freestanding C shared by the kext and tools/hosttest (the hosttest
 * decides what the kext decides). Effective ONLY under -rbgpudmubwin, which is
 * itself effective only under -rbgpudaldmub.
 *
 * Why it exists. Boot 682 (3bnd-o, -rbgpudmubwin, capture
 * /var/tmp/rbgpu-hangcap/20261217-210922-313): the OFFSET_HIGH substitution
 * landed (dmubw_applied 5), and for the first time the firmware CONSUMED the
 * inbox (INBOX1 RPTR == WPTR == 1152). The internal panel then went fully dark
 * (backlight off), the OS stayed up. The first command in the ring at VRAM
 * 0x4aae00 was a VBIOS DIG1 transmitter control (type 0x80, sub 1) on phyid 2.
 * Which command killed the panel is not known. This filter does not claim to
 * know; it refuses every command class that the panel's own path could be
 * reached through, and records what the host asked for.
 *
 * What it does. The DAL writes INBOX1_WPTR to tell DMCUB new commands exist.
 * Before that write is passed, rb_dmubf_walk() reads the commands between the
 * last WPTR handed to the firmware and the new one (64-byte slots, the ring
 * wraps at 0x2000), classifies each, and rewrites a refused slot's header word
 * to DMUB_CMD__NULL (a no-op for DMCUB). The WPTR value that goes on the wire
 * stops at the first slot that could not be rewritten and read back, so the
 * firmware never consumes an unverified command.
 *
 * Layouts (Linux v6.6 dmub_cmd.h, atombios.h, atomfirmware.h, ObjectID.h;
 * fetched into the scratchpad, not committed). Byte offsets are from the start
 * of the 64-byte slot, header first:
 *   header   byte 0 type, 1 sub_type, 2 bit1 multi_cmd_pending, 3 bits 0..5
 *            payload_bytes (the header is 4 bytes; payload starts at byte 4)
 *   VBIOS    type 128. sub 0 DIGX_ENCODER_CONTROL, 1 DIG1_TRANSMITTER_CONTROL,
 *            2 SET_PIXEL_CLOCK, 3 ENABLE_DISP_POWER_GATING, 15 LVTMA_CONTROL,
 *            26 TRANSMITTER_QUERY_DP_ALT, 28 DOMAIN_CONTROL.
 *   xmit     payload 0 phyid, 1 action, 4..7 symclk_10khz, 10 connobj_id
 *            (slot byte 14). Captured boot 682: 02 0b 18 01 48 3f 00 00 03 00 13 f6
 *   encoder  payload 0 digid (slot byte 4)
 *   pixclk   payload 8 crtc_id (slot byte 12)
 *   aux      payload 0 instance (slot byte 4), payload 8 enum type (slot byte 12;
 *            0 = AUX_CHANNEL_LEGACY_DDC, 1 = AUX_CHANNEL_DPIA)
 *   top      6 QUERY_FEATURE_CAPS, 70 DP_AUX_ACCESS. Everything else, including
 *            1..4 REG_SEQ and REG_REG_WAIT (arbitrary register writes), is NULL.
 *
 * Every guard has a break-it case in tools/hosttest/dmubfilter_test.c
 * (rule 48). Refusals are codes, never bools (rule 14).
 */
#ifndef RB_DMUBFILTER_H
#define RB_DMUBFILTER_H

#include <stdint.h>
#include "rb_probe.h"   /* struct rb_hw: the VRAM write goes through its accessors */
#include "rb_regs.h"    /* RB_mmMM_INDEX, RB_mmMM_INDEX_HI, RB_mmMM_DATA */
#include "rb_dmubwin.h" /* RB_DMUBWIN_WPTR (abs dword 0x3696) */
#include "rb_dmubrgn.h"
#include "rb_dmubwsub.h" /* rb_dmubwsub_vram_read: the one sanctioned VRAM read */

#define RB_DMUBF_SLOT_BYTES     64u
#define RB_DMUBF_SLOT_DW        16u
#define RB_DMUBF_RING_BYTES     0x2000u     /* 128 slots, wraps (rb_dmub.h)     */
#define RB_DMUBF_RING_SLOTS     128u
/* CW4 = INBOX1 BASE (3bnd-o, 3bnd-n): 0x4aae00, or 0x9aae00 under 3bnd-fx. */
#define RB_DMUBF_RING_VRAM      (rb_dmubrgn_base + RB_DMUBRGN_RING_OFF)
#define RB_DMUBF_PAYLOAD_MAX    60u         /* dmub_cmd_header: "up to 60 bytes" */
#define RB_DMUBF_REC_CAP        256u        /* commands recorded per boot       */
#define RB_DMUBF_REC_DW         18u         /* off, verdict, 16 dwords          */
/* 3bnd-w: the newest non-null commands, a ring beside the first-256 log above.
 * Each entry: off, verdict|class<<16|action<<8, uptime ms, 16 dwords AS READ. */
#define RB_DMUBF_LAST_CAP       256u
#define RB_DMUBF_LAST_DW        19u
#define RB_DMUBF_LAST_HDR       4u          /* n, held, next slot, now ms        */
#define RB_DMUBF_LAST_PACK_DW   (RB_DMUBF_LAST_HDR + RB_DMUBF_LAST_CAP * RB_DMUBF_LAST_DW)

/* Top-level types (enum dmub_cmd_type). */
#define RB_DMUBF_T_NULL         0u
#define RB_DMUBF_T_FEATURE_CAPS 6u
#define RB_DMUBF_T_DP_AUX       70u
#define RB_DMUBF_T_VBIOS        128u

/* VBIOS sub-types (enum dmub_cmd_vbios_type). */
#define RB_DMUBF_V_ENC          0u
#define RB_DMUBF_V_XMIT         1u
#define RB_DMUBF_V_PIXCLK       2u
#define RB_DMUBF_V_QUERY_DPALT  26u

/* Slot byte offsets (header is bytes 0..3). */
#define RB_DMUBF_B_XMIT_PHYID   4u
#define RB_DMUBF_B_XMIT_ACTION  5u
#define RB_DMUBF_B_XMIT_CONN    14u
#define RB_DMUBF_B_ENC_DIGID    4u
#define RB_DMUBF_B_PCLK_CRTC    12u
#define RB_DMUBF_B_AUX_INST     4u
#define RB_DMUBF_B_AUX_TYPE     12u

/* Transmitter actions allowed on phyid 2 (ATOM_TRANSMITTER_ACTION_*, atombios.h):
 * DISABLE 0, ENABLE 1, DISABLE_OUTPUT 8, ENABLE_OUTPUT 9, SETUP 10,
 * SETUP_VSEMPH 11. Refused: LCD_BLOFF 2, LCD_BLON 3, BL_BRIGHTNESS_CONTROL 4,
 * the LCD selftests 5/6, INIT 7 (all panel-specific), POWER_ON 12, POWER_OFF 13. */
#define RB_DMUBF_ACT_OK_MASK    ((1u << 0) | (1u << 1) | (1u << 8) | (1u << 9) | \
                                 (1u << 10) | (1u << 11))

/* Connector object ids that name the embedded panel (ObjectID.h, v6.6):
 * LVDS 0x0e, eDP 0x14, LVDS_eDP 0x16. */
#define RB_DMUBF_CONN_LVDS      0x0eu
#define RB_DMUBF_CONN_EDP       0x14u
#define RB_DMUBF_CONN_LVDS_EDP  0x16u

/* CRTC ids (ATOM_CRTC1 = 0 = OTG0, the panel's pipe). 1..3 are external. */
#define RB_DMUBF_CRTC_PANEL     0u
#define RB_DMUBF_CRTC_MAX       3u

/* AUX instances: 0 is the panel's channel. 1..4 are the external ports
 * (AUX5 = RB_AUX_COUNT, none). */
#define RB_DMUBF_AUX_PANEL      0u
#define RB_DMUBF_AUX_MAX        4u

/* Digital encoder for the external port: DIG2 (digid 0..6 = DIG0..DIG6). */
#define RB_DMUBF_PHY_EXT        2u
#define RB_DMUBF_DIG_EXT        2u
/* 3bnd-gx: bits 8..10 of the classify mask name another port (0 = 2). */
#define RB_DMUBF_MASK_PORT(p)   ((uint32_t)(p) << 8)
static inline uint32_t rb_dmubf_port_of(uint32_t mask)
{
    const uint32_t p = (mask >> 8) & 7u;
    return p == 0u ? RB_DMUBF_PHY_EXT : p;
}

/* Classes. The dial mask (RBDMUBWAllow) has one bit per class 0..4. Classes 5
 * and 6 are not maskable: NOOP always passes, OTHER is never allowed. */
#define RB_DMUBF_C_XMIT         0u
#define RB_DMUBF_C_ENC          1u
#define RB_DMUBF_C_PCLK         2u
#define RB_DMUBF_C_QUERY        3u
#define RB_DMUBF_C_AUX          4u
#define RB_DMUBF_C_NOOP         5u
#define RB_DMUBF_C_OTHER        6u
#define RB_DMUBF_NCLS           7u
#define RB_DMUBF_MASK_ALL       0x1fu
#define RB_DMUBF_MASK_DEFAULT   RB_DMUBF_MASK_ALL

/* Verdicts (rb_dmubf_classify). P_* pass; N_* NULL the slot. */
#define RB_DMUBF_P_PASS         1u
#define RB_DMUBF_P_NOOP         2u
#define RB_DMUBF_N_TYPE         3u   /* type or sub-type not on the list */
#define RB_DMUBF_N_XMIT_PHY     4u   /* transmitter phyid is not 2       */
#define RB_DMUBF_N_XMIT_ACT     5u   /* transmitter action not allowed   */
#define RB_DMUBF_N_XMIT_CONN    6u   /* transmitter names the panel      */
#define RB_DMUBF_N_ENC_DIG      7u   /* encoder digid is not 2           */
#define RB_DMUBF_N_CRTC         8u   /* pixel clock on CRTC 0 or invalid */
#define RB_DMUBF_N_AUX_INST     9u   /* AUX instance 0 or above 4        */
#define RB_DMUBF_N_AUX_TYPE     10u  /* AUX type DPIA or unknown         */
#define RB_DMUBF_N_MASKED       11u  /* class cleared in RBDMUBWAllow    */
#define RB_DMUBF_N_CHAIN        12u  /* multi_cmd_pending, or a continuation */
#define RB_DMUBF_N_LEN          13u  /* payload_bytes above 60           */

/* Per-slot action, stored in the record. */
#define RB_DMUBF_A_NONE         0u
#define RB_DMUBF_A_PASS         1u
#define RB_DMUBF_A_NULLED       2u   /* header rewritten and read back as 0 */
#define RB_DMUBF_A_READFAIL     3u
#define RB_DMUBF_A_WRITEFAIL    4u   /* rewrite or readback failed: walk stops */

/* Walk codes (rb_dmubf_walk). Every path returns one; *out is always written. */
#define RB_DMUBF_W_OK           0u   /* all slots through the new pointer */
#define RB_DMUBF_W_NOCHANGE     1u   /* new == last passed               */
#define RB_DMUBF_W_BADPTR       2u   /* unaligned or outside the ring: held */
#define RB_DMUBF_W_NOBASE       3u   /* no baseline yet: held            */
#define RB_DMUBF_W_READ         4u   /* a slot could not be read: stopped */
#define RB_DMUBF_W_WRITE        5u   /* a rewrite did not read back: stopped */
#define RB_DMUBF_W_NOLOCK       6u   /* no serialising lock: held        */

/* Dial codes (rb_dmubf_dial_allow). */
#define RB_DMUBF_DIAL_OK        0u
#define RB_DMUBF_DIAL_OFF       1u   /* -rbgpudmubwin not in force       */
#define RB_DMUBF_DIAL_BAD_MASK  2u   /* a bit outside the five classes   */
#define RB_DMUBF_DIAL_NOLOCK    3u   /* no lock: the mask could not be swapped */

/* VRAM write codes (rb_dmubf_vram_write_dw). */
#define RB_DMUBF_WR_OK          0u
#define RB_DMUBF_WR_NOHW        1u
#define RB_DMUBF_WR_BADPOS      2u
#define RB_DMUBF_WR_NOWIN       3u
#define RB_DMUBF_WR_RESTORE     4u

/* Published blob RBDMUBFCls layout, in dwords. */
#define RB_DMUBF_PK_WALKS       0u
#define RB_DMUBF_PK_CODE        1u
#define RB_DMUBF_PK_MASK        2u
#define RB_DMUBF_PK_BASE_SRC    3u
#define RB_DMUBF_PK_N           4u
#define RB_DMUBF_PK_DROPPED     5u
#define RB_DMUBF_PK_STUCK       6u
#define RB_DMUBF_PK_PASSED_WP   7u
#define RB_DMUBF_PK_CLS         8u   /* then seen, passed, nulled per class */
#define RB_DMUBF_PACK_DW        (8u + 3u * RB_DMUBF_NCLS)

static inline uint32_t rb_dmubf_b(const uint32_t *w, uint32_t i)
{
    return (w[i >> 2] >> (8u * (i & 3u))) & 0xffu;
}

/* The class of a slot from its type and sub-type alone. Used before any field
 * check, so a refused slot (a chained head, an over-long one) is counted under
 * what it IS, not under OTHER. */
static inline uint32_t rb_dmubf_cls_of(const uint32_t *w)
{
    uint32_t type = rb_dmubf_b(w, 0u), sub = rb_dmubf_b(w, 1u);
    if (type == RB_DMUBF_T_NULL)
        return RB_DMUBF_C_NOOP;
    if (type == RB_DMUBF_T_VBIOS) {
        if (sub == RB_DMUBF_V_XMIT)     return RB_DMUBF_C_XMIT;
        if (sub == RB_DMUBF_V_ENC)      return RB_DMUBF_C_ENC;
        if (sub == RB_DMUBF_V_PIXCLK)   return RB_DMUBF_C_PCLK;
        if (sub == RB_DMUBF_V_QUERY_DPALT) return RB_DMUBF_C_QUERY;
        return RB_DMUBF_C_OTHER;
    }
    if (type == RB_DMUBF_T_FEATURE_CAPS) return RB_DMUBF_C_QUERY;
    if (type == RB_DMUBF_T_DP_AUX)  return RB_DMUBF_C_AUX;
    return RB_DMUBF_C_OTHER;
}

/* Classify one slot. chain_open: the previous slot carried multi_cmd_pending,
 * so this one is a continuation. mask: RBDMUBWAllow. *cls is ALWAYS written.
 * Returns a P_* or N_* verdict. */
static inline uint32_t rb_dmubf_classify(const uint32_t *w, uint32_t chain_open,
                                         uint32_t mask, uint32_t *cls)
{
    uint32_t type, sub, multi, len, act, conn, inst;

    *cls = rb_dmubf_cls_of(w);
    type  = rb_dmubf_b(w, 0u);
    sub   = rb_dmubf_b(w, 1u);
    multi = (rb_dmubf_b(w, 2u) >> 1) & 1u;
    len   = rb_dmubf_b(w, 3u) & 0x3fu;

    /* A chained command is never passed: a head is NULLed (which clears the
     * bit) and its continuation is forced NULL while chain_open is set. */
    if (chain_open || multi)
        return RB_DMUBF_N_CHAIN;
    if (len > RB_DMUBF_PAYLOAD_MAX)
        return RB_DMUBF_N_LEN;
    if (*cls == RB_DMUBF_C_NOOP)
        return RB_DMUBF_P_NOOP;

    if (type == RB_DMUBF_T_VBIOS) {
        if (sub == RB_DMUBF_V_XMIT) {
            if (rb_dmubf_b(w, RB_DMUBF_B_XMIT_PHYID) != rb_dmubf_port_of(mask))
                return RB_DMUBF_N_XMIT_PHY;
            act = rb_dmubf_b(w, RB_DMUBF_B_XMIT_ACTION);
            if (act > 31u || ((RB_DMUBF_ACT_OK_MASK >> act) & 1u) == 0u)
                return RB_DMUBF_N_XMIT_ACT;
            conn = rb_dmubf_b(w, RB_DMUBF_B_XMIT_CONN);
            if (conn == RB_DMUBF_CONN_LVDS || conn == RB_DMUBF_CONN_EDP ||
                conn == RB_DMUBF_CONN_LVDS_EDP)
                return RB_DMUBF_N_XMIT_CONN;
        } else if (sub == RB_DMUBF_V_ENC) {
            if (rb_dmubf_b(w, RB_DMUBF_B_ENC_DIGID) != rb_dmubf_port_of(mask))
                return RB_DMUBF_N_ENC_DIG;
        } else if (sub == RB_DMUBF_V_PIXCLK) {
            uint32_t crtc = rb_dmubf_b(w, RB_DMUBF_B_PCLK_CRTC);
            if (crtc == RB_DMUBF_CRTC_PANEL || crtc > RB_DMUBF_CRTC_MAX)
                return RB_DMUBF_N_CRTC;
        } else if (sub != RB_DMUBF_V_QUERY_DPALT) {
            /* 3 power gating, 15 LVTMA, 28 DOMAIN, and every unknown sub-type. */
            return RB_DMUBF_N_TYPE;
        }
    } else if (type == RB_DMUBF_T_DP_AUX) {
        inst = rb_dmubf_b(w, RB_DMUBF_B_AUX_INST);
        if (inst == RB_DMUBF_AUX_PANEL || inst > RB_DMUBF_AUX_MAX)
            return RB_DMUBF_N_AUX_INST;
        /* The enum is 4 bytes at payload 8; only 0 (legacy DDC) is allowed. */
        if (w[3] != 0u)
            return RB_DMUBF_N_AUX_TYPE;
    } else if (type != RB_DMUBF_T_FEATURE_CAPS) {
        /* PSR, MALL, ABM, PANEL_CNTL, REG_SEQ 1..4, DPIA, and unknown types. */
        return RB_DMUBF_N_TYPE;
    }

    if (((mask >> *cls) & 1u) == 0u)
        return RB_DMUBF_N_MASKED;
    return RB_DMUBF_P_PASS;
}

/* Walk state. The kext holds one of these under its MM_INDEX lock. */
typedef struct {
    uint32_t inited;          /* 1 once a baseline is set                    */
    uint32_t base_src;        /* 1 read live from INBOX1_WPTR, 0 assumed 0   */
    uint32_t passed_wp;       /* last WPTR value handed to the firmware      */
    uint32_t mask;            /* RBDMUBWAllow                                */
    uint32_t chain_open;      /* the last slot processed had multi_cmd       */
    uint32_t walks;           /* walks taken                                 */
    uint32_t stuck;           /* slots seen that could not be rewritten      */
    uint32_t n;               /* records stored                              */
    uint32_t dropped;         /* records not stored (cap reached)            */
    uint32_t seen[RB_DMUBF_NCLS];
    uint32_t passed[RB_DMUBF_NCLS];
    uint32_t nulled[RB_DMUBF_NCLS];
    /* record: [0] ring offset, [1] verdict | class<<16 | action<<8,
     * [2..17] the 16 dwords AS READ (before any rewrite) */
    uint32_t rec[RB_DMUBF_REC_CAP][RB_DMUBF_REC_DW];
    /* 3bnd-w: set by the caller before each walk (rb_dmubf_set_now); stamps the
     * ring entries. Recording only: no walk decision reads it. */
    uint32_t now_ms;
    uint32_t last_n;                       /* non-null commands seen, saturating */
    uint32_t last_head;                    /* next slot in last */
    uint32_t last_held;                    /* entries held in last, <= LAST_CAP */
    uint32_t last[RB_DMUBF_LAST_CAP][RB_DMUBF_LAST_DW];
    uint32_t port;          /* 3bnd-gx: external port, 0 = 2 */
} rb_dmubf_t;

/* The VRAM access the walk needs. The kext fills these from MM_INDEX; the
 * hosttest fills them from a fake ring. read_slot returns 0 on success and
 * fills 16 dwords. write_dw0 returns 0 on success and writes dword 0 only. */
typedef struct {
    void *ctx;
    uint32_t (*read_slot)(void *ctx, uint32_t off, uint32_t *w);
    uint32_t (*write_dw0)(void *ctx, uint32_t off, uint32_t v);
} rb_dmubf_io_t;

static inline void rb_dmubf_init(rb_dmubf_t *st, uint32_t mask)
{
    uint32_t i;
    st->inited = 0u;
    st->base_src = 0u;
    st->passed_wp = 0u;
    st->mask = mask & RB_DMUBF_MASK_ALL;
    st->chain_open = 0u;
    st->walks = 0u;
    st->stuck = 0u;
    st->n = 0u;
    st->dropped = 0u;
    st->now_ms = 0u;
    st->last_n = 0u;
    st->last_head = 0u;
    st->last_held = 0u;
    for (i = 0u; i < RB_DMUBF_NCLS; i++) {
        st->seen[i] = 0u;
        st->passed[i] = 0u;
        st->nulled[i] = 0u;
    }
}

static inline void rb_dmubf_set_now(rb_dmubf_t *st, uint32_t ms)
{
    st->now_ms = ms;
}

static inline void rb_dmubf_set_base(rb_dmubf_t *st, uint32_t wp, uint32_t src)
{
    if (st->inited)
        return;
    st->inited = 1u;
    st->base_src = src ? 1u : 0u;
    st->passed_wp = wp;
}

/* 3bnd-w: the newest non-null command. A slot read as NULL (class NOOP) and a
 * slot that could not be read (w NULL) are not commands and are not kept. */
static inline void rb_dmubf_note_last(rb_dmubf_t *st, uint32_t off, const uint32_t *w,
                                      uint32_t verdict, uint32_t cls, uint32_t act)
{
    uint32_t i, *r;
    if (!w || cls == RB_DMUBF_C_NOOP)
        return;
    st->last_n = (st->last_n == 0xffffffffu) ? st->last_n : st->last_n + 1u;
    r = st->last[st->last_head];
    r[0] = off;
    r[1] = (verdict & 0xffu) | ((cls & 0xffu) << 16) | ((act & 0xffu) << 8);
    r[2] = st->now_ms;
    for (i = 0u; i < RB_DMUBF_SLOT_DW; i++)
        r[3u + i] = w[i];
    st->last_head = (st->last_head + 1u) % RB_DMUBF_LAST_CAP;
    if (st->last_held < RB_DMUBF_LAST_CAP)
        st->last_held++;
}

static inline void rb_dmubf_rec(rb_dmubf_t *st, uint32_t off, const uint32_t *w,
                                uint32_t verdict, uint32_t cls, uint32_t act)
{
    uint32_t i, *r;
    rb_dmubf_note_last(st, off, w, verdict, cls, act);     /* 3bnd-w */
    if (st->n >= RB_DMUBF_REC_CAP) {
        st->dropped++;
        return;
    }
    r = st->rec[st->n];
    r[0] = off;
    r[1] = (verdict & 0xffu) | ((cls & 0xffu) << 16) | ((act & 0xffu) << 8);
    for (i = 0u; i < RB_DMUBF_SLOT_DW; i++)
        r[2u + i] = w ? w[i] : 0u;
    st->n++;
}

/* Valid for a walk: both pointers 64-byte aligned and inside the ring. */
static inline int rb_dmubf_ptr_ok(uint32_t p)
{
    return p < RB_DMUBF_RING_BYTES && (p & (RB_DMUBF_SLOT_BYTES - 1u)) == 0u;
}

/* Walk the slots from the last passed pointer up to new_wp. *out is ALWAYS
 * written: the WPTR value to put on the wire. It is new_wp only when every
 * slot in between is verified (passed, or NULLed and read back as 0). The walk
 * stops at the first slot it cannot read or rewrite, and the pointer stays
 * before that slot, so the firmware never consumes it. */
static inline uint32_t rb_dmubf_walk(rb_dmubf_t *st, const rb_dmubf_io_t *io,
                                     uint32_t new_wp, uint32_t *out)
{
    uint32_t old, cur, n, k, off, w[RB_DMUBF_SLOT_DW], w2[RB_DMUBF_SLOT_DW];
    uint32_t cls = RB_DMUBF_C_OTHER, verdict, multi_head;

    if (out)
        *out = st->passed_wp;
    if (!st->inited)
        return RB_DMUBF_W_NOBASE;
    old = st->passed_wp;
    if (!rb_dmubf_ptr_ok(new_wp) || !rb_dmubf_ptr_ok(old)) {
        if (out)
            *out = old;
        return RB_DMUBF_W_BADPTR;
    }
    if (new_wp == old) {
        if (out)
            *out = new_wp;
        return RB_DMUBF_W_NOCHANGE;
    }
    st->walks++;
    n = ((new_wp - old) & (RB_DMUBF_RING_BYTES - 1u)) / RB_DMUBF_SLOT_BYTES;
    cur = old;
    for (k = 0u; k < n; k++) {
        off = (old + k * RB_DMUBF_SLOT_BYTES) & (RB_DMUBF_RING_BYTES - 1u);
        if (io->read_slot(io->ctx, off, w) != 0u) {
            rb_dmubf_rec(st, off, NULL, 0u, 0u, RB_DMUBF_A_READFAIL);
            st->passed_wp = cur;
            if (out)
                *out = cur;
            return RB_DMUBF_W_READ;
        }
        verdict = rb_dmubf_classify(w, st->chain_open, st->mask | RB_DMUBF_MASK_PORT(st->port), &cls);
        st->seen[cls]++;
        if (verdict == RB_DMUBF_P_PASS || verdict == RB_DMUBF_P_NOOP) {
            st->passed[cls]++;
            st->chain_open = 0u;
            rb_dmubf_rec(st, off, w, verdict, cls, RB_DMUBF_A_PASS);
            cur = (off + RB_DMUBF_SLOT_BYTES) & (RB_DMUBF_RING_BYTES - 1u);
            continue;
        }
        /* Refused: rewrite the header word to DMUB_CMD__NULL and read it back. */
        multi_head = (rb_dmubf_b(w, 2u) >> 1) & 1u;
        if (io->write_dw0(io->ctx, off, 0u) != 0u ||
            io->read_slot(io->ctx, off, w2) != 0u || w2[0] != 0u) {
            st->stuck++;
            rb_dmubf_rec(st, off, w, verdict, cls, RB_DMUBF_A_WRITEFAIL);
            st->passed_wp = cur;
            if (out)
                *out = cur;
            return RB_DMUBF_W_WRITE;
        }
        st->nulled[cls]++;
        /* The NULL header clears multi_cmd_pending, so the continuation is
         * forced NULL through chain_open. */
        st->chain_open = multi_head;
        rb_dmubf_rec(st, off, w, verdict, cls, RB_DMUBF_A_NULLED);
        cur = (off + RB_DMUBF_SLOT_BYTES) & (RB_DMUBF_RING_BYTES - 1u);
    }
    if (out)
        *out = cur;
    st->passed_wp = cur;
    return RB_DMUBF_W_OK;
}

/* 3bnd-w: the ring for RBDMUBFLast. [0] non-null seen, [1] held, [2] next slot,
 * [3] now ms of the last walk. Then LAST_DW dwords per entry, in SLOT order: a
 * reader starts at (held == LAST_CAP ? next slot : 0). */
static inline void rb_dmubf_pack_last(const rb_dmubf_t *st, uint32_t *out)
{
    uint32_t i, k;
    for (i = 0u; i < RB_DMUBF_LAST_PACK_DW; i++)
        out[i] = 0u;
    out[0] = st->last_n;
    out[1] = st->last_held;
    out[2] = st->last_head;
    out[3] = st->now_ms;
    for (i = 0u; i < st->last_held; i++)
        for (k = 0u; k < RB_DMUBF_LAST_DW; k++)
            out[RB_DMUBF_LAST_HDR + i * RB_DMUBF_LAST_DW + k] = st->last[i][k];
}

/* The packed counters for RBDMUBFCls. code is the last walk code. */
static inline void rb_dmubf_pack(const rb_dmubf_t *st, uint32_t code, uint32_t *out)
{
    uint32_t i;
    out[RB_DMUBF_PK_WALKS]     = st->walks;
    out[RB_DMUBF_PK_CODE]      = code;
    out[RB_DMUBF_PK_MASK]      = st->mask;
    out[RB_DMUBF_PK_BASE_SRC]  = st->base_src;
    out[RB_DMUBF_PK_N]         = st->n;
    out[RB_DMUBF_PK_DROPPED]   = st->dropped;
    out[RB_DMUBF_PK_STUCK]     = st->stuck;
    out[RB_DMUBF_PK_PASSED_WP] = st->passed_wp;
    for (i = 0u; i < RB_DMUBF_NCLS; i++) {
        out[RB_DMUBF_PK_CLS + 3u * i]      = st->seen[i];
        out[RB_DMUBF_PK_CLS + 3u * i + 1u] = st->passed[i];
        out[RB_DMUBF_PK_CLS + 3u * i + 2u] = st->nulled[i];
    }
}

/* RBDMUBWAllow. Only the five maskable classes may be set: a bit above
 * RB_DMUBF_MASK_ALL is refused, never silently dropped (rule 14). *out is
 * always written. */
static inline uint32_t rb_dmubf_dial_allow(int armed, uint32_t mask, uint32_t *out)
{
    if (out)
        *out = mask;
    if (!armed)
        return RB_DMUBF_DIAL_OFF;
    if ((mask & ~RB_DMUBF_MASK_ALL) != 0u)
        return RB_DMUBF_DIAL_BAD_MASK;
    return RB_DMUBF_DIAL_OK;
}

/* One dword write to VRAM through MM_INDEX / MM_INDEX_HI / MM_DATA. This is the
 * first write path in the plugin to touch MM_DATA; the probe's write policy
 * (rb_probe.h) names only MM_INDEX and MM_INDEX_HI, and 3bnd-p widens it for the
 * ring rewrite only. MM_INDEX and MM_INDEX_HI are restored and read back, as in
 * rb_dmubwsub_vram_read. The caller verifies the value by reading it back. */
static inline uint32_t rb_dmubf_vram_write_dw(const struct rb_hw *hw, uint64_t pos,
                                              uint32_t val)
{
    uint32_t saved_idx, saved_hi;
    if (!hw || !hw->rreg || !hw->wreg)
        return RB_DMUBF_WR_NOHW;
    if ((pos & 3ull) != 0ull || pos > 0xfffffffcull)
        return RB_DMUBF_WR_BADPOS;
    /* 3bnd-ec: this helper writes the filter's own command ring and nothing else. A
     * position outside [RING_VRAM, RING_VRAM + RING_BYTES) is refused, not written. */
    if (pos < RB_DMUBF_RING_VRAM ||
        pos + 4ull > RB_DMUBF_RING_VRAM + (uint64_t)RB_DMUBF_RING_BYTES)
        return RB_DMUBF_WR_BADPOS;
    if ((uint32_t)RB_mmMM_INDEX_HI * 4u >= hw->mmio_len ||
        (uint32_t)RB_mmMM_DATA * 4u >= hw->mmio_len)
        return RB_DMUBF_WR_NOWIN;
    saved_idx = hw->rreg(hw->ctx, (uint32_t)RB_mmMM_INDEX * 4u);
    saved_hi  = hw->rreg(hw->ctx, (uint32_t)RB_mmMM_INDEX_HI * 4u);
    hw->wreg(hw->ctx, (uint32_t)RB_mmMM_INDEX * 4u, ((uint32_t)pos) | 0x80000000u);
    hw->wreg(hw->ctx, (uint32_t)RB_mmMM_INDEX_HI * 4u, (uint32_t)(pos >> 31));
    hw->wreg(hw->ctx, (uint32_t)RB_mmMM_DATA * 4u, val);
    hw->wreg(hw->ctx, (uint32_t)RB_mmMM_INDEX_HI * 4u, saved_hi);
    hw->wreg(hw->ctx, (uint32_t)RB_mmMM_INDEX * 4u, saved_idx);
    if (hw->rreg(hw->ctx, (uint32_t)RB_mmMM_INDEX * 4u) != saved_idx ||
        hw->rreg(hw->ctx, (uint32_t)RB_mmMM_INDEX_HI * 4u) != saved_hi)
        return RB_DMUBF_WR_RESTORE;
    return RB_DMUBF_WR_OK;
}

#endif /* RB_DMUBFILTER_H */
