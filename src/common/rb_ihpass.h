/* SPDX-License-Identifier: MIT */
/* 3bnd-ft: which of Apple's interrupt-ring (IH) register writes reach the chip.
 *
 * The DAL write policy refuses what it does not list, and the IH ring was never
 * listed: RBDIG2Drop held 0x1120 (IH_RB_CNTL) eight times, its base, pointers and
 * write-back address.  The ring stayed off, so no GPU interrupt ever arrived.
 *
 * Ring 0's own registers pass, plus the completion-interrupt bit of each job
 * source (rb_ih_src_bit), and only while a dial opens them.  Clock and
 * memory gating, storm control, rings 1 and 2 and the NBIO words stay refused:
 * MSI does not need them.  Offsets: OSSSYS seg0 0x10a0 + osssys_5_0_0_offset.h. */
#ifndef RB_IHPASS_H
#define RB_IHPASS_H

#include <stddef.h>
#include <stdint.h>

/* Job-completion interrupt enables, GC seg0 0x1260 + gc_10_3_0_offset.h.  The
 * filter refused them too (RBDIG2Drop), so no end-of-pipe entry reached the ring. */
#define RB_IH_SDMA0_CNTL    0x127cu     /* TRAP_ENABLE, bit 0 */
#define RB_IH_CP_RING0      0x306au     /* TIME_STAMP_INT_ENABLE, bit 26 */
#define RB_IH_CP_RING1      0x306bu
#define RB_IH_CP_ME1_PIPE0  0x3085u     /* pipes 0..3 */
#define RB_IH_CP_ME1_PIPE3  0x3088u
#define RB_IH_CP_STAMP      0x04000000u

#define RB_IH_RB_CNTL       0x1120u
#define RB_IH_RB_BASE       0x1121u
#define RB_IH_RB_BASE_HI    0x1122u
#define RB_IH_RB_RPTR       0x1123u
#define RB_IH_RB_WPTR       0x1124u
#define RB_IH_DOORBELL_RPTR 0x1127u
#define RB_IH_CNTL          0x1160u
/* 0x18d on OSSSYS 5.2.1 (navi10_ih.c, mmIH_CHICKEN_Sienna_Cichlid), not 0x18c.
 * Apple expects firmware to have set GPA_ENABLE; nothing sets it on an APU. */
#define RB_IH_CHICKEN       0x122du
#define RB_IH_CHICKEN_GPA   0x10u

#define RB_IH_CNTL_ENABLE   0x00000001u
#define RB_IH_CNTL_INTR     0x00020000u
#define RB_IH_CNTL_REARM    0x00200000u   /* an RPTR write short of WPTR sends again */
#define RB_IH_CNTL_SPACE(v) (((v) >> 28) & 7u)
#define RB_IH_SPACE_BUS     1u      /* Apple's ring is system memory */

#define RB_IH_MODE_OFF      0u
#define RB_IH_MODE_DRY      1u      /* ring on, interrupt off: look before it fires */
#define RB_IH_MODE_FULL     2u      /* a trial: cut off again, rb_ih_cut_check */
#define RB_IH_MODE_NOREARM  4u      /* the same trial with RPTR_REARM left out */
#define RB_IH_MODE_REG      5u      /* the same trial, Apple reading WPTR from the chip */
#define RB_IH_MODE_ON       6u      /* REG left running: no time limit, storm cut only */

/* The trial's cut-off.  Full mode froze the machine once (2026-12-22), so it
 * only runs bounded: a storm trips the window count from inside the handler, and
 * anything else trips the time limit.  Normal traffic is about 250 a second. */
#define RB_IH_TRIAL_NS      5000000000ull
#define RB_IH_WIN_NS        100000000ull
#define RB_IH_WIN_MAX       2000u
/* Left on, real work may finish thousands of jobs per window (measured peak 643
 * under a test burst), so only a runaway trips it. */
#define RB_IH_ON_WIN_MAX    20000u
#define RB_IH_CUT_STORM     1u
#define RB_IH_CUT_TIME      2u      /* seen by the handler */
#define RB_IH_CUT_TIMER     3u      /* seen by the timer */

/* 3bnd-fv: ON at boot (-rbgpuirq).  A 1 s poll that acts on state, not on time:
 * it arms once the DAL register path, the ring hooks and a live scheduler are all
 * there.  A dial the user has already used wins. */
#define RB_IH_BOOT_WAIT     0u
#define RB_IH_BOOT_ARM      1u
#define RB_IH_BOOT_STOP     2u
#define RB_IH_BOOT_TICKS    600u    /* then give up and stay polled */
#define RB_IH_BOOT_FAILS    3u
static inline uint32_t rb_ih_boot_step(uint32_t mode, int dialled, int ready,
                                       uint32_t fails, uint32_t ticks)
{
    if (mode != RB_IH_MODE_OFF || dialled) { return RB_IH_BOOT_STOP; }
    if (fails >= RB_IH_BOOT_FAILS || ticks >= RB_IH_BOOT_TICKS) { return RB_IH_BOOT_STOP; }
    return ready ? RB_IH_BOOT_ARM : RB_IH_BOOT_WAIT;
}

