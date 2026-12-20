/* 3bnd-cu / 3bnd-dc: framebufferIndex record and kernel refusal record (src/common/rb_pipelog.h).
 *
 * Checks the pure logic: the arm decision (-rbgpudalbind or -rbgputxlog, never with
 * -rbgpunopipelog), the five-kind prologue guard, the pointer floors, the bounded metaclass
 * copy, the call record (kinds, full return code, self index, cap, saturation, the
 * refused kind, NULL state), the NVRAM note decision and budget, and the note text.
 * The routes, the hooks, and the publish are in the plugin: the build and kmutil check them.
 *
 * Break-it guards (rule 48), each mutated in a copy of the header and caught (journal 3bnd-dc):
 *   P1  arm ignores -rbgputxlog.       P2  arm ignores -rbgpunopipelog when txlog is on.
 *   P3  prologue checks four bytes.    P4  pointer floor dropped.
 *   P5  kind not range-checked.        P6  return masked to the low byte.
 *   P7  selfidx not recorded.          P8  metaclass copy bound off by one.
 *   P9  NVRAM note budget not enforced.  P10 note due with no new call.
 *   P11 note writes past the buffer.   P12 an omitted token is not counted in " +N".
 *   P13 hex return zero-padded or dropped.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>

#include "../../src/common/rb_pipelog.h"

static int fails;
#define CK(c) do { if (!(c)) { printf("FAIL pipelog: %s (line %d)\n", #c, __LINE__); fails++; } } while (0)

int pipelog_tests(void);

int pipelog_tests(void)
{
    static rb_pipelog_t st;
    static const uint8_t good[6] = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    static const uint8_t good14[6] = { 0x55, 0x48, 0x89, 0xe5, 0x41, 0x56 };
    static const uint8_t branch5[6] = { 0x55, 0x48, 0x89, 0xe5, 0x74, 0x0a };
    static const uint8_t branch0[6] = { 0xe9, 0x48, 0x89, 0xe5, 0x41, 0x57 };
    static const uint8_t wrong4[6] = { 0x55, 0x48, 0x89, 0xe5, 0x40, 0x57 };
    char name[RB_PIPELOG_CLS_BYTES];
    char note[RB_PIPELOG_NOTE_BYTES];
    uint32_t n, i;
    const char *fbname = "AMDRadeonX6000_AmdRadeonFramebuffer";
    const char *longname =
        "AMDRadeonX6000_AmdRadeonFramebuffer_AMDRadeonX6000_AmdRadeonFramebuffer_xx";

    /* ---- layout: the blob the refresh thread publishes ---- */
    CK(sizeof(rb_pipelog_call_t) == 80);
    CK(offsetof(rb_pipelog_call_t, fb_id) == 24);
    CK(offsetof(rb_pipelog_call_t, cls) == 32);
    CK(offsetof(rb_pipelog_t, call) == 48);
    CK(sizeof(rb_pipelog_t) == 48u + RB_PIPELOG_CAP * 80u);

    /* ---- P1, P2 arm: -rbgpudalbind or -rbgputxlog, never with -rbgpunopipelog ---- */
    CK(rb_pipelog_armed(1, 0, 0) == 1u);
    CK(rb_pipelog_armed(0, 1, 0) == 1u);                 /* P1: txlog alone arms it */
    CK(rb_pipelog_armed(1, 1, 0) == 1u);
    CK(rb_pipelog_armed(0, 0, 0) == 0u);
    CK(rb_pipelog_armed(1, 0, 1) == 0u);
    CK(rb_pipelog_armed(0, 1, 1) == 0u);                 /* P2: nopipelog disarms with txlog */
    CK(rb_pipelog_armed(1, 1, 1) == 0u);

    /* ---- P3 prologue guard (rule 2): the same five bytes for all five routes ---- */
    CK(rb_pipelog_prologue_ok(good, 5) == 1);            /* push r15 */
    CK(rb_pipelog_prologue_ok(good14, 5) == 1);          /* push r14 (start) */
    CK(rb_pipelog_prologue_ok(branch5, 5) == 0);
    CK(rb_pipelog_prologue_ok(branch0, 5) == 0);
    CK(rb_pipelog_prologue_ok(wrong4, 5) == 0);
    CK(rb_pipelog_prologue_ok(good, 4) == 0);
    CK(rb_pipelog_prologue_ok(0, 5) == 0);

    /* ---- P4 pointer floors (rule 19) ---- */
    CK(rb_pipelog_ptr_ok(0xffffff8000100000ULL, 0xffffff8000000000ULL) == 1);
    CK(rb_pipelog_ptr_ok(0xffffff7fffffffffULL, 0xffffff8000000000ULL) == 0);
    CK(rb_pipelog_ptr_ok(0xffffff7f80001000ULL, RB_PIPELOG_KEXT_FLOOR) == 1);
    CK(rb_pipelog_ptr_ok(0xffffff7f7fffffffULL, RB_PIPELOG_KEXT_FLOOR) == 0);
    CK(rb_pipelog_ptr_ok(0x1000ULL, RB_PIPELOG_KEXT_FLOOR) == 0);
    CK(rb_pipelog_ptr_ok(0ULL, RB_PIPELOG_KEXT_FLOOR) == 0);

    /* ---- P8 bounded metaclass copy ---- */
    memset(name, 0x5a, sizeof(name));
    n = rb_pipelog_cls_copy(name, RB_PIPELOG_CLS_BYTES, fbname);
    CK(n == strlen(fbname));
    CK(strcmp(name, fbname) == 0);
    n = rb_pipelog_cls_copy(name, RB_PIPELOG_CLS_BYTES, longname);
    CK(n == RB_PIPELOG_CLS_BYTES - 1u);
    CK(name[RB_PIPELOG_CLS_BYTES - 1u] == 0);
    CK(rb_pipelog_cls_copy(name, RB_PIPELOG_CLS_BYTES, 0) == 0u);
    CK(name[0] == 0);

    /* ---- NULL state and refused kind: nothing recorded ---- */
    CK(rb_pipelog_offer(0, RB_PIPELOG_K_INIT, 1, 1, 0, 0, 1, 0x1000000000ULL, 1, fbname) == 0);
    rb_pipelog_init(&st, 1u, 1u, RB_PIPELOG_WHY_OK);
    CK(rb_pipelog_offer(&st, RB_PIPELOG_KINDS, 1, 1, 0, 0, 0, 0, 0, 0) == 0);   /* P5 */
    CK(rb_pipelog_offer(&st, 9u, 1, 1, 0, 0, 0, 0, 0, 0) == 0);
    CK(st.total == 0u && st.kept == 0u);
    CK(st.ver == RB_PIPELOG_VER);
    CK(st.armed == 1u && st.routed == 1u && st.why == RB_PIPELOG_WHY_OK);

    /* ---- the init call: index, self index read back, fb, name ---- */
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_INIT, 1u, 1u, 1, 1u, 1, 0x1000005d3ULL, 1, fbname) == 1);
    CK(st.total == 1u && st.kept == 1u);
    CK(st.call[0].seq == 1u && st.call[0].index == 1u && st.call[0].ret == 1u);
    CK(st.call[0].selfidx == 1u);
    CK((st.call[0].flags & RB_PIPELOG_F_SELF) != 0u);
    CK((st.call[0].flags >> RB_PIPELOG_KIND_SHIFT) == RB_PIPELOG_K_INIT);
    CK(st.call[0].fb_id == 0x1000005d3ULL);
    CK(st.call[0].flags & RB_PIPELOG_F_FB);
    CK(st.call[0].flags & RB_PIPELOG_F_CLS);
    CK(strcmp(st.call[0].cls, fbname) == 0);

    /* ---- P6 the full return code survives: IOReturn 0xe00002c5 is not masked ---- */
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_SETIDX, 2u, 0xe00002c5u, 0, 0, 0, 0, 0, 0) == 1);
    CK(st.call[1].ret == 0xe00002c5u);
    CK(st.call[1].index == 2u);
    CK((st.call[1].flags >> RB_PIPELOG_KIND_SHIFT) == RB_PIPELOG_K_SETIDX);
    CK((st.call[1].flags & RB_PIPELOG_F_SELF) == 0u);
    CK(st.call[1].fb_id == 0u && st.call[1].cls[0] == 0);

    /* a 0 init return, with the name not read */
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_INIT, 0u, 0u, 1, 0u, 0, 0, 0, 0) == 1);
    CK(st.call[2].ret == 0u && st.call[2].index == 0u);
    CK((st.call[2].flags & (RB_PIPELOG_F_FB | RB_PIPELOG_F_CLS)) == 0u);
    CK((st.call[2].flags & RB_PIPELOG_F_SELF) != 0u);

    /* the open-time kinds */
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_UCINIT, 0u, 1u, 0, 0, 0, 0, 0, 0) == 1);
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_UCSTART, 0u, 1u, 0, 0, 0, 0, 0, 0) == 1);
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_CAPS, 0u, 0xe00002c2u, 0, 0, 0, 0, 0, 0) == 1);
    CK(st.call[3].ret == 1u && st.call[4].ret == 1u && st.call[5].ret == 0xe00002c2u);

    /* ---- P5/cap: 16 kept in order, the rest counted in dropped ---- */
    for (i = 6u; i < 20u; i++) {
        CK(rb_pipelog_offer(&st, RB_PIPELOG_K_SETIDX, i, 0x01u, 0, 0, 0, 0, 0, 0) == 1);
    }
    CK(st.total == 20u);
    CK(st.kept == RB_PIPELOG_CAP);
    CK(st.dropped == 4u);
    CK(st.call[RB_PIPELOG_CAP - 1u].seq == 16u);

    /* ---- saturation of total and dropped ---- */
    st.total = 0xfffffffeu;
    st.dropped = 0xffffffffu;
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_CAPS, 0u, 1u, 0, 0, 0, 0, 0, 0) == 1);
    CK(st.total == 0xffffffffu && st.dropped == 0xffffffffu);
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_CAPS, 0u, 1u, 0, 0, 0, 0, 0, 0) == 1);
    CK(st.total == 0xffffffffu && st.dropped == 0xffffffffu);

    /* ---- the NVRAM note: due on a new call, budget-limited, marked once ---- */
    rb_pipelog_init(&st, 1u, 1u, RB_PIPELOG_WHY_OK);
    CK(rb_pipelog_note_due(&st) == 0);                   /* nothing kept yet */
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_INIT, 1u, 1u, 1, 1u, 1, 0x1000005d3ULL, 1, fbname) == 1);
    CK(rb_pipelog_note_due(&st) == 1);                   /* P10 */
    rb_pipelog_note_mark(&st);
    CK(rb_pipelog_note_due(&st) == 0);                   /* P10: same total, no note */
    CK(st.notes == 1u && st.noted == 1u);
    CK(rb_pipelog_offer(&st, RB_PIPELOG_K_SETIDX, 2u, 0u, 0, 0, 0, 0, 0, 0) == 1);
    CK(rb_pipelog_note_due(&st) == 1);
    rb_pipelog_note_mark(&st);
    {
        uint32_t writes = 0u;
        const uint32_t before = st.notes;                /* 2 notes so far */
        for (i = 0u; i < 40u; i++) {                     /* 40 new calls: budget caps the writes */
            rb_pipelog_offer(&st, RB_PIPELOG_K_CAPS, 0u, 0u, 0, 0, 0, 0, 0, 0);
            if (rb_pipelog_note_due(&st)) { rb_pipelog_note_mark(&st); writes++; }
        }
        CK(before == 2u);
        CK(writes == RB_PIPELOG_NOTE_CAP - before);      /* P9: exactly the budget left, no more */
        CK(st.notes == RB_PIPELOG_NOTE_CAP);
        rb_pipelog_offer(&st, RB_PIPELOG_K_CAPS, 0u, 0u, 0, 0, 0, 0, 0, 0);
        CK(rb_pipelog_note_due(&st) == 0);               /* a new call after the cap: no note */
    }
    CK(rb_pipelog_note_due(0) == 0);

    /* ---- the note text ---- */
    rb_pipelog_init(&st, 1u, 1u, RB_PIPELOG_WHY_OK);
    rb_pipelog_offer(&st, RB_PIPELOG_K_INIT, 1u, 1u, 1, 1u, 1, 0x1000005d3ULL, 1, fbname);
    rb_pipelog_offer(&st, RB_PIPELOG_K_SETIDX, 1u, 0xe00002c5u, 0, 0, 0, 0, 0, 0);
    rb_pipelog_offer(&st, RB_PIPELOG_K_UCINIT, 0u, 1u, 0, 0, 0, 0, 0, 0);
    rb_pipelog_offer(&st, RB_PIPELOG_K_UCSTART, 0u, 1u, 0, 0, 0, 0, 0, 0);
    rb_pipelog_offer(&st, RB_PIPELOG_K_CAPS, 0u, 0xe00002c2u, 0, 0, 0, 0, 0, 0);
    rb_pipelog_offer(&st, RB_PIPELOG_K_INIT, 0u, 0u, 1, 0u, 0, 0, 0, 0);
    n = rb_pipelog_note(&st, note, RB_PIPELOG_NOTE_BYTES);
    CK(strcmp(note, "n=6 P1/1=1 S1=e00002c5 U-=1 T-=1 C-=e00002c2 P0/0=0") == 0);   /* P13 */
    CK(n == strlen(note));
    CK(rb_pipelog_note(0, note, sizeof(note)) == 0u);
    CK(rb_pipelog_note(&st, 0, 10) == 0u);

    /* empty state */
    rb_pipelog_init(&st, 1u, 0u, RB_PIPELOG_WHY_REFUSED);
    rb_pipelog_note(&st, note, sizeof(note));
    CK(strcmp(note, "n=0") == 0);

    /* zero return and zero index print as one digit */
    rb_pipelog_init(&st, 1u, 1u, RB_PIPELOG_WHY_OK);
    rb_pipelog_offer(&st, RB_PIPELOG_K_SETIDX, 0u, 0u, 0, 0, 0, 0, 0, 0);
    rb_pipelog_note(&st, note, sizeof(note));
    CK(strcmp(note, "n=1 S0=0") == 0);

    /* P11: a small buffer is never written past; a token that does not fit is omitted and counted */
    rb_pipelog_init(&st, 1u, 1u, RB_PIPELOG_WHY_OK);
    for (i = 0u; i < RB_PIPELOG_CAP; i++)
        rb_pipelog_offer(&st, RB_PIPELOG_K_SETIDX, 4000000000u + i, 0xe00002c5u, 0, 0, 0, 0, 0, 0);
    {
        char small[40];
        uint32_t sl;
        memset(small, 0x7e, sizeof(small));
        sl = rb_pipelog_note(&st, small, 30u);
        CK(sl < 30u);
        CK(small[sl] == 0);
        CK(small[30] == 0x7e);                           /* no write at or past byte 30 */
        CK(strstr(small, " +") != NULL);                 /* P12: the omitted count is shown */
    }
    rb_pipelog_note(&st, note, sizeof(note));
    CK(strstr(note, "S4000000000=e00002c5") != NULL);
    CK(strlen(note) < RB_PIPELOG_NOTE_BYTES);            /* 16 long tokens do not fit: omitted, counted */
    CK(strstr(note, " +") != NULL);
    CK(note[strlen(note)] == 0);

    /* ---- init resets every field ---- */
    rb_pipelog_init(&st, 0u, 0u, RB_PIPELOG_WHY_DISARMED);
    CK(st.total == 0u && st.kept == 0u && st.dropped == 0u && st.notes == 0u && st.noted == 0u);
    CK(st.armed == 0u && st.routed == 0u && st.why == RB_PIPELOG_WHY_DISARMED);

    if (fails == 0) printf("pipelog: all checks passed\n");
    return fails;
}
