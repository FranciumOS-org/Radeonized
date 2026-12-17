/* rb_vhs.h - 3vhs: the validateHwState instrument and the canary substitution,
 * opt-in -rbgpudalnoremoval.
 *
 * WHAT IT WATCHES. Apple's AMDRadeonX6000_AmdRegisterAccess::validateHwState
 * (mangled __ZN32AMDRadeonX6000_AmdRegisterAccess15validateHwStateEjjj,
 * AMDRadeonX6000Framebuffer, defined at 0xbf70a10 in build/re, rule 1). The
 * kext hook counts every call and captures the FIRST call in which the two
 * reads agreed and both were 0xFFFFFFFF. The route calls the original on every
 * call and returns its result: this part is measurement only.
 *
 * WHAT THE CANARY SUBSTITUTION DOES (the part that changes behaviour). The
 * removal in validateHwState is reached only when the register at this->0x38b8
 * (the CANARY id, written at 0xbf7083a from an init field) reads 0xFFFFFFFF
 * through the same hwReadReg32 the DAL uses. The hypothesis is that this chip
 * answers all-ones for that id. The hook, when armed, returns 0 instead of
 * 0xFFFFFFFF for a read of the canary id, and changes nothing else: the real
 * value still goes to the ring and the trace note, and every other register is
 * returned unchanged. A canary that reads 0 makes validateHwState return a
 * fresh read of the register and fire nothing (0xbf70a67 -> 0xbf70ba3).
 *
 * WHAT IS NOT PROVEN. That the removal stops. validateHwState reaches the
 * removal only on the canary path, and there may be other ways into it that
 * this does not cover. Nothing in this build has been run on hardware. The
 * next boot reads vhs_canary (the id the chip gave), vhs_canreads and
 * vhs_canraw (what it answered), vhs_canfix (how often the substitution fired),
 * and whether the "Surprise Removal" lines stop. If the canary id never reads
 * all-ones, vhs_canfix stays 0 and this is ruled out.
 *
 * PER-OS. The canary offset 0x38b8 was read from the 25G342 (Tahoe) disassembly
 * only. The gate is RB_OSD_KEXTOFF, which the rb_osver.h Sequoia row also
 * carries; that row was NOT re-measured for this offset. Treat it as
 * unverified on Sequoia.
 *
 * PURE. No kernel calls, no allocation, no locks. The kext supplies the state,
 * the self pointer and the publish; everything that decides is here, so
 * hosttest decides it too (rule 14: refusals are codes, not bools).
 *
 * CONCURRENCY. The state is written from hooks that can run on more than one
 * thread. A lost update is possible; the counts are a lower bound, as in
 * rb_dalregress.h, and the first capture or first substitution can be doubled
 * under a race. The kext publishes on the first event and every 256th, so the
 * published counts can lag by up to 255 events (rule 31).
 *
 * BREAK-IT GUARDS (rule 48), validateHwState instrument (V):
 *   V1  calls counts every call, not only the equal ones.
 *   V2  eq counts equal pairs, whatever their value.
 *   V3  ffff counts DEAD reads whatever p3 was.
 *   V4  the capture needs eq AND dead, not dead alone.
 *   V5  the capture needs eq AND dead, not eq alone.
 *   V6  the first capture is written once and never overwritten.
 *   V7  first_idx is the 1-based index of the capturing call (after the bump).
 *   V8  first_reg is the register the DAL asked for, not p2.
 *   V9  the gate needs the OS to be measured as well as the argument.
 *   V10 the gate needs the argument as well as the OS.
 *   V11 publish is due on call 1 and every 256th call, and not between.
 *   V12 publish is due on the capturing call, whatever its index.
 *   V13 note returns 1 only on the capturing call, not on every eligible one.
 *
 * BREAK-IT GUARDS (rule 48), canary substitution (C):
 *   C1  the gate refuses everything when OS is not measured (no read counted).
 *   C2  the gate refuses everything without the argument.
 *   C3  a self pointer below the heap floor reads nothing and counts nothing.
 *   C4  a read of a register other than the canary is returned unchanged and
 *       never counted as a canary read.
 *   C5  a canary read that is not all-ones is returned unchanged (PASS).
 *   C6  the substituted value is 0, not any other.
 *   C7  canreads counts a canary read whatever its value (valid or DEAD).
 *   C8  canfix counts substitutions only, never a PASS.
 *   C9  canraw keeps the FIRST raw value it saw.
 *   C10 canraw records the first read even when that read is DEAD.
 *   C11 a canary note returns 1 on first sight and on a change, never on a repeat.
 *   C12 a canary note records the new id, so a repeat is a repeat.
 *   C13 a canary note with no self pointer returns 0 and records nothing.
 *   C14 the heap floor is 0xffffff8000000000 (rule 19), not any lower address.
 *   C15 the self span refuses an address that would run off the top of the
 *       address space.
 *   C16 the publish for a canary read fires on the first substitution, not
 *       only on the 1st, 256th, ... read.
 *   C17 the canary publish fires on PASS and FIX reads only, not on refusals.
 */
