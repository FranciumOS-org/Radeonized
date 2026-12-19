/* rb_flipraw.h - 3bnd-cb: a READ-ONLY record of Apple's display pipe flip, the
 * AMDRadeonX6000_AMDHWDisplay::getDisplayPipeTransactionFlip call that -rbgpuflipprobe
 * observes (src/plugin/kern_start.cpp, hooked_pipe_flip_2pe). Pure logic, shared by the
 * plugin and hosttest (tools/hosttest/flipraw_test.c).
 *
 * The hook copies the bytes it needs out of the call's objects with the kernel's
 * non-faulting copy (_ml_nofault_copy) and hands them here. Nothing in this file
 * touches memory it was not given, writes a register, allocates, or locks. The plugin
 * publishes the state blob "RBFlipRaw" from the refresh thread.
 *
 * ARGUMENTS (SysV: rdi=self, esi=a, rdx=res0, rcx=res1, r8=interval, r9=out; stack:
 * 0x10=b, 0x18=rot, 0x20=flip2). Proven from the disassembly of 0xbe0f706..0xbe0fc18
 * (build/re/flip_2pe_fn.txt, journal 3bnd-cb):
 *   a      -> self->vtable[0x190](a) must be nonzero or nothing is written (ret 0).
 *   res0   -> must have byte 0x1b8 bit 0x20 and byte 0xd8 nonzero for the flip to run.
 *   ret=1  -> only with b, and only when byte res0+0x1b4 is 0x0f, 0x12, 0x2b or 0x30..0x34;
 *             out+0x0 is then 6, 8, 9 or 7 respectively (the mapping is in the code).
 *   out    -> the caller's struct; the function writes out+0x0..0x70 and an entry list at
 *             out+0x10 (8-byte entries, count at out+0x8). Read after the call.
 *
 * PROVEN OUTPUT FIELDS (fast path, self+0x518 bit 0 set, b set, res0+0x1a0 non-null):
 *   out+0x28 / out+0x2c  float(res0 word 0xb0) / float(res0 word 0xb2)  (width, height)
 *   out+0x58  = base + qword(desc+0x80), desc = res0+0x1a0, base = vtable158(obj) with
 *               obj = res0+0x88 or res0+0x80 if that is null (the GPU address candidate)
 *   out+0x60  = qword(desc+0x10)
 *   out+0x68  = dword(desc+0x00);  out+0x6d = byte(desc+0x34);  out+0x6c = 1
 *   out+0x5   = byte from self vtable[0x258]; out+0x4 = byte from the callee's local
 * PROVEN HELPER (applied to res0 and res1, the 0xbe0fbba function):
 *   addr(obj) = vtable158(obj->0x88) + off, off = qword(obj+0xf8) if byte(obj+0x14) is 0
 *   or 0x80, dword(obj+0xfc) if it is 0x82, else 0. res0's addr is passed on to self's
 *   vtable[0x230] as the 4th argument. The base is NOT readable here: the decoder takes
 *   base = out+0x58 - qword(desc+0x80) when the fast path wrote out+0x58.
 * GUESSED / NOT PROVEN: pitch and size (res0 qword 0xb8, or 0xc0 when that is zero, divided
 * by byte 0xd8), the meaning of byte 0x1b4 (called "class" here), the DCC/meta address
 * (perhaps the out entry list), the embedded struct at res0+0x1dc (passed to vtable[0x230]),
 * and what a and self are. The raw dwords below exist so those can be decoded later.
 *
 * Limits (rule 14): the copies are as found after the call, not during it. Each slot is
 * one index a (0..7); a >= 8 counts in `other` only. Publishing is requested on the first
 * call of a slot, when the last-4 ring of out+0x58 values changes, and every 1024 calls.
 */
#ifndef RB_FLIPRAW_H
#define RB_FLIPRAW_H

#include <stdint.h>
#include <string.h>

#define RB_FLIPRAW_MAGIC     0x52424650u   /* 'RBFP' as read from the blob's first dword */
#define RB_FLIPRAW_VER       1u
#define RB_FLIPRAW_SLOTS     8u            /* slot = a, for a < 8 */
#define RB_FLIPRAW_RING      4u            /* last 4 distinct out+0x58 values */
#define RB_FLIPRAW_EVERY     1024u         /* publish request period per slot */

