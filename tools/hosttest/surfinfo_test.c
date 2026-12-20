/* 3bnd-es: the plane-update record (src/common/rb_surfinfo.h).
 *
 * Synthetic planes stand in for the copies the hook makes. Every guard has a case that only
 * passes when that guard is present (rule 48): the kernel-pointer bound, the MC-address test,
 * the ring's distinct rule, the four-path bound, the null plane, the copy flag.
 */
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "../../src/common/rb_surfinfo.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL surfinfo: %s\n", what); fails++; }
}

static void put(uint8_t *b, uint32_t off, uint64_t v, int n) {
    memcpy(b + off, &v, (size_t)n);
}

/* A plane as the presenter fills it (3bnd-er d): 0x60 base+offset, 0x68 pitch pair, 0x70 format. */
static void plane_make(uint8_t *raw, uint64_t addr) {
    memset(raw, 0, RB_SURFINFO_RAW_B);
    put(raw, RB_SURFINFO_OFF_SEC58, 1, 1);
    put(raw, RB_SURFINFO_OFF_SEC59, 0x5a, 1);
    put(raw, RB_SURFINFO_OFF_ADDR, addr, 8);
    put(raw, RB_SURFINFO_OFF_PITCH, 0x0000078000000000ULL | 0x780u, 8);
    put(raw, RB_SURFINFO_OFF_FMT, 7, 4);
}

static uint64_t K(uint64_t n) { return 0xffffff8000000000ULL + n * 0x1000ULL; }

/* P1: the bounds. Kernel pointers pass the pointer test; MC-looking values are page aligned,
 * nonzero, with a high dword of 1..0xff. */
static void case_bounds(void) {
    ck(rb_surfinfo_ptr_ok(0xffffff8000000000ULL) == 1, "kalloc base passes");
    ck(rb_surfinfo_ptr_ok(0xffffff7fffffffffULL) == 0, "just below kalloc is refused");
    ck(rb_surfinfo_ptr_ok(0) == 0, "null is refused");
    ck(rb_surfinfo_mc_like(0x000000f411d25000ULL) == 1, "0xf4_11d25000 (the 3bnd-dl panel MC address) is MC-like");
    ck(rb_surfinfo_mc_like(0x00000001708b0000ULL) == 1, "hi 1 page aligned is MC-like");
    ck(rb_surfinfo_mc_like(0x00000001708b0100ULL) == 0, "not page aligned is refused");
    ck(rb_surfinfo_mc_like(0x0000000000001000ULL) == 0, "hi 0 is refused");
    ck(rb_surfinfo_mc_like(0x0000010000001000ULL) == 0, "hi 0x100 is refused (above 0xff)");
}

/* P2: layout. Whole dwords, no padding, the blob is header then four slots. */
static void case_layout(void) {
    rb_surfinfo_state_t st;
    ck(sizeof(rb_surfinfo_slot_t) % 4u == 0u, "slot is whole dwords");
    ck(sizeof(rb_surfinfo_state_t) % 4u == 0u, "blob is whole dwords");
    ck(offsetof(rb_surfinfo_state_t, slot) + sizeof(rb_surfinfo_slot_t) * RB_SURFINFO_PATHS ==
       sizeof(rb_surfinfo_state_t), "state is header then four slots");
    ck(offsetof(rb_surfinfo_slot_t, raw) + RB_SURFINFO_RAW_B == sizeof(rb_surfinfo_slot_t),
       "raw ends the slot (no padding)");
    ck(sizeof(rb_surfinfo_state_t) <= 4096u, "blob fits the publish budget");
    rb_surfinfo_init(&st, 1u);
    ck(st.magic == RB_SURFINFO_MAGIC && st.ver == RB_SURFINFO_VER && st.copy_ok == 1u,
       "init writes magic, version, copy flag");
    ck(st.slot[0].valid == 0u && st.npath == 0u, "init leaves slots and paths empty");
}

/* P3: the ring. Distinct values, most recent first, a repeat moves to the front. */
static void case_ring(void) {
    rb_surfinfo_slot_t s;
    const uint64_t A = 0x0000000100010000ULL, B = 0x0000000100020000ULL,
                   C = 0x0000000100030000ULL, D = 0x0000000100040000ULL,
                   E = 0x0000000100050000ULL;
    memset(&s, 0, sizeof(s));
    ck(rb_surfinfo_ring_note(&s, A, 0x10) == 1, "A enters");
    ck(rb_surfinfo_ring_note(&s, B, 0x20) == 1, "B enters");
    ck(rb_surfinfo_ring_note(&s, A, 0x30) == 0, "A again is not a change");
    ck(rb_surfinfo_get64(s.ring_val[0]) == A && s.ring_off[0] == 0x30u, "A moved to front with its new offset");
    ck(rb_surfinfo_get64(s.ring_val[1]) == B, "B is second after A moved");
    ck(rb_surfinfo_ring_note(&s, C, 0x40) == 1 && rb_surfinfo_ring_note(&s, D, 0x50) == 1 &&
       rb_surfinfo_ring_note(&s, E, 0x60) == 1, "C, D, E enter");
    ck(s.ring_n == RB_SURFINFO_RING, "ring holds four");
    ck(rb_surfinfo_get64(s.ring_val[0]) == E && rb_surfinfo_get64(s.ring_val[3]) == A,
       "E is first; A is last; B, the oldest distinct, fell out");
}

/* P4: paths. Four distinct pointers get slots 0..3 in first-seen order; a fifth is other;
 * a null path is other and numbers nothing. */
