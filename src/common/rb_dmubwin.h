/* 3bnd-n: the DMCUB window write log and the mailbox/window snapshot.
 *
 * Pure logic, shared by the kext and hosttest (rule: the hosttest decides what
 * the kext decides). The kext feeds it every DAL write that lands inside the
 * DMCUB wall window [0x3638..0x36ff] (abs dword), passed or denied, and reads
 * the table below live. Nothing here writes a register.
 *
 * Why it exists: boot 680 (3bnd-m) had DMCUB report DAL_FW + scratch0 3 with
 * INBOX1_RPTR at 0 while WPTR advanced. We did not know what Apple's DAL wrote
 * to set the mailbox and the memory windows up. This log records it in order.
 *
 * Every rule below is a guard, and each has a break-it case in
 * tools/hosttest/dmubwin_test.c (rule 48).
 */
#ifndef RB_DMUBWIN_H
#define RB_DMUBWIN_H

#include <stdint.h>
#include "rb_dcn_addr.h"

/* The DMCUB wall window, abs dword. Same numbers as rb_dalwrite.h, restated here
 * so this header stands alone for the hosttest. */
#define RB_DMUBWIN_LO      0x3638u
#define RB_DMUBWIN_HI      0x36ffu
#define RB_DMUBWIN_SEG2    0x34c0u   /* DMCUB_* abs dword base */
#define RB_DMUBWIN_WPTR    0x3696u   /* DMCUB_INBOX1_WPTR, seg2 0x1d6 */

/* Bounded log. The first RB_DMUBWLOG_WPTR_KEEP passed INBOX1_WPTR writes are
 * kept; later ones are ELIDED (counted, not stored) because the host rings the
 * doorbell on every command and would otherwise fill the buffer. */
#define RB_DMUBWLOG_CAP        400u
#define RB_DMUBWLOG_WPTR_KEEP    8u
#define RB_DMUBWLOG_WORDS        4u

/* Return codes from rb_dmubwlog_note(). Every path returns one (rule 14). */
#define RB_DMUBWLOG_OUT           0   /* neither side is in the window: not logged */
#define RB_DMUBWLOG_STORED        1
#define RB_DMUBWLOG_ELIDED        2   /* passed INBOX1_WPTR past the keep count */
#define RB_DMUBWLOG_DROPPED       3   /* buffer full: counted, not stored */

typedef struct {
    uint32_t seen;          /* window writes that reached the log: seen == n + elided + dropped */
    uint32_t n;             /* entries stored */
    uint32_t denied;        /* window writes the allowlist refused (a subset of seen) */
    uint32_t elided;        /* passed INBOX1_WPTR writes past RB_DMUBWLOG_WPTR_KEEP */
    uint32_t dropped;       /* writes lost to a full buffer */
    uint32_t wptr_passes;   /* passed INBOX1_WPTR writes so far */
    /* entry: [0] seq (1-based, = seen at store), [1] req | wr<<16 (abs dwords,
     * low 16 bits each), [2] value, [3] route | enc<<8 | denied<<16 */
    uint32_t ent[RB_DMUBWLOG_CAP][RB_DMUBWLOG_WORDS];
} rb_dmubwlog_t;

static inline uint32_t rb_dmubwlog_in_window(uint32_t abs_dw)
{
    return (abs_dw >= RB_DMUBWIN_LO && abs_dw <= RB_DMUBWIN_HI) ? 1u : 0u;
}

/* The abs dword an (arg, enc) pair addresses, or 0xffffffff when it cannot be a
 * dword write: byte encoding on an unaligned offset, or no encoding at all. */
static inline uint32_t rb_dmubwlog_dw(uint32_t arg, uint32_t enc)
{
    if (enc == RB_DCN_ENC_DWORD)
        return arg;
    if (enc == RB_DCN_ENC_BYTE)
        return ((arg & 3u) != 0u) ? 0xffffffffu : (arg >> 2);
    return 0xffffffffu;
}

/* req: the dword the caller asked for. wr: the dword actually written (equal
 * unless a redirect moved it). denied: 1 when the allowlist refused the write
 * (then wr == req and nothing reached the register). */
static inline int rb_dmubwlog_note(rb_dmubwlog_t *l, uint32_t req, uint32_t wr,
                                   uint32_t val, uint32_t route, uint32_t enc,
                                   uint32_t denied)
{
    uint32_t *e;
    if (!rb_dmubwlog_in_window(req) && !rb_dmubwlog_in_window(wr))
        return RB_DMUBWLOG_OUT;
    l->seen++;
    if (denied)
        l->denied++;
    if (!denied && wr == RB_DMUBWIN_WPTR) {
        l->wptr_passes++;
        if (l->wptr_passes > RB_DMUBWLOG_WPTR_KEEP) {
            l->elided++;
            return RB_DMUBWLOG_ELIDED;
        }
    }
    if (l->n >= RB_DMUBWLOG_CAP) {
        l->dropped++;
        return RB_DMUBWLOG_DROPPED;
    }
    e = l->ent[l->n];
    e[0] = l->seen;
    e[1] = (req & 0xffffu) | ((wr & 0xffffu) << 16);
    e[2] = val;
    e[3] = (route & 0xffu) | ((enc & 0xffu) << 8) | ((denied ? 1u : 0u) << 16);
    l->n++;
    return RB_DMUBWLOG_STORED;
}