#define RB_FLIPRAW_OUT_B     0x80u         /* bytes read from the out struct (its writes reach 0x230) */
#define RB_FLIPRAW_RES0_B    0x200u        /* bytes read from res0 (its proven reads reach 0x1b9 and 0x100) */
#define RB_FLIPRAW_RES1_B    0x100u        /* bytes read from res1 (the helper reads up to 0x100) */
#define RB_FLIPRAW_DESC_B    0x90u         /* bytes read from the surface descriptor res0+0x1a0 */

#define RB_FLIPRAW_OUT_DW    (RB_FLIPRAW_OUT_B / 4u)
#define RB_FLIPRAW_RES0_DW   (RB_FLIPRAW_RES0_B / 4u)
#define RB_FLIPRAW_RES1_DW   (RB_FLIPRAW_RES1_B / 4u)
#define RB_FLIPRAW_DESC_DW   (RB_FLIPRAW_DESC_B / 4u)

/* Which copies the hook managed (rb_flipraw_in_t.ok). */
#define RB_FLIPRAW_OK_OUT    0x01u
#define RB_FLIPRAW_OK_RES0   0x02u
#define RB_FLIPRAW_OK_RES1   0x04u
#define RB_FLIPRAW_OK_DESC   0x08u
#define RB_FLIPRAW_OK_SELF   0x10u

/* rb_flipraw_note() return bits: why the hook should request a publish. */
#define RB_FLIPRAW_WANT_FIRST  0x1u
#define RB_FLIPRAW_WANT_RING   0x2u
#define RB_FLIPRAW_WANT_EVERY  0x4u

/* One slot. Every field is a uint32 so the blob has no padding and a decoder can read
 * it with struct.unpack("<N I"). 64-bit values are lo, hi pairs. */
typedef struct {
    uint32_t valid;              /* 1 once a call with this a was seen */
    uint32_t a;
    uint32_t calls[2];
    uint32_t self[2];
    uint32_t res0[2];
    uint32_t res1[2];
    uint32_t out[2];
    uint32_t ret;
    uint32_t path518;            /* self+0x518 dword: bit 0 selects the fast path */
    uint32_t out0;               /* out+0x0 (type 6/7/8/9 when ret is 1) */
    uint32_t out4;               /* out+0x4 byte */
    uint32_t out5;               /* out+0x5 byte */
    uint32_t out6c;              /* out+0x6c byte */
    uint32_t out6d;              /* out+0x6d byte */
    uint32_t outcnt;             /* out+0x8: entry count */
    uint32_t outw;               /* out+0x28 float bits (width) */
    uint32_t outh;               /* out+0x2c float bits (height) */
    uint32_t out58[2];           /* out+0x58 qword: the address candidate */
    uint32_t out60[2];           /* out+0x60 qword */
    uint32_t out68;              /* out+0x68 dword */
    uint32_t r0_1a0[2];          /* res0+0x1a0: surface descriptor pointer */
    uint32_t r0_1b4;             /* res0+0x1b4 byte: the class that sets out+0x0 */
    uint32_t r0_d8;              /* res0+0xd8 byte: divisor */
    uint32_t r0_1b8;             /* res0+0x1b8 byte: flags (bit 0x20 gates the flip) */
    uint32_t r0_wh;              /* res0+0xb0 word | res0+0xb2 word << 16 */
    uint32_t r0_b8[2];           /* res0+0xb8 qword */
    uint32_t r0_c0[2];           /* res0+0xc0 qword */
    uint32_t r0_80[2];           /* res0+0x80 pointer */
    uint32_t r0_88[2];           /* res0+0x88 pointer (the base provider) */
    uint32_t r0_14;              /* res0+0x14 byte: offset mode */
    uint32_t r0_f8[2];           /* res0+0xf8 qword: offset when mode is 0 or 0x80 */
    uint32_t r0_fc;              /* res0+0xfc dword: offset when mode is 0x82 */
    uint32_t r1_14;              /* res1+0x14 byte */
    uint32_t r1_f8[2];           /* res1+0xf8 qword */
    uint32_t r1_fc;              /* res1+0xfc dword */
    uint32_t r1_88[2];           /* res1+0x88 pointer */
    uint32_t d_10[2];            /* descriptor+0x10 qword */
    uint32_t d_34;               /* descriptor+0x34 byte */
    uint32_t d_80[2];            /* descriptor+0x80 qword */
    uint32_t ring_n;             /* filled entries of ring, at most RB_FLIPRAW_RING */
    uint32_t ring[RB_FLIPRAW_RING][2];
    uint32_t raw_at[2];          /* calls value at the last raw capture */
    uint32_t raw_ok;             /* RB_FLIPRAW_OK_* of the last raw capture */
    uint32_t out_raw[RB_FLIPRAW_OUT_DW];
    uint32_t res0_raw[RB_FLIPRAW_RES0_DW];
    uint32_t res1_raw[RB_FLIPRAW_RES1_DW];
    uint32_t desc_raw[RB_FLIPRAW_DESC_DW];
} rb_flipraw_slot_t;

