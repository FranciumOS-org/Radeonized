/* rb_p1blank.h - 3bnd-fy: -rbgpup1blank, the external display black at restart.
 *
 * When WindowServer exits, Apple's DAL points HUBP1 at 0x1_00700000: its own
 * framebuffer base (0x1_00000000), which the chip does not decode as video
 * memory. The pipe underflows and the monitor shows solid white until reset.
 *
 * On that high-word write (1) HUBP1 is blanked: it stops fetching and the
 * output is black. The next good high word (0xF4) unblanks it. While held, a
 * DAL write of HUBP1_CNTL keeps the blank bit. Events only, no delay.
 *
 * Pure C, shared by the plugin and tools/hosttest. */
#ifndef RB_P1BLANK_H
#define RB_P1BLANK_H

#include <stdint.h>

#define RB_P1B_CNTL_DW   0x3b8fu  /* HUBP1_DCHUBP_CNTL */
#define RB_P1B_HI_DW     0x3ba7u  /* HUBPREQ1 PRIMARY_SURFACE_ADDRESS_HIGH */
#define RB_P1B_BAD_HI    0x1u
#define RB_P1B_GOOD_HI   0xf4u
#define RB_P1B_BLANK_EN  0x1u     /* HUBP_BLANK_EN, bit 0 */

enum { RB_P1B_NONE = 0, RB_P1B_BLANK = 1, RB_P1B_UNBLANK = 2 };

typedef struct {
    uint32_t held;      /* 1 while we hold the blank */
    uint32_t blanks;
    uint32_t unblanks;
    uint32_t forced;    /* DAL CNTL writes that had the bit put back */
} rb_p1blank_t;

/* Called for each DAL write that is about to reach the chip, dword address in
 * `dw`. May change *val. Returns what the caller must do to HUBP1_CNTL first. */
static inline int rb_p1blank_note(rb_p1blank_t *s, int armed, uint32_t dw, uint32_t *val)
{
    if (!s || !val || !armed)
        return RB_P1B_NONE;
    if (dw == RB_P1B_HI_DW) {
        if (*val == RB_P1B_BAD_HI && !s->held) {
            s->held = 1u;
            s->blanks++;
            return RB_P1B_BLANK;
        }
        if (*val == RB_P1B_GOOD_HI && s->held) {
            s->held = 0u;
            s->unblanks++;
            return RB_P1B_UNBLANK;
        }
        return RB_P1B_NONE;
    }
    if (dw == RB_P1B_CNTL_DW && s->held && !(*val & RB_P1B_BLANK_EN)) {
        *val |= RB_P1B_BLANK_EN;
        s->forced++;
    }
    return RB_P1B_NONE;
}

/* The new HUBP1_CNTL value for an action, from the current one. */
static inline uint32_t rb_p1blank_cntl(uint32_t cur, int act)
{
    if (act == RB_P1B_BLANK)
        return cur | RB_P1B_BLANK_EN;
    if (act == RB_P1B_UNBLANK)
        return cur & ~RB_P1B_BLANK_EN;
    return cur;
}

#endif /* RB_P1BLANK_H */