#ifndef RB_VHS_H
#define RB_VHS_H

#include <stdint.h>

#define RB_VHS_DEAD         0xffffffffu   /* what a block that did not answer reads */
#define RB_VHS_NONE         0xffffffffu   /* seed for first_reg / first_idx / canary: no value yet */
#define RB_VHS_PUBLISH_MASK 0xffu         /* republish every 256th call */

/* The canary id lives at this->0x38b8 (validateHwState, read at 0xbf70a4b;
 * written at 0xbf7083a). The heap floor is rule 19's kalloc'd floor, the same
 * value rb_dalring.h uses. The span keeps the canary word and the flag at
 * 0x38bc inside the object's address range. */
#define RB_VHS_CANARY_OFF   0x38b8u
#define RB_VHS_HEAP_FLOOR   0xffffff8000000000ULL
#define RB_VHS_SELF_SPAN    0x38c0u

enum {
    RB_VHS_CAN_OFF    = 0,   /* gate refused: nothing read, nothing changed     */
    RB_VHS_CAN_NOSELF = 1,   /* self below the heap floor: canary not read      */
    RB_VHS_CAN_MISS   = 2,   /* reg is not the canary: returned unchanged       */
    RB_VHS_CAN_PASS   = 3,   /* canary read, not all-ones: returned unchanged   */
    RB_VHS_CAN_FIX    = 4,   /* canary read all-ones: returned as RB_VHS_CANFIX_VAL */
};
#define RB_VHS_CANFIX_VAL   0u

typedef struct {
    uint64_t calls;       /* every validateHwState call that reached the hook  */
    uint64_t eq;          /* calls with p2 == p3                               */
    uint64_t ffff;        /* calls with p2 == RB_VHS_DEAD                      */
    uint64_t first_idx;   /* 1-based index of the capturing call; 0 = none    */
    uint32_t first_reg;   /* the register the DAL asked for on that call      */
    uint32_t captured;    /* 1 once the capture has been written               */
    uint32_t can_seen;    /* the canary id has been recorded at least once     */
    uint32_t canary;      /* the last canary id recorded                       */
    uint64_t canreads;    /* hwReadReg32 calls that asked for the canary id    */
    uint64_t canfix;      /* canary reads returned as RB_VHS_CANFIX_VAL       */
    uint32_t canraw;      /* the first raw value seen for the canary id       */
    uint32_t canraw_set;  /* canraw holds a value                             */
} rb_vhs_state_t;

/* Armed only when the argument is set AND this OS has measured offsets. A
 * boot that fails either gate publishes armed 0 and routes nothing. */
static inline uint32_t rb_vhs_gate(uint32_t argset, uint32_t osOk) {
    return (argset && osOk) ? 1u : 0u;
}