typedef struct {
    uint32_t magic;              /* RB_FLIPRAW_MAGIC */
    uint32_t ver;                /* RB_FLIPRAW_VER */
    uint32_t seq[2];             /* every call */
    uint32_t other[2];           /* calls with a >= RB_FLIPRAW_SLOTS */
    uint32_t bad_ptr;            /* a pointer refused by the kalloc bounds check */
    uint32_t nocopy;             /* a non-faulting copy came back short */
    uint32_t copy_ok;            /* 1 when the copy symbol resolved at arm time */
    uint32_t pad;
    rb_flipraw_slot_t slot[RB_FLIPRAW_SLOTS];
} rb_flipraw_state_t;

#define RB_FLIPRAW_SLOT_DW   ((uint32_t)(sizeof(rb_flipraw_slot_t) / 4u))
#define RB_FLIPRAW_BLOB_DW   ((uint32_t)(sizeof(rb_flipraw_state_t) / 4u))

/* The copied bytes and the pointers they came from. Pointer values of 0 mean "no
 * object"; the ok bits say which copies were made. */
typedef struct {
    uint64_t self, res0, res1, out, desc;   /* desc = res0+0x1a0 as read */
    uint32_t self518;
    uint32_t ok;
    const uint8_t *out_b;                    /* RB_FLIPRAW_OUT_B bytes */
    const uint8_t *res0_b;                   /* RB_FLIPRAW_RES0_B bytes */
    const uint8_t *res1_b;                   /* RB_FLIPRAW_RES1_B bytes */
    const uint8_t *desc_b;                   /* RB_FLIPRAW_DESC_B bytes */
} rb_flipraw_in_t;

/* Kernel heap / zone pointers only (rule 19; the same test as kern_start.cpp). */
static inline int rb_flipraw_ptr_ok(uint64_t p) {
    return p >= 0xffffff8000000000ULL;
}

static inline void rb_flipraw_set64(uint32_t *lohi, uint64_t v) {
    lohi[0] = (uint32_t)(v & 0xffffffffu);
    lohi[1] = (uint32_t)(v >> 32);
}

static inline uint64_t rb_flipraw_get64(const uint32_t *lohi) {
    return ((uint64_t)lohi[1] << 32) | (uint64_t)lohi[0];
}

static inline void rb_flipraw_inc64(uint32_t *lohi) {
    uint64_t v = rb_flipraw_get64(lohi) + 1u;
    rb_flipraw_set64(lohi, v);
}

/* a -> slot index, RB_FLIPRAW_SLOTS for "other". */
static inline uint32_t rb_flipraw_slot_index(uint32_t a) {
    return a < RB_FLIPRAW_SLOTS ? a : RB_FLIPRAW_SLOTS;
}

/* Little-endian reads from a copy of known size; 0 outside it. */
static inline uint32_t rb_flipraw_rd8(const uint8_t *b, uint32_t len, uint32_t off) {
    return (b && off < len) ? b[off] : 0u;
}
static inline uint32_t rb_flipraw_rd16(const uint8_t *b, uint32_t len, uint32_t off) {
    uint16_t v = 0;
    if (!b || off + 2u > len) return 0u;
    memcpy(&v, b + off, 2);
    return v;
}
static inline uint32_t rb_flipraw_rd32(const uint8_t *b, uint32_t len, uint32_t off) {
    uint32_t v = 0;
    if (!b || off + 4u > len) return 0u;
    memcpy(&v, b + off, 4);
    return v;
}
static inline uint64_t rb_flipraw_rd64(const uint8_t *b, uint32_t len, uint32_t off) {
    uint64_t v = 0;
    if (!b || off + 8u > len) return 0u;
    memcpy(&v, b + off, 8);
    return v;
}