/* The snapshot: 41 registers, seg2 dword offsets, in publish order. Names are
 * the regDMCUB_* macros in third_party/linux-ref/dcn_3_1_2_offset.h, which the
 * hosttest checks entry by entry. Written by the kext only when live. Not
 * DMCUB_INBOX1_WPTR/RPTR (the live sampler already publishes those). */
#define RB_DMUBWIN_COUNT 41u

static inline uint32_t rb_dmubwin_dw(uint32_t i)
{
    /* 0..5   INBOX1 BASE/SIZE, OUTBOX1 BASE/SIZE/WPTR/RPTR
     * 6..12  REGION3 CW0..CW6 BASE_ADDRESS
     * 13..19 REGION3 CW0..CW6 TOP_ADDRESS
     * 20..33 REGION3 CW0..CW6 OFFSET, OFFSET_HIGH (pairs)
     * 34..39 REGION4 OFFSET, OFFSET_HIGH; REGION5 OFFSET, OFFSET_HIGH;
     *        REGION4 TOP_ADDRESS; REGION5 TOP_ADDRESS
     * 40     SEC_CNTL */
    static const uint16_t t[RB_DMUBWIN_COUNT] = {
        0x1d4, 0x1d5, 0x1dc, 0x1dd, 0x1de, 0x1df,
        0x1a5, 0x1a6, 0x1a7, 0x1a8, 0x1a9, 0x1aa, 0x1ab,
        0x1ad, 0x1ae, 0x1af, 0x1b0, 0x1b1, 0x1b2, 0x1b3,
        0x1b5, 0x1b6, 0x1b7, 0x1b8, 0x1b9, 0x1ba, 0x1bb,
        0x1bc, 0x1bd, 0x1be, 0x1bf, 0x1c0, 0x1c1, 0x1c2,
        0x196, 0x197, 0x198, 0x199, 0x1a1, 0x1a2,
        0x1ce,
    };
    return (i < RB_DMUBWIN_COUNT) ? (uint32_t)t[i] : 0u;
}

/* 3bnd-bb: -rbgpudmubopt. DMCUB_SCRATCH14 (seg2 0x1f1) is the firmware "boot
 * options" word. Linux and the pre-OS firmware write 0x480 there: bit 7
 * enable_dpia, bit 10 sel_mux_phy_c_d_phy_f_g. Apple's DAL writes 0 (boot 191150,
 * and the window log in logs/boot-digfe-peer.txt, entries 77-80). Effective only
 * with -rbgpudmubwin. Tracking runs whether or not the token is armed; the token
 * only changes the value sent. Break-it: dmubopt_test.c (rule 48). */
#define RB_DMUBOPT_DW           (RB_DMUBWIN_SEG2 + 0x1f1u)   /* abs dword 0x36b1 */
#define RB_DMUBOPT_OR           0x00000480u

#define RB_DMUBOPT_NOT_TARGET   0u  /* not SCRATCH14: value unchanged, not counted */
#define RB_DMUBOPT_OFF          1u  /* SCRATCH14, token not armed: unchanged */
#define RB_DMUBOPT_SUB          2u  /* SCRATCH14, armed: sent = val | 0x480 */

typedef struct {
    uint32_t n;          /* SCRATCH14 writes that reached the hook */
    uint32_t req_last;   /* last value the DAL asked for */
    uint32_t req_or;     /* OR of every value the DAL asked for */
    uint32_t sent_last;  /* last value put on the wire */
    uint32_t subbed;     /* substitutions made (SUB only) */
} rb_dmubopt_t;

/* Decide and record one write. *out is ALWAYS written: the value to put on the
 * wire, which is val unless the code is SUB. Pure: no allocation, no logging, so
 * it is safe under the DAL hook's spin lock. */
static inline uint32_t rb_dmubopt_apply(rb_dmubopt_t *o, uint32_t dw, uint32_t val,
                                        int armed, uint32_t *out)
{
    uint32_t code;
    *out = val;
    if (dw != RB_DMUBOPT_DW)
        return RB_DMUBOPT_NOT_TARGET;
    if (!armed) {
        code = RB_DMUBOPT_OFF;
    } else {
        code = RB_DMUBOPT_SUB;
        *out = val | RB_DMUBOPT_OR;
    }
    o->n++;
    o->req_last = val;
    o->req_or |= val;
    o->sent_last = *out;
    if (code == RB_DMUBOPT_SUB)
        o->subbed++;
    return code;
}

#endif /* RB_DMUBWIN_H */