/* Record one call. p2 is the raw value read, p3 the second read. Returns 1 ONLY
 * on the call that writes the capture (the first equal pair that reads DEAD);
 * every other call, including later qualifying ones, returns 0. */
static inline int rb_vhs_note(rb_vhs_state_t *st, uint32_t reg, uint32_t p2, uint32_t p3) {
    const int eq   = (p2 == p3);
    const int dead = (p2 == RB_VHS_DEAD);
    st->calls++;                              /* V1: every call */
    if (eq)
        st->eq++;                             /* V2 */
    if (dead)
        st->ffff++;                           /* V3 */
    if (!st->captured && eq && dead) {        /* V4, V5, V6 */
        st->captured  = 1u;
        st->first_reg = reg;                  /* V8 */
        st->first_idx = st->calls;            /* V7 */
        return 1;                             /* V13 */
    }
    return 0;
}

/* Republish when the capture just happened (V12), on the first call and on
 * every 256th (V11). Otherwise the counters are left alone, as in rbgpu_dal_count. */
static inline int rb_vhs_publish_due(uint64_t calls, int captured_now) {
    if (captured_now)
        return 1;
    return calls == 1u || (calls & RB_VHS_PUBLISH_MASK) == 0u;
}

/* True when a self pointer is a kalloc'd object address that leaves room for
 * the canary word and the flag at 0x38bc (C3, C14, C15). */
static inline int rb_vhs_self_ok(uint64_t self) {
    return self >= RB_VHS_HEAP_FLOOR && self <= (uint64_t)-1 - RB_VHS_SELF_SPAN;
}

/* Record the canary id the kext just read. Returns 1 on first sight and on a
 * change, which is when the kext publishes vhs_canary (C11, C12, C13). */
static inline int rb_vhs_can_note_canary(rb_vhs_state_t *st, uint32_t canary, int selfOk) {
    if (!selfOk)
        return 0;
    if (st->can_seen && st->canary == canary)
        return 0;
    st->can_seen = 1u;
    st->canary   = canary;
    return 1;
}

/* One hwReadReg32 call. raw is the value the original returned; *out is what
 * the hook must return. Returns an RB_VHS_CAN_* code. Counts only on the
 * canary id, only when armed, and only when the self pointer is sane. */
static inline unsigned rb_vhs_can_step(rb_vhs_state_t *st, uint32_t argset, uint32_t osOk,
                                       int selfOk, uint32_t reg, uint32_t canary,
                                       uint32_t raw, uint32_t *out) {
    *out = raw;
    if (!rb_vhs_gate(argset, osOk))          /* C1, C2 */
        return RB_VHS_CAN_OFF;
    if (!selfOk)                             /* C3 */
        return RB_VHS_CAN_NOSELF;
    if (reg != canary)                       /* C4 */
        return RB_VHS_CAN_MISS;
    st->canreads++;                          /* C7 */
    if (!st->canraw_set) {                   /* C9, C10 */
        st->canraw_set = 1u;
        st->canraw     = raw;
    }
    if (raw != RB_VHS_DEAD)                  /* C5 */
        return RB_VHS_CAN_PASS;
    st->canfix++;                            /* C8 */
    *out = RB_VHS_CANFIX_VAL;                /* C6 */
    return RB_VHS_CAN_FIX;
}

/* Republish the canary counters? Only after a PASS or FIX read, and then on the
 * first canary read, the first substitution, and every 256th canary read
 * (C16, C17). A refusal or a miss never republishes. */
static inline int rb_vhs_can_publish_due(const rb_vhs_state_t *st, unsigned code) {
    if (code != RB_VHS_CAN_PASS && code != RB_VHS_CAN_FIX)   /* C17 */
        return 0;
    return rb_vhs_publish_due(st->canreads, code == RB_VHS_CAN_FIX && st->canfix == 1u);
}

#endif /* RB_VHS_H */