/* Last-4 ring of distinct values, most recent first. A value already in the ring is not
 * moved. Returns 1 when the ring changed. */
static inline int rb_flipraw_ring_note(rb_flipraw_slot_t *s, uint64_t v) {
    uint32_t i, n = s->ring_n;
    if (n > RB_FLIPRAW_RING) n = RB_FLIPRAW_RING;
    for (i = 0u; i < n; i++)
        if (rb_flipraw_get64(s->ring[i]) == v)
            return 0;
    for (i = RB_FLIPRAW_RING - 1u; i > 0u; i--) {
        s->ring[i][0] = s->ring[i - 1u][0];
        s->ring[i][1] = s->ring[i - 1u][1];
    }
    rb_flipraw_set64(s->ring[0], v);
    if (n < RB_FLIPRAW_RING) n++;
    s->ring_n = n;
    return 1;
}

/* Record one call. Returns RB_FLIPRAW_WANT_* bits (0 = nothing to publish). Pure: the
 * only writes are into st. `ret` is the call's int result. */
static inline uint32_t rb_flipraw_note(rb_flipraw_state_t *st, uint32_t a, int ret,
                                       const rb_flipraw_in_t *in) {
    rb_flipraw_slot_t *s;
    uint32_t si = rb_flipraw_slot_index(a);
    uint32_t want = 0u;
    int ring_changed = 0;
    uint64_t calls;

    rb_flipraw_inc64(st->seq);
    if (si >= RB_FLIPRAW_SLOTS) {
        rb_flipraw_inc64(st->other);
        return 0u;
    }
    s = &st->slot[si];
    rb_flipraw_inc64(s->calls);
    calls = rb_flipraw_get64(s->calls);
    s->valid = 1u;
    s->a = a;
    rb_flipraw_set64(s->self, in->self);
    rb_flipraw_set64(s->res0, in->res0);
    rb_flipraw_set64(s->res1, in->res1);
    rb_flipraw_set64(s->out, in->out);
    s->ret = ret ? 1u : 0u;
    s->path518 = (in->ok & RB_FLIPRAW_OK_SELF) ? in->self518 : 0u;

    if (in->ok & RB_FLIPRAW_OK_OUT) {
        const uint8_t *o = in->out_b;
        const uint32_t L = RB_FLIPRAW_OUT_B;
        s->out0 = rb_flipraw_rd32(o, L, 0x00u);
        s->out4 = rb_flipraw_rd8(o, L, 0x04u);
        s->out5 = rb_flipraw_rd8(o, L, 0x05u);
        s->out6c = rb_flipraw_rd8(o, L, 0x6cu);
        s->out6d = rb_flipraw_rd8(o, L, 0x6du);
        s->outcnt = rb_flipraw_rd32(o, L, 0x08u);
        s->outw = rb_flipraw_rd32(o, L, 0x28u);
        s->outh = rb_flipraw_rd32(o, L, 0x2cu);
        rb_flipraw_set64(s->out58, rb_flipraw_rd64(o, L, 0x58u));
        rb_flipraw_set64(s->out60, rb_flipraw_rd64(o, L, 0x60u));
        s->out68 = rb_flipraw_rd32(o, L, 0x68u);
    }
    if (in->ok & RB_FLIPRAW_OK_RES0) {
        const uint8_t *r = in->res0_b;
        const uint32_t L = RB_FLIPRAW_RES0_B;
        rb_flipraw_set64(s->r0_1a0, rb_flipraw_rd64(r, L, 0x1a0u));
        s->r0_1b4 = rb_flipraw_rd8(r, L, 0x1b4u);
        s->r0_d8 = rb_flipraw_rd8(r, L, 0xd8u);
        s->r0_1b8 = rb_flipraw_rd8(r, L, 0x1b8u);
        s->r0_wh = rb_flipraw_rd16(r, L, 0xb0u) | (rb_flipraw_rd16(r, L, 0xb2u) << 16);
        rb_flipraw_set64(s->r0_b8, rb_flipraw_rd64(r, L, 0xb8u));
        rb_flipraw_set64(s->r0_c0, rb_flipraw_rd64(r, L, 0xc0u));
        rb_flipraw_set64(s->r0_80, rb_flipraw_rd64(r, L, 0x80u));
        rb_flipraw_set64(s->r0_88, rb_flipraw_rd64(r, L, 0x88u));
        s->r0_14 = rb_flipraw_rd8(r, L, 0x14u);
        rb_flipraw_set64(s->r0_f8, rb_flipraw_rd64(r, L, 0xf8u));
        s->r0_fc = rb_flipraw_rd32(r, L, 0xfcu);
    }
    if (in->ok & RB_FLIPRAW_OK_RES1) {
        const uint8_t *r = in->res1_b;
        const uint32_t L = RB_FLIPRAW_RES1_B;
        s->r1_14 = rb_flipraw_rd8(r, L, 0x14u);
        rb_flipraw_set64(s->r1_f8, rb_flipraw_rd64(r, L, 0xf8u));
        s->r1_fc = rb_flipraw_rd32(r, L, 0xfcu);
        rb_flipraw_set64(s->r1_88, rb_flipraw_rd64(r, L, 0x88u));
    }
    if (in->ok & RB_FLIPRAW_OK_DESC) {
        const uint8_t *d = in->desc_b;
        const uint32_t L = RB_FLIPRAW_DESC_B;
        rb_flipraw_set64(s->d_10, rb_flipraw_rd64(d, L, 0x10u));
        s->d_34 = rb_flipraw_rd8(d, L, 0x34u);
        rb_flipraw_set64(s->d_80, rb_flipraw_rd64(d, L, 0x80u));
    }

    /* Ring gate (guessed, see header): ret 1 on the fast path with a descriptor. */
    if (ret == 1 && (s->path518 & 1u) && in->desc != 0u && (in->ok & RB_FLIPRAW_OK_DESC)) {
        const uint64_t v = rb_flipraw_get64(s->out58);
        if (v != 0u)
            ring_changed = rb_flipraw_ring_note(s, v);
    }

    if (calls == 1u)
        want |= RB_FLIPRAW_WANT_FIRST;
    if (ring_changed)
        want |= RB_FLIPRAW_WANT_RING;
    if ((calls & (RB_FLIPRAW_EVERY - 1u)) == 0u)
        want |= RB_FLIPRAW_WANT_EVERY;

    if (want) {
        /* Raw dwords: the copies as they were read, zero where not read. */
        rb_flipraw_set64(s->raw_at, calls);
        s->raw_ok = in->ok;
        if (in->ok & RB_FLIPRAW_OK_OUT)
            memcpy(s->out_raw, in->out_b, RB_FLIPRAW_OUT_B);
        else
            memset(s->out_raw, 0, sizeof(s->out_raw));
        if (in->ok & RB_FLIPRAW_OK_RES0)
            memcpy(s->res0_raw, in->res0_b, RB_FLIPRAW_RES0_B);
        else
            memset(s->res0_raw, 0, sizeof(s->res0_raw));
        if (in->ok & RB_FLIPRAW_OK_RES1)
            memcpy(s->res1_raw, in->res1_b, RB_FLIPRAW_RES1_B);
        else
            memset(s->res1_raw, 0, sizeof(s->res1_raw));
        if (in->ok & RB_FLIPRAW_OK_DESC)
            memcpy(s->desc_raw, in->desc_b, RB_FLIPRAW_DESC_B);
        else
            memset(s->desc_raw, 0, sizeof(s->desc_raw));
    }
    return want;
}

/* Fresh state: magic, version, everything else zero. */
static inline void rb_flipraw_init(rb_flipraw_state_t *st, uint32_t copy_ok) {
    memset(st, 0, sizeof(*st));
    st->magic = RB_FLIPRAW_MAGIC;
    st->ver = RB_FLIPRAW_VER;
    st->copy_ok = copy_ok ? 1u : 0u;
}

#endif /* RB_FLIPRAW_H */
