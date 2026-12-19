/* 3bnd-cb: the flip record (src/common/rb_flipraw.h).
 *
 * Synthetic buffers stand in for the copies the hook makes. Every guard has a case that
 * only passes when that guard is present (rule 48): the ring gate, the fast-path bit,
 * the slot bound, the pointer bound, and the copy flags.
 */
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "../../src/common/rb_flipraw.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL flipraw: %s\n", what); fails++; }
}

static uint32_t f32bits(float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

/* Build the four copies the way the hook would read them, with the values under test. */
typedef struct {
    uint8_t out[RB_FLIPRAW_OUT_B];
    uint8_t res0[RB_FLIPRAW_RES0_B];
    uint8_t res1[RB_FLIPRAW_RES1_B];
    uint8_t desc[RB_FLIPRAW_DESC_B];
    uint64_t desc_ptr;
    rb_flipraw_in_t in;
} fixture_t;

static void put(uint8_t *b, uint32_t off, uint64_t v, int n) {
    memcpy(b + off, &v, (size_t)n);
}

static void fixture_make(fixture_t *f, uint64_t out58) {
    memset(f, 0, sizeof(*f));
    f->desc_ptr = 0xffffff8000abc000ULL;
    put(f->out, 0x00, 9, 4);                          /* out+0x0 type 9 */
    put(f->out, 0x08, 3, 4);                          /* out+0x8 count */
    put(f->out, 0x28, f32bits(1920.0f), 4);           /* out+0x28 width float */
    put(f->out, 0x2c, f32bits(1080.0f), 4);           /* out+0x2c height float */
    put(f->out, 0x58, out58, 8);                      /* out+0x58 address candidate */
    put(f->out, 0x60, 0x1234u, 8);                    /* out+0x60 */
    put(f->out, 0x68, 7, 4);                          /* out+0x68 */
    put(f->out, 0x6c, 1, 1);
    put(f->out, 0x6d, 0x5a, 1);
    put(f->res0, 0x1a0, f->desc_ptr, 8);              /* descriptor pointer */
    put(f->res0, 0x1b4, 0x2b, 1);                     /* class: maps to out+0x0 = 9 */
    put(f->res0, 0xd8, 2, 1);
    put(f->res0, 0x1b8, 0x20, 1);
    put(f->res0, 0xb0, 1920, 2);
    put(f->res0, 0xb2, 1080, 2);
    put(f->res0, 0xf8, 0x1000u, 8);
    put(f->res0, 0xb8, 0x800000u, 8);
    put(f->res0, 0x88, 0xffffff8000777000ULL, 8);
    put(f->res1, 0x14, 0x82, 1);
    put(f->res1, 0xfc, 0x44, 4);
    put(f->desc, 0x10, 0xf4000000ULL, 8);
    put(f->desc, 0x34, 3, 1);
    put(f->desc, 0x80, 0x1000u, 8);
    f->in.self = 0xffffff8000111000ULL;
    f->in.res0 = 0xffffff8000222000ULL;
    f->in.res1 = 0xffffff8000333000ULL;
    f->in.out = 0xffffff8000444000ULL;
    f->in.desc = f->desc_ptr;
    f->in.self518 = 1u;
    f->in.ok = RB_FLIPRAW_OK_OUT | RB_FLIPRAW_OK_RES0 | RB_FLIPRAW_OK_RES1 |
               RB_FLIPRAW_OK_DESC | RB_FLIPRAW_OK_SELF;
    f->in.out_b = f->out;
    f->in.res0_b = f->res0;
    f->in.res1_b = f->res1;
    f->in.desc_b = f->desc;
}

/* P1: the slot index and the pointer bound. */
static void case_index_ptr(void) {
    ck(rb_flipraw_slot_index(0u) == 0u, "slot 0 is a = 0");
    ck(rb_flipraw_slot_index(7u) == 7u, "slot 7 is a = 7");
    ck(rb_flipraw_slot_index(8u) == RB_FLIPRAW_SLOTS, "a = 8 goes to other");
    ck(rb_flipraw_slot_index(0xffffffffu) == RB_FLIPRAW_SLOTS, "a = 0xffffffff goes to other");
    ck(rb_flipraw_ptr_ok(0xffffff8000000000ULL) == 1, "kalloc base passes the bound");
    ck(rb_flipraw_ptr_ok(0xffffff7fffffffffULL) == 0, "just below kalloc is refused");
    ck(rb_flipraw_ptr_ok(0) == 0, "null is refused");
    ck(rb_flipraw_ptr_ok(0x1000u) == 0, "a user-range pointer is refused");
}

/* P2: layout. The blob has no padding, and the raw arrays end the slot. */
static void case_layout(void) {
    rb_flipraw_slot_t s;
    rb_flipraw_state_t st;
    ck(sizeof(rb_flipraw_slot_t) % 4u == 0u, "slot is whole dwords");
    ck(sizeof(rb_flipraw_state_t) % 4u == 0u, "blob is whole dwords");
    ck(offsetof(rb_flipraw_slot_t, desc_raw) + RB_FLIPRAW_DESC_B == sizeof(rb_flipraw_slot_t),
       "descriptor raw ends the slot (no padding)");
    ck(offsetof(rb_flipraw_slot_t, out_raw) + RB_FLIPRAW_OUT_B == offsetof(rb_flipraw_slot_t, res0_raw),
       "out raw is followed by res0 raw");
    ck(offsetof(rb_flipraw_slot_t, res0_raw) + RB_FLIPRAW_RES0_B == offsetof(rb_flipraw_slot_t, res1_raw),
       "res0 raw is followed by res1 raw");
    ck(offsetof(rb_flipraw_slot_t, res1_raw) + RB_FLIPRAW_RES1_B == offsetof(rb_flipraw_slot_t, desc_raw),
       "res1 raw is followed by descriptor raw");
    ck(sizeof(rb_flipraw_state_t) <= 16384u, "blob fits the 16 KB publish budget");
    ck(offsetof(rb_flipraw_state_t, slot) + sizeof(s) * RB_FLIPRAW_SLOTS == sizeof(st),
       "state is header then eight slots");
    rb_flipraw_init(&st, 1u);
    ck(st.magic == RB_FLIPRAW_MAGIC && st.ver == RB_FLIPRAW_VER && st.copy_ok == 1u,
       "init writes magic, version and copy flag");
    ck(st.slot[0].calls[0] == 0u && st.slot[0].valid == 0u, "init leaves slots zero");
}

/* P3: the last-4 ring of distinct values. */
static void case_ring(void) {
    rb_flipraw_slot_t s;
    const uint64_t A = 0xffffff8000000010ULL, B = 0xffffff8000000020ULL,
                   C = 0xffffff8000000030ULL, D = 0xffffff8000000040ULL,
                   E = 0xffffff8000000050ULL;
    memset(&s, 0, sizeof(s));
    ck(rb_flipraw_ring_note(&s, A) == 1, "A is new");
    ck(rb_flipraw_ring_note(&s, B) == 1, "B is new");
    ck(rb_flipraw_ring_note(&s, A) == 0, "A again is not new");
    ck(rb_flipraw_ring_note(&s, C) == 1, "C is new");
    ck(rb_flipraw_ring_note(&s, D) == 1, "D is new");
    ck(rb_flipraw_ring_note(&s, E) == 1, "E is new");
    ck(s.ring_n == RB_FLIPRAW_RING, "ring holds four");
    ck(rb_flipraw_get64(s.ring[0]) == E && rb_flipraw_get64(s.ring[1]) == D &&
       rb_flipraw_get64(s.ring[2]) == C && rb_flipraw_get64(s.ring[3]) == B,
       "ring is the last four distinct, most recent first (A fell out)");
    memset(&s, 0, sizeof(s));
    ck(rb_flipraw_ring_note(&s, A) == 1 && rb_flipraw_ring_note(&s, A) == 0 &&
       rb_flipraw_ring_note(&s, A) == 0, "repeats do not fill the ring");
    ck(s.ring_n == 1u, "one distinct value gives ring_n 1");
}

/* P4: a full call with every copy present. */
static void case_note(void) {
    rb_flipraw_state_t st;
    fixture_t f;
    uint32_t want;
    const uint64_t X = 0xffffff8012345000ULL;

    rb_flipraw_init(&st, 1u);
    fixture_make(&f, X);
    want = rb_flipraw_note(&st, 1u, 1, &f.in);
    ck((want & RB_FLIPRAW_WANT_FIRST) != 0u, "first call of a slot asks for a publish");
    ck((want & RB_FLIPRAW_WANT_RING) != 0u, "a new out+0x58 in the ring asks for a publish");
    ck(st.slot[1].valid == 1u && st.slot[1].a == 1u, "slot 1 is the one written");
    ck(st.slot[1].out0 == 9u, "out+0x0 read from the copy");
    ck(st.slot[1].outcnt == 3u, "out+0x8 count read");
    ck(st.slot[1].outw == f32bits(1920.0f) && st.slot[1].outh == f32bits(1080.0f),
       "width and height floats read from out+0x28 and +0x2c");
    ck(rb_flipraw_get64(st.slot[1].out58) == X, "out+0x58 read as a qword");
    ck(rb_flipraw_get64(st.slot[1].out60) == 0x1234u, "out+0x60 read as a qword");
    ck(st.slot[1].out68 == 7u && st.slot[1].out6c == 1u && st.slot[1].out6d == 0x5au,
       "out+0x68, +0x6c and +0x6d read");
    ck(rb_flipraw_get64(st.slot[1].r0_1a0) == f.desc_ptr, "res0+0x1a0 descriptor pointer read");
    ck(st.slot[1].r0_1b4 == 0x2bu && st.slot[1].r0_d8 == 2u && st.slot[1].r0_1b8 == 0x20u,
       "res0 class, divisor and flags bytes read");
    ck(st.slot[1].r0_wh == (1920u | (1080u << 16)), "res0 width and height words packed");
    ck(rb_flipraw_get64(st.slot[1].r0_b8) == 0x800000u, "res0+0xb8 qword read");
    ck(rb_flipraw_get64(st.slot[1].r0_88) == 0xffffff8000777000ULL, "res0+0x88 pointer read");
    ck(rb_flipraw_get64(st.slot[1].r0_f8) == 0x1000u, "res0+0xf8 qword read");
    ck(st.slot[1].r1_14 == 0x82u && st.slot[1].r1_fc == 0x44u, "res1 mode byte and dword read");
    ck(rb_flipraw_get64(st.slot[1].d_10) == 0xf4000000ULL && st.slot[1].d_34 == 3u &&
       rb_flipraw_get64(st.slot[1].d_80) == 0x1000u, "descriptor fields read");
    ck(st.slot[1].ring_n == 1u && rb_flipraw_get64(st.slot[1].ring[0]) == X,
       "ring gate passes on ret 1, fast path, descriptor: out+0x58 recorded");
    ck(st.slot[1].path518 == 1u, "self+0x518 recorded");
    ck(rb_flipraw_get64(st.slot[1].calls) == 1u, "calls counted");
    ck(memcmp(st.slot[1].res0_raw, f.res0, RB_FLIPRAW_RES0_B) == 0, "res0 raw dwords are the copy");
    ck(memcmp(st.slot[1].out_raw, f.out, RB_FLIPRAW_OUT_B) == 0, "out raw dwords are the copy");
    ck(memcmp(st.slot[1].res1_raw, f.res1, RB_FLIPRAW_RES1_B) == 0, "res1 raw dwords are the copy");
    ck(memcmp(st.slot[1].desc_raw, f.desc, RB_FLIPRAW_DESC_B) == 0, "descriptor raw dwords are the copy");
    ck(st.slot[1].raw_ok == f.in.ok && rb_flipraw_get64(st.slot[1].raw_at) == 1u,
       "raw capture records its ok bits and call count");
    ck(rb_flipraw_get64(st.seq) == 1u && rb_flipraw_get64(st.other) == 0u, "seq counted, other not");

    /* The same address again: no ring change, no first, no publish. */
    want = rb_flipraw_note(&st, 1u, 1, &f.in);
    ck(want == 0u, "a repeat with the same address asks for nothing");
    ck(st.slot[1].ring_n == 1u, "a repeat does not grow the ring");

    /* A new address: ring change, a publish request. */
    fixture_make(&f, X + 0x2000u);
    want = rb_flipraw_note(&st, 1u, 1, &f.in);
    ck((want & RB_FLIPRAW_WANT_RING) != 0u, "a new address asks for a publish");
    ck(st.slot[1].ring_n == 2u, "ring grows on a new address");

    /* Break-it cases for the gate (rule 48): ret 0, fast path off, no descriptor. */
    fixture_make(&f, X + 0x4000u);
    want = rb_flipraw_note(&st, 1u, 0, &f.in);
    ck(st.slot[1].ring_n == 2u, "ret 0 does not enter the ring (gate on ret)");
    ck((want & RB_FLIPRAW_WANT_RING) == 0u, "ret 0 asks for no ring publish");
    fixture_make(&f, X + 0x6000u);
    f.in.self518 = 0u;
    want = rb_flipraw_note(&st, 1u, 1, &f.in);
    ck(st.slot[1].ring_n == 2u, "fast path bit 0 clear does not enter the ring (gate on path)");
    ck(st.slot[1].path518 == 0u, "self+0x518 zero recorded as zero");
    fixture_make(&f, X + 0xa000u);
    f.in.ok &= (uint32_t)~RB_FLIPRAW_OK_SELF;
    (void)rb_flipraw_note(&st, 1u, 1, &f.in);
    ck(st.slot[1].path518 == 0u, "self not copied: path bit not taken from a stale value");
    ck(st.slot[1].ring_n == 2u, "self not copied: ring not entered");
    /* Copy flags, on a fresh state so the slot's first call captures raw. */
    rb_flipraw_init(&st, 1u);
    fixture_make(&f, X + 0x8000u);
    f.in.ok &= (uint32_t)~RB_FLIPRAW_OK_DESC;
    want = rb_flipraw_note(&st, 3u, 1, &f.in);
    ck(st.slot[3].ring_n == 0u, "no descriptor copy does not enter the ring (gate on copy)");
    ck(st.slot[3].d_34 == 0u, "no descriptor copy leaves descriptor fields zero");
    ck(st.slot[3].raw_ok == f.in.ok, "raw capture records the copies it had");
    {
        uint32_t i, nz = 0;
        for (i = 0u; i < RB_FLIPRAW_DESC_DW; i++) nz |= st.slot[3].desc_raw[i];
        ck(nz == 0u, "descriptor raw is zero when not copied");
    }
    ck(st.slot[3].out0 == 9u, "other copies are still read");

    rb_flipraw_init(&st, 1u);
    fixture_make(&f, X);
    f.in.ok &= (uint32_t)~RB_FLIPRAW_OK_RES0;
    (void)rb_flipraw_note(&st, 2u, 1, &f.in);
    ck(st.slot[2].r0_1b4 == 0u && st.slot[2].r0_wh == 0u, "no res0 copy leaves res0 fields zero");
    ck(st.slot[2].out0 == 9u, "other copies are still read");
}

/* P5: other slots, the every-1024 period, and the bound. */
static void case_period(void) {
    rb_flipraw_state_t st;
    fixture_t f;
    uint32_t i, every = 0u, first = 0u;

    rb_flipraw_init(&st, 1u);
    fixture_make(&f, 0xffffff8012340000ULL);
    for (i = 1u; i <= 2048u; i++) {
        const uint32_t w = rb_flipraw_note(&st, 5u, 1, &f.in);
        if (w & RB_FLIPRAW_WANT_EVERY) every++;
        if (w & RB_FLIPRAW_WANT_FIRST) first++;
    }
    ck(first == 1u, "exactly one first-call request");
    ck(every == 2u, "a periodic request every 1024 calls (2048 calls gives 2)");
    ck(rb_flipraw_get64(st.slot[5].calls) == 2048u, "per-slot calls");

    rb_flipraw_init(&st, 1u);
    for (i = 0u; i < 3u; i++)
        (void)rb_flipraw_note(&st, 9u, 1, &f.in);
    ck(rb_flipraw_get64(st.other) == 3u, "a >= 8 counts in other");
    ck(st.slot[0].valid == 0u && st.slot[7].valid == 0u, "a >= 8 writes no slot");
    ck(rb_flipraw_get64(st.seq) == 3u, "a >= 8 still counts in seq");
}

int flipraw_tests(void) {
    int before = fails;
    case_index_ptr();
    case_layout();
    case_ring();
    case_note();
    case_period();
    printf("flipraw: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef RB_FLIPRAW_STANDALONE
int main(void) {
    int n = flipraw_tests();
    return n ? 1 : 0;
}
#endif
