/* rb_vramdump.h - 3bnd-bz: -rbgpudalpoke, a read-only VRAM dump through MM_INDEX.
 *
 * Pure freestanding C shared by the kext (src/plugin/kern_start.cpp, RBVramRead
 * dial) and tools/rbvram.m, and tested by tools/hosttest/vramdump_test.c.
 *
 * WHY. The second monitor's desktop surface sits at VRAM 0x08380000 and its tiling
 * is not yet known (journal 3bnd-bx, 3bnd-by). The fastest way to derive it is to
 * read the surface bytes and compare them with a capture of the same display.
 *
 * ACCESS. rb_dmubwsub_vram_read (rb_dmubwsub.h): MM_INDEX / MM_INDEX_HI only, both
 * restored and read back. No VRAM write, no BAR0 map. The plugin takes
 * g_mmidx_lock around each 16-dword chunk, never across a whole request and never
 * across a publish.
 *
 * ARGUMENT. One 64-bit number, set as the RBVramRead property:
 *     bits  0..39   offset, VRAM byte offset
 *     bits 40..63   length, bytes
 * A 40-bit offset field means an offset above 4 GB reaches the policy and is
 * refused there, never truncated.
 *
 * POLICY. Order is the refusal order. Each refusal is a distinct code (rule 14).
 *   V1 not armed                         -> DISARMED   (-rbgpudalpoke, pipe live)
 *   V2 no MM_INDEX lock                  -> NOLOCK
 *   V3 offset not dword aligned          -> OFF_ALIGN
 *   V4 offset below the floor            -> OFF_LOW   (floor: RBVramFloor dial, default 16 MB)
 *   V5 length zero                       -> LEN_ZERO
 *   V6 length not a dword multiple       -> LEN_ALIGN
 *   V7 length above 64 KB                -> LEN_MAX
 *   V8 offset + length above 512 MB      -> RANGE
 *   P1 blob publish refused               -> PUB (a stale blob must never read as new)
 * An accepted request returns RB_VRAMDUMP_OK. A reader failure is reported as
 * RB_VRAMDUMP_RD_BASE + the rb_dmubwsub_vram_read code, so one number says both
 * whether the request was taken and what went wrong.
 */
#ifndef RB_VRAMDUMP_H
#define RB_VRAMDUMP_H

#include <stdint.h>

#define RB_VRAMDUMP_OFF_BITS    40u
#define RB_VRAMDUMP_OFF_MASK    ((1ull << RB_VRAMDUMP_OFF_BITS) - 1ull)
#define RB_VRAMDUMP_OFF_MIN     0x01000000ull     /* 16 MB, the default floor (V4)    */
#define RB_VRAMDUMP_FLOOR_LO    0x00400000ull     /* 4 MB, the lowest floor the dial can set */
#define RB_VRAMDUMP_VRAM_END    0x20000000ull     /* 512 MB UMA carve-out (CLAUDE.md) */
#define RB_VRAMDUMP_REQ_MAX     0x10000u          /* 64 KB per request (V7)           */
#define RB_VRAMDUMP_CHUNK_DW    16u               /* rb_dmubwsub_vram_read's ndw limit */

#define RB_VRAMDUMP_OK          0u
#define RB_VRAMDUMP_DISARMED    1u
#define RB_VRAMDUMP_NOLOCK      2u
#define RB_VRAMDUMP_OFF_ALIGN   3u
#define RB_VRAMDUMP_OFF_LOW     4u
#define RB_VRAMDUMP_LEN_ZERO    5u
#define RB_VRAMDUMP_LEN_ALIGN   6u
#define RB_VRAMDUMP_LEN_MAX     7u
#define RB_VRAMDUMP_RANGE       8u
#define RB_VRAMDUMP_PUB         9u   /* the RBVramBlob publish did not land     */
#define RB_VRAMDUMP_RD_BASE     16u   /* 16 + rb_dmubwsub_vram_read code (0 is never sent) */