/* 3bnd-fz: sleep and wake are safe only after Apple's startInterrupts has
 * returned and the manager says enabled (flags byte bit 0, set by setEnabled
 * once the ring is up).  Calling sleepInterrupts earlier panicked a boot: the
 * ring's sub-object was still null. */
#define RB_IH_MGR_FLAGS     0x78u
static inline int rb_ih_mgr_ready(int started, uint8_t flags)
{
    return started && (flags & 1u) != 0u;
}

static inline int rb_ih_trial(uint32_t mode)
{
    return mode == RB_IH_MODE_FULL || mode == RB_IH_MODE_NOREARM ||
           mode == RB_IH_MODE_REG || mode == RB_IH_MODE_ON;
}

/* Apple's get_wptr reads the ring's memory copy of WPTR when ring+0xe4 bit 1 is
 * set, else the register:  testb $2,0xe4(%rsi); jne +d; movl $0x1124,%esi.
 * The memory copy lagged the register in both trials.  Fills at[] with each jne's
 * offset (the two bytes to NOP) and returns how many sites there are. */
static inline uint32_t rb_ih_wb_sites(const uint8_t *p, size_t n, size_t *at, uint32_t max)
{
    static const uint8_t pat[14] = { 0xf6, 0x86, 0xe4, 0x00, 0x00, 0x00, 0x02,
                                     0x75, 0x00, 0xbe, 0x24, 0x11, 0x00, 0x00 };
    uint32_t found = 0;
    for (size_t i = 0; i + sizeof(pat) <= n; i++) {
        size_t j = 0;
        while (j < sizeof(pat) && (j == 8u || p[i + j] == pat[j])) { j++; }
        if (j != sizeof(pat)) { continue; }
        if (found < max) { at[found] = i + 7u; }
        found++;
    }
    return found;
}

typedef struct {
    uint64_t start, win;    /* ns; start 0 = no trial */
    uint32_t n, win_n, peak;
    uint32_t forever;       /* RB_IH_MODE_ON */
} rb_ihcut_t;

/* One call per handler run.  0 = carry on, else why to cut. */
static inline uint32_t rb_ih_cut_check(rb_ihcut_t *c, uint64_t now)
{
    if (c->start == 0u) { return 0u; }
    c->n++;
    if (!c->forever && now - c->start >= RB_IH_TRIAL_NS) { return RB_IH_CUT_TIME; }
    if (now - c->win >= RB_IH_WIN_NS) { c->win = now; c->win_n = 0u; }
    if (++c->win_n > c->peak) { c->peak = c->win_n; }
    return c->win_n > (c->forever ? RB_IH_ON_WIN_MAX : RB_IH_WIN_MAX) ? RB_IH_CUT_STORM : 0u;
}

/* The one bit of a job source's register that may change; 0 = not such a
 * register.  Everything else in it stays as the chip has it. */
static inline uint32_t rb_ih_src_bit(uint32_t dw)
{
    if (dw == RB_IH_SDMA0_CNTL) { return 1u; }
    if (dw == RB_IH_CP_RING0 || dw == RB_IH_CP_RING1 ||
        (dw >= RB_IH_CP_ME1_PIPE0 && dw <= RB_IH_CP_ME1_PIPE3)) { return RB_IH_CP_STAMP; }
    return 0u;
}
static inline uint32_t rb_ih_src_merge(uint32_t cur, uint32_t val, uint32_t bit)
{
    return (cur & ~bit) | (val & bit);
}

typedef struct {
    volatile uint32_t mode;
    uint32_t gpa_ok;        /* RB_IH_CHICKEN read back with GPA_ENABLE set */
    uint32_t base;          /* last IH_RB_BASE that passed */
    uint32_t passed;
    uint32_t gated;         /* enables refused by the checks below */
    uint32_t cntl;          /* last IH_RB_CNTL as sent */
} rb_ihpass_t;

static inline int rb_ih_core(uint32_t dw)
{
    return (dw >= RB_IH_RB_CNTL && dw <= RB_IH_DOORBELL_RPTR) || dw == RB_IH_CNTL;
}

/* 1 = send *out, 0 = not ours, the normal policy decides.  The ring is turned on
 * only with a base this session wrote, in bus-address space, with the chip
 * accepting bus addresses: otherwise the GPU would write somewhere unintended. */
static inline int rb_ih_write(rb_ihpass_t *s, uint32_t dw, uint32_t val, uint32_t *out)
{
    const uint32_t mode = s->mode;
    if (mode == RB_IH_MODE_OFF || !rb_ih_core(dw)) { return 0; }
    if (dw == RB_IH_RB_BASE) { s->base = val; }
    if (dw == RB_IH_RB_CNTL) {
        if ((val & RB_IH_CNTL_ENABLE) &&
            (!s->gpa_ok || s->base == 0u ||
             RB_IH_CNTL_SPACE(val) != RB_IH_SPACE_BUS)) {
            val &= ~(RB_IH_CNTL_ENABLE | RB_IH_CNTL_INTR);
            s->gated++;
        }
        if (!rb_ih_trial(mode)) { val &= ~RB_IH_CNTL_INTR; }
        if (mode == RB_IH_MODE_NOREARM) { val &= ~RB_IH_CNTL_REARM; }
        s->cntl = val;
    }
    s->passed++;
    *out = val;
    return 1;
}

#endif /* RB_IHPASS_H */