static void case_paths(void) {
    rb_surfinfo_state_t st;
    uint8_t raw[RB_SURFINFO_RAW_B];
    uint32_t i;
    rb_surfinfo_init(&st, 1u);
    plane_make(raw, 0x0000000108380000ULL);
    for (i = 0u; i < 4u; i++)
        (void)rb_surfinfo_note(&st, K(10u + i), K(100u + i), raw, RB_SURFINFO_OK_PLANE);
    ck(st.npath == 4u, "four distinct paths are numbered");
    ck(rb_surfinfo_get64(st.slot[0].path) == K(10u) && rb_surfinfo_get64(st.slot[3].path) == K(13u),
       "slot is first-seen order");
    (void)rb_surfinfo_note(&st, K(10u), K(100u), raw, RB_SURFINFO_OK_PLANE);
    ck(rb_surfinfo_get64(st.slot[0].calls) == 2u, "a known path goes to its own slot");
    (void)rb_surfinfo_note(&st, K(99u), K(100u), raw, RB_SURFINFO_OK_PLANE);
    ck(rb_surfinfo_get64(st.other) == 1u && st.npath == 4u, "a fifth path is other, not numbered");
    ck(rb_surfinfo_get64(st.slot[0].calls) == 2u, "other does not touch slot 0");
    (void)rb_surfinfo_note(&st, 0u, K(100u), raw, RB_SURFINFO_OK_PLANE);
    ck(rb_surfinfo_get64(st.other) == 2u && st.npath == 4u, "a null path is other");
    ck(rb_surfinfo_get64(st.seq) == 7u, "every call counts in seq, including other");
}

/* P5: one full call. The scan finds the MC-looking qwords with their offsets, addr60 is the
 * 0x60 qword, the raw bytes are kept, and the non-address dwords are not taken for addresses. */
static void case_note(void) {
    rb_surfinfo_state_t st;
    uint8_t raw[RB_SURFINFO_RAW_B];
    uint32_t want;
    const uint64_t X = 0x00000001708b0000ULL;
    rb_surfinfo_init(&st, 1u);
    plane_make(raw, X);
    put(raw, 0x20, 0x00000001aa000000ULL, 8);   /* a second address at 0x20 */
    put(raw, 0x30, 0xffffff8000123000ULL, 8);   /* a kernel pointer at 0x30: not MC-like */
    want = rb_surfinfo_note(&st, K(1u), K(200u), raw, RB_SURFINFO_OK_PLANE);
    ck((want & RB_SURFINFO_WANT_FIRST) != 0u, "first call of a slot asks for a publish");
    ck((want & RB_SURFINFO_WANT_RING) != 0u, "a new address in the ring asks for a publish");
    ck(st.slot[0].valid == 1u, "slot 0 is written");
    ck(rb_surfinfo_get64(st.slot[0].addr60) == X, "addr60 is the 0x60 qword");
    ck(rb_surfinfo_get64(st.slot[0].plane) == K(200u), "plane pointer is recorded");
    ck(st.slot[0].ring_n == 2u, "two MC-like qwords (0x00 and 0x20), the kernel pointer excluded");
    ck(rb_surfinfo_get64(st.slot[0].ring_val[0]) == X && st.slot[0].ring_off[0] == 0x60u,
       "the scan is ascending, so the most recent entry is 0x60");
    ck(rb_surfinfo_get64(st.slot[0].ring_val[1]) == 0x00000001aa000000ULL &&
       st.slot[0].ring_off[1] == 0x20u, "0x20 is second");
    ck(memcmp(st.slot[0].raw, raw, RB_SURFINFO_RAW_B) == 0, "the raw bytes are kept as copied");
    ck(rb_surfinfo_get64(st.slot[0].raw_at) == 1u, "raw_at is the call count of the capture");
}

/* P6: no copy. The call is counted and the raw is zero; no address is taken from stale bytes. */
static void case_nocopy(void) {
    rb_surfinfo_state_t st;
    uint8_t raw[RB_SURFINFO_RAW_B];
    uint32_t i, want, first = 0u, every = 0u;
    rb_surfinfo_init(&st, 0u);
    plane_make(raw, 0x00000001708b0000ULL);
    want = rb_surfinfo_note(&st, K(1u), K(200u), raw, 0u);
    ck((want & RB_SURFINFO_WANT_FIRST) != 0u, "a no-copy first call still asks for a publish");
    ck(st.slot[0].ring_n == 0u, "no copy, no ring entries");
    ck(rb_surfinfo_get64(st.slot[0].addr60) == 0u, "no copy, addr60 is zero");
    ck(rb_surfinfo_get64(st.slot[0].calls) == 1u, "no copy still counts the call");
    for (i = 0u; i < 2048u; i++) {
        want = rb_surfinfo_note(&st, K(1u), K(200u), raw, RB_SURFINFO_OK_PLANE);
        if (want & RB_SURFINFO_WANT_FIRST) first++;
        if (want & RB_SURFINFO_WANT_EVERY) every++;
    }
    ck(first == 0u, "only the slot's first call asks for FIRST");
    ck(every == 8u, "a periodic request every 256 calls (2048 calls gives 8)");
    ck(rb_surfinfo_get64(st.slot[0].calls) == 2049u, "per-slot calls");
}

int surfinfo_tests(void) {
    int before = fails;
    case_bounds();
    case_layout();
    case_ring();
    case_paths();
    case_note();
    case_nocopy();
    printf("surfinfo: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef RB_SURFINFO_STANDALONE
int main(void) {
    int n = surfinfo_tests();
    return n ? 1 : 0;
}
#endif
