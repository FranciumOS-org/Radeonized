/* rb_vhs.h: the validateHwState instrument (3vhs).
 *
 * Each case pins one guard from the header's list (V1-V13):
 *  - every call is counted, the equal pairs and the DEAD reads are counted on
 *    their own terms (V1, V2, V3);
 *  - the first capture needs an equal pair that reads DEAD, not either alone
 *    (V4, V5), is written once (V6), records the 1-based call index (V7) and the
 *    register asked for, not p2 (V8), and note returns 1 only on that call (V13);
 *  - the gate needs both the argument and the OS (V9, V10);
 *  - publish is due on the first call, every 256th, and on the capturing call,
 *    and not between (V11, V12).
 * Canary substitution (C1-C17, listed in rb_vhs.h): the gate and the self span
 * refuse before anything is read or counted; only a read of the canary id is
 * counted; only an all-ones canary read is changed, to 0; the first raw value
 * is kept; a canary note fires on first sight and on change; the canary publish
 * fires on PASS and FIX reads only.
 * Nothing here depends on the kernel: the header is the whole logic.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_vhs.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL vhs: %s\n", what); fails++; }
}

static void case_counts(void) {
    rb_vhs_state_t st;
    int cap;
    memset(&st, 0, sizeof(st));
    cap = rb_vhs_note(&st, 0x11u, 1u, 2u);               /* unequal, live     */
    ck(cap == 0, "call 1 (unequal, live) is not the capture");
    rb_vhs_note(&st, 0x22u, 5u, 5u);                     /* equal, live       */
    cap = rb_vhs_note(&st, 0x1234u, RB_VHS_DEAD, RB_VHS_DEAD);  /* the capture */
    ck(cap == 1, "call 3 (equal, DEAD) is the capture");
    rb_vhs_note(&st, 0x44u, RB_VHS_DEAD, 7u);            /* DEAD, unequal     */
    rb_vhs_note(&st, 0x55u, 9u, 9u);                     /* equal, live       */
    ck(st.calls == 5, "calls counts all five calls (V1)");
    ck(st.eq == 3, "eq counts the three equal pairs (V2)");
    ck(st.ffff == 2, "ffff counts both DEAD reads, equal or not (V3)");
    ck(st.captured == 1, "captured is set by the capture");
    ck(st.first_idx == 3, "first_idx is the 1-based index of the capture (V7)");
    ck(st.first_reg == 0x1234u, "first_reg is the register asked for, not p2 (V8)");
}

static void case_capture_needs_both(void) {
    rb_vhs_state_t a, b;
    int capA, capB;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    capA = rb_vhs_note(&a, 0x10u, RB_VHS_DEAD, 7u);      /* DEAD alone        */
    capB = rb_vhs_note(&b, 0x10u, 5u, 5u);               /* equal alone       */
    ck(capA == 0 && a.captured == 0, "DEAD without an equal pair does not capture (V4)");
    ck(capB == 0 && b.captured == 0, "an equal pair that is not DEAD does not capture (V5)");
    ck(a.ffff == 1 && a.eq == 0, "the DEAD-alone call is counted as ffff, not eq");
    ck(b.eq == 1 && b.ffff == 0, "the equal-alone call is counted as eq, not ffff");
}

static void case_capture_once(void) {
    rb_vhs_state_t st;
    int cap1, cap2, cap3;
    memset(&st, 0, sizeof(st));
    rb_vhs_note(&st, 0x10u, 1u, 2u);
    cap1 = rb_vhs_note(&st, 0x1234u, RB_VHS_DEAD, RB_VHS_DEAD);  /* call 2: captures */
    cap2 = rb_vhs_note(&st, 0x9999u, RB_VHS_DEAD, RB_VHS_DEAD);  /* call 3: must not  */
    cap3 = rb_vhs_note(&st, 0x7777u, RB_VHS_DEAD, RB_VHS_DEAD);  /* call 4: must not  */
    ck(cap1 == 1, "the first qualifying call returns 1");
    ck(cap2 == 0 && cap3 == 0, "later qualifying calls return 0 (V13)");
    ck(st.first_reg == 0x1234u, "first_reg is still the first capture's (V6)");
    ck(st.first_idx == 2, "first_idx is still the first capture's (V6)");
    ck(st.ffff == 3 && st.eq == 3, "the later calls are still counted (V2, V3)");
}

static void case_no_capture(void) {
    rb_vhs_state_t st;
    uint32_t i;
    memset(&st, 0, sizeof(st));
    for (i = 0; i < 300u; i++)
        rb_vhs_note(&st, i, i, i + 1u);   /* equal never, DEAD never */
    ck(st.calls == 300 && st.eq == 0 && st.ffff == 0, "300 non-qualifying calls are counted");
    ck(st.captured == 0 && st.first_idx == 0, "no capture without a qualifying pair");
    ck(RB_VHS_NONE == 0xffffffffu, "the seed for first_reg and first_idx is all ones");
}