/* 3bnd-et: the effective VRAM read floor for a RBVramFloor dial value (bytes).
 * Unset (0) or garbage (not dword aligned) is the default, 16 MB. Anything else is
 * clamped to [4 MB, 16 MB]: the dial can lower the floor to 4 MB and no further, and
 * can never raise it above the default. RAM only; the plugin does not keep it across
 * boots. */
static inline uint64_t rb_vramdump_floor(uint64_t dial)
{
    if (dial == 0ull || (dial & 3ull) != 0ull)
        return RB_VRAMDUMP_OFF_MIN;
    if (dial < RB_VRAMDUMP_FLOOR_LO)
        return RB_VRAMDUMP_FLOOR_LO;
    if (dial > RB_VRAMDUMP_OFF_MIN)
        return RB_VRAMDUMP_OFF_MIN;
    return dial;
}

static inline uint64_t rb_vramdump_pack(uint64_t off, uint32_t len)
{
    return (off & RB_VRAMDUMP_OFF_MASK) | ((uint64_t)len << RB_VRAMDUMP_OFF_BITS);
}

static inline void rb_vramdump_unpack(uint64_t arg, uint64_t *off, uint32_t *len)
{
    if (off) { *off = arg & RB_VRAMDUMP_OFF_MASK; }
    if (len) { *len = (uint32_t)(arg >> RB_VRAMDUMP_OFF_BITS); }
}

/* The decision. armed and have_lock are the plugin's state. floor is the RBVramFloor
 * dial value (0 = default); it is clamped by rb_vramdump_floor here as well, so no
 * caller can pass a floor below 4 MB. The unpacked fields are always written to
 * *off_o and *len_o when given, accepted or not. */
static inline uint32_t rb_vramdump_plan(uint64_t arg, int armed, int have_lock,
                                        uint64_t floor, uint64_t *off_o, uint32_t *len_o)
{
    uint64_t off = 0;
    uint32_t len = 0;

    rb_vramdump_unpack(arg, &off, &len);
    if (off_o) { *off_o = off; }
    if (len_o) { *len_o = len; }

    if (!armed)
        return RB_VRAMDUMP_DISARMED;
    if (!have_lock)
        return RB_VRAMDUMP_NOLOCK;
    if ((off & 3ull) != 0ull)
        return RB_VRAMDUMP_OFF_ALIGN;
    if (off < rb_vramdump_floor(floor))
        return RB_VRAMDUMP_OFF_LOW;
    if (len == 0u)
        return RB_VRAMDUMP_LEN_ZERO;
    if ((len & 3u) != 0u)
        return RB_VRAMDUMP_LEN_ALIGN;
    if (len > RB_VRAMDUMP_REQ_MAX)
        return RB_VRAMDUMP_LEN_MAX;
    if (off + (uint64_t)len > RB_VRAMDUMP_VRAM_END)
        return RB_VRAMDUMP_RANGE;
    return RB_VRAMDUMP_OK;
}

/* Dwords read in the chunk that starts at byte `done` of a `len`-byte request:
 * the reader's chunk size, or what is left of the request. 0 when done >= len. */
static inline uint32_t rb_vramdump_chunk_dw(uint32_t len, uint32_t done)
{
    uint32_t left;
    if (done >= len)
        return 0u;
    /* 3bnd-ec: a sub-dword tail takes one dword. Rounding down returned 0 there, and a
     * caller that loops on the result would never advance. The planner never sends an
     * unaligned length, so the tail is unreachable through it. */
    left = (len - done) / 4u + (((len - done) & 3u) ? 1u : 0u);
    return left < RB_VRAMDUMP_CHUNK_DW ? left : RB_VRAMDUMP_CHUNK_DW;
}

/* 1 when a verdict lets the plugin make the access. */
static inline int rb_vramdump_accepted(uint32_t v)
{
    return v == RB_VRAMDUMP_OK ? 1 : 0;
}

#endif /* RB_VRAMDUMP_H */