static void case_gate(void) {
    ck(rb_vhs_gate(1u, 1u) == 1u, "armed when the argument and the OS both hold");
    ck(rb_vhs_gate(1u, 0u) == 0u, "not armed on an unmeasured OS (V9)");
    ck(rb_vhs_gate(0u, 1u) == 0u, "not armed without the argument (V10)");
    ck(rb_vhs_gate(0u, 0u) == 0u, "not armed with neither");
}

static void case_publish(void) {
    ck(rb_vhs_publish_due(1u, 0), "due on the first call (V11)");
    ck(!rb_vhs_publish_due(2u, 0), "not due on the second call (V11)");
    ck(!rb_vhs_publish_due(128u, 0), "not due on call 128 (V11: mask is 0xff, not 0x7f)");
    ck(!rb_vhs_publish_due(255u, 0), "not due on call 255 (V11)");
    ck(rb_vhs_publish_due(256u, 0), "due on call 256 (V11)");
    ck(!rb_vhs_publish_due(257u, 0), "not due on call 257 (V11)");
    ck(rb_vhs_publish_due(512u, 0), "due on call 512 (V11)");
    ck(rb_vhs_publish_due(3u, 1), "due on a capturing call at index 3 (V12)");
}


static void case_self_ok(void) {
    ck(rb_vhs_self_ok(0xffffff8000000000ULL) == 1, "the kalloc floor itself is accepted (C14)");
    ck(rb_vhs_self_ok(0xffffff7fffffffffULL) == 0, "one byte below the kalloc floor is refused (C14)");
    ck(rb_vhs_self_ok(0x1000ULL) == 0, "a low address is refused (C14)");
    ck(rb_vhs_self_ok(0ULL) == 0, "NULL is refused (C3)");
    ck(rb_vhs_self_ok(0xffffffffffffc73fULL) == 1, "the last address whose span fits is accepted (C15)");
    ck(rb_vhs_self_ok(0xffffffffffffc740ULL) == 0, "an address whose span runs off the top is refused (C15)");
}

static void case_gate_refuses(void) {
    rb_vhs_state_t st;
    uint32_t out = 0;
    unsigned c;
    memset(&st, 0, sizeof(st));
    c = rb_vhs_can_step(&st, 1u, 0u, 1, 5u, 5u, RB_VHS_DEAD, &out);
    ck(c == RB_VHS_CAN_OFF && out == RB_VHS_DEAD, "unmeasured OS: returned unchanged (C1)");
    ck(st.canreads == 0 && st.canfix == 0, "unmeasured OS: nothing counted (C1)");
    c = rb_vhs_can_step(&st, 0u, 1u, 1, 5u, 5u, RB_VHS_DEAD, &out);
    ck(c == RB_VHS_CAN_OFF && out == RB_VHS_DEAD, "no argument: returned unchanged (C2)");
    ck(st.canreads == 0 && st.canfix == 0, "no argument: nothing counted (C2)");
}

static void case_no_self(void) {
    rb_vhs_state_t st;
    uint32_t out = 0;
    unsigned c;
    memset(&st, 0, sizeof(st));
    c = rb_vhs_can_step(&st, 1u, 1u, 0, 5u, 5u, RB_VHS_DEAD, &out);
    ck(c == RB_VHS_CAN_NOSELF && out == RB_VHS_DEAD, "self refused: returned unchanged (C3)");
    ck(st.canreads == 0 && st.canfix == 0, "self refused: nothing counted (C3)");
}

static void case_miss(void) {
    rb_vhs_state_t st;
    uint32_t out = 0;
    unsigned c;
    memset(&st, 0, sizeof(st));
    c = rb_vhs_can_step(&st, 1u, 1u, 1, 7u, 5u, RB_VHS_DEAD, &out);
    ck(c == RB_VHS_CAN_MISS && out == RB_VHS_DEAD, "another register is returned unchanged (C4)");
    ck(st.canreads == 0 && st.canfix == 0, "another register is never counted as a canary read (C4)");
}

static void case_pass(void) {
    rb_vhs_state_t st;
    uint32_t out = 0;
    unsigned c;
    memset(&st, 0, sizeof(st));
    c = rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, 0x1234u, &out);
    ck(c == RB_VHS_CAN_PASS && out == 0x1234u, "a canary read that is not all-ones is returned as read (C5)");
    ck(st.canreads == 1, "a valid canary read is counted (C7)");
    ck(st.canfix == 0, "a PASS is not a substitution (C8)");
}

static void case_fix(void) {
    rb_vhs_state_t st;
    uint32_t out = 0xdeadu;
    unsigned c;
    memset(&st, 0, sizeof(st));
    c = rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, RB_VHS_DEAD, &out);
    ck(c == RB_VHS_CAN_FIX, "an all-ones canary read is a FIX");
    ck(out == 0u, "the substituted value is 0 (C6)");
    ck(st.canreads == 1 && st.canfix == 1, "a FIX is counted as a read and as a substitution (C7, C8)");
}

static void case_raw_first(void) {
    rb_vhs_state_t st;
    uint32_t out = 0;
    memset(&st, 0, sizeof(st));
    rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, RB_VHS_DEAD, &out);   /* first: DEAD */
    rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, 0x55u, &out);         /* second: valid */
    ck(st.canraw_set == 1, "canraw is set by the first canary read (C10)");
    ck(st.canraw == RB_VHS_DEAD, "a first read that is DEAD is still the first raw value (C10)");
    ck(st.canreads == 2, "both reads counted (C7)");
}

static void case_raw_keeps_first(void) {
    rb_vhs_state_t st;
    uint32_t out = 0;
    memset(&st, 0, sizeof(st));
    rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, 0x11u, &out);
    rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, 0x22u, &out);
    ck(st.canraw == 0x11u, "canraw keeps the first raw value, not the latest (C9)");
}

static void case_note(void) {
    rb_vhs_state_t st;
    memset(&st, 0, sizeof(st));
    ck(rb_vhs_can_note_canary(&st, 5u, 1) == 1, "first sight of a canary is a note (C11)");
    ck(rb_vhs_can_note_canary(&st, 5u, 1) == 0, "a repeat of the same canary is not a note (C11)");
    ck(rb_vhs_can_note_canary(&st, 6u, 1) == 1, "a change of canary is a note (C11)");
    ck(rb_vhs_can_note_canary(&st, 6u, 1) == 0, "a repeat after the change is not a note (C12)");
    ck(st.canary == 6u, "the recorded canary is the latest one (C12)");
    memset(&st, 0, sizeof(st));
    ck(rb_vhs_can_note_canary(&st, 9u, 0) == 0, "no self pointer: no note (C13)");
    ck(st.can_seen == 0, "no self pointer: nothing recorded (C13)");
}

static void case_publish_can(void) {
    rb_vhs_state_t st;
    uint32_t out = 0;
    unsigned c;
    memset(&st, 0, sizeof(st));
    c = rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, 0x10u, &out);             /* PASS, canreads 1 */
    ck(rb_vhs_can_publish_due(&st, c) == 1, "a PASS on the first canary read is published");
    c = rb_vhs_can_step(&st, 1u, 1u, 1, 7u, 5u, RB_VHS_DEAD, &out);       /* MISS */
    ck(rb_vhs_can_publish_due(&st, c) == 0, "a miss never publishes (C17)");
    c = rb_vhs_can_step(&st, 1u, 1u, 0, 5u, 5u, RB_VHS_DEAD, &out);       /* NOSELF */
    ck(rb_vhs_can_publish_due(&st, c) == 0, "a refusal never publishes (C17)");
    c = rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, RB_VHS_DEAD, &out);       /* FIX, canreads 2, canfix 1 */
    ck(rb_vhs_can_publish_due(&st, c) == 1, "the first substitution is published, not only the 1st/256th read (C16)");
    c = rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, RB_VHS_DEAD, &out);       /* FIX, canreads 3, canfix 2 */
    ck(rb_vhs_can_publish_due(&st, c) == 0, "a later substitution between 1st and 256th is not published");
    memset(&st, 0, sizeof(st));
    for (unsigned i = 0; i < 255u; i++)
        c = rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, 0x10u, &out);
    ck(rb_vhs_can_publish_due(&st, c) == 0, "canary read 255 is not published");
    c = rb_vhs_can_step(&st, 1u, 1u, 1, 5u, 5u, 0x10u, &out);
    ck(rb_vhs_can_publish_due(&st, c) == 1, "canary read 256 is published (every 256th)");
}

int vhs_tests(void) {
    fails = 0;
    case_counts();
    case_capture_needs_both();
    case_capture_once();
    case_no_capture();
    case_gate();
    case_publish();
    case_self_ok();
    case_gate_refuses();
    case_no_self();
    case_miss();
    case_pass();
    case_fix();
    case_raw_first();
    case_raw_keeps_first();
    case_note();
    case_publish_can();
    if (fails == 0)
        printf("vhs: ok\n");
    return fails;
}
