/* 3bnd-bz: the VRAM dump policy (src/common/rb_vramdump.h).
 *
 * Guards, each with a case that only passes when that guard is present (rule 48):
 *   V1 disarmed refuses          V2 no lock refuses
 *   V3 misaligned offset refuses V4 offset below 16 MB refuses (16 MB itself passes)
 *   V5 zero length refuses       V6 length not a dword multiple refuses
 *   V7 length above 64 KB refuses (64 KB itself passes)
 *   V8 offset + length above 512 MB refuses (exactly 512 MB passes)
 *   U1 pack / unpack keeps a 40-bit offset whole (no truncation to 32 bits)
 *   C1 chunk walk covers a 64 KB request in 16-dword chunks, a short tail in dwords
 *   K1 the chunk size is the reader's (rb_dmubwsub_vram_read's ndw limit)
 *   F1 RBVramFloor dial sets the floor (0x700000 accepts, 0x6ffffc refuses)
 *   F2 dial below 4 MB clamps to 4 MB     F3 dial above 16 MB clamps to 16 MB
 *   F4 garbage dial (0, unaligned, all ones) is the default 16 MB
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_dmubwsub.h"
#include "../../src/common/rb_vramdump.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL vramdump: %s\n", what); fails++; }
}

int vramdump_tests(void) {
    uint64_t off = 0;
    uint32_t len = 0, done, total;
    const uint64_t OK_OFF = 0x08380000ull;   /* the MSI desktop surface */
    uint32_t v;

    fails = 0;

    /* U1 */
    {
        const uint64_t big = 0x0000008123456000ull;   /* above 32 bits, below 40 */
        rb_vramdump_unpack(rb_vramdump_pack(big, 0x1234u), &off, &len);
        ck(off == big, "U1 40-bit offset survives pack and unpack");
        ck(len == 0x1234u, "U1 length survives pack and unpack");
        rb_vramdump_unpack(rb_vramdump_pack(OK_OFF, 0x10000u), &off, &len);
        ck(off == OK_OFF && len == 0x10000u, "U1 round-trip of the common case");
    }

    /* V1: the arm is checked first, so nothing else is consulted */
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 0x1000u), 0, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_DISARMED, "V1 disarmed refuses a good request");
    v = rb_vramdump_plan(rb_vramdump_pack(0u, 0u), 0, 0, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_DISARMED, "V1 disarmed comes before every other guard");

    /* V2 */
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 0x1000u), 1, 0, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_NOLOCK, "V2 no MM_INDEX lock refuses");
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 0x1000u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_OK, "V2 with the lock the same request passes");

    /* V3 */
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF + 2u, 0x1000u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_OFF_ALIGN, "V3 offset 2 mod 4 refuses");
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF + 1u, 0x1000u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_OFF_ALIGN, "V3 offset 1 mod 4 refuses");

    /* V4 */
    v = rb_vramdump_plan(rb_vramdump_pack(0x00fffffcull, 0x1000u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_OFF_LOW, "V4 offset just below 16 MB refuses");
    v = rb_vramdump_plan(rb_vramdump_pack(0x01000000ull, 0x1000u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_OK, "V4 offset exactly 16 MB passes");

    /* V5 */
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 0u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_LEN_ZERO, "V5 zero length refuses");

    /* V6 */
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 6u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_LEN_ALIGN, "V6 length 6 refuses");
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 1u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_LEN_ALIGN, "V6 length 1 refuses");

    /* V7 */
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 0x10004u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_LEN_MAX, "V7 length 64 KB + 4 refuses");
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 0x10000u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_OK, "V7 length exactly 64 KB passes");
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 4u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_OK, "V7 length 4 passes");

    /* V8 */
    v = rb_vramdump_plan(rb_vramdump_pack(0x1fff0004ull, 0x10000u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_RANGE, "V8 offset + length one dword past 512 MB refuses");
    v = rb_vramdump_plan(rb_vramdump_pack(0x1fff0000ull, 0x10000u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_OK, "V8 request ending exactly at 512 MB passes");
    v = rb_vramdump_plan(rb_vramdump_pack(0x100000000ull, 0x4u), 1, 1, 0, NULL, NULL);
    ck(v == RB_VRAMDUMP_RANGE, "V8 offset above 4 GB refuses, not truncated");

    /* verdicts echo the unpacked fields for the caller's diag */
    v = rb_vramdump_plan(rb_vramdump_pack(OK_OFF, 0x1000u), 1, 1, 0, &off, &len);
    ck(v == RB_VRAMDUMP_OK && off == OK_OFF && len == 0x1000u,
       "the plan writes back the unpacked offset and length");

    /* C1: 64 KB in 16-dword chunks, and a tail shorter than one chunk */
    total = 0u;
    for (done = 0u; ; ) {
        uint32_t n = rb_vramdump_chunk_dw(0x10000u, done);
        if (n == 0u) break;
        ck(n == RB_VRAMDUMP_CHUNK_DW, "C1 full 64 KB request uses full chunks only");
        done += n * 4u;
        total++;
    }
    ck(total == 0x10000u / (RB_VRAMDUMP_CHUNK_DW * 4u), "C1 64 KB is 64 chunks of 64 bytes");
    ck(done == 0x10000u, "C1 chunks cover the whole request");
    ck(rb_vramdump_chunk_dw(36u, 0u) == 9u, "C1 36-byte request: first chunk is 9 dwords");
    ck(rb_vramdump_chunk_dw(36u, 32u) == 1u, "C1 36-byte request: tail is 1 dword");
    ck(rb_vramdump_chunk_dw(36u, 36u) == 0u, "C1 nothing past the request");

    /* F1: RBVramFloor 0x700000 accepts its own floor and refuses one dword below */
    v = rb_vramdump_plan(rb_vramdump_pack(0x00700000ull, 0x1000u), 1, 1, 0x00700000ull, NULL, NULL);
    ck(v == RB_VRAMDUMP_OK, "F1 dial 0x700000: offset 0x700000 passes");
    v = rb_vramdump_plan(rb_vramdump_pack(0x006ffffcull, 0x1000u), 1, 1, 0x00700000ull, NULL, NULL);
    ck(v == RB_VRAMDUMP_OFF_LOW, "F1 dial 0x700000: offset 0x6ffffc refuses with OFF_LOW");
    ck(rb_vramdump_floor(0x00700000ull) == 0x00700000ull, "F1 an in-range dial is its own floor");

    /* F2: a dial below 4 MB clamps to 4 MB */
    ck(rb_vramdump_floor(0x00100000ull) == RB_VRAMDUMP_FLOOR_LO, "F2 dial 1 MB clamps to 4 MB");
    v = rb_vramdump_plan(rb_vramdump_pack(0x003ffffcull, 0x1000u), 1, 1, 0x00100000ull, NULL, NULL);
    ck(v == RB_VRAMDUMP_OFF_LOW, "F2 dial 1 MB: offset just below 4 MB refuses");
    v = rb_vramdump_plan(rb_vramdump_pack(0x00400000ull, 0x1000u), 1, 1, 0x00100000ull, NULL, NULL);
    ck(v == RB_VRAMDUMP_OK, "F2 dial 1 MB: offset 4 MB passes");
    ck(rb_vramdump_floor(0x00400000ull - 4u) == RB_VRAMDUMP_FLOOR_LO,
       "F2 dial just below 4 MB clamps to 4 MB");

    /* F3: a dial above 16 MB clamps to 16 MB */
    ck(rb_vramdump_floor(0x02000000ull) == RB_VRAMDUMP_OFF_MIN, "F3 dial 32 MB clamps to 16 MB");
    v = rb_vramdump_plan(rb_vramdump_pack(0x00fffffcull, 0x1000u), 1, 1, 0x02000000ull, NULL, NULL);
    ck(v == RB_VRAMDUMP_OFF_LOW, "F3 dial 32 MB: offset just below 16 MB refuses");
    v = rb_vramdump_plan(rb_vramdump_pack(0x01000000ull, 0x1000u), 1, 1, 0x02000000ull, NULL, NULL);
    ck(v == RB_VRAMDUMP_OK, "F3 dial 32 MB: offset 16 MB passes");

    /* F4: garbage (zero, unaligned, all bits set) is the default 16 MB */
    ck(rb_vramdump_floor(0ull) == RB_VRAMDUMP_OFF_MIN, "F4 dial 0 is the default 16 MB");
    ck(rb_vramdump_floor(0x00700001ull) == RB_VRAMDUMP_OFF_MIN, "F4 unaligned dial is 16 MB");
    ck(rb_vramdump_floor(~0ull) == RB_VRAMDUMP_OFF_MIN, "F4 all-ones dial is 16 MB");
    v = rb_vramdump_plan(rb_vramdump_pack(0x00700000ull, 0x1000u), 1, 1, 0ull, NULL, NULL);
    ck(v == RB_VRAMDUMP_OFF_LOW, "F4 dial 0: offset 0x700000 refuses at the default");
    v = rb_vramdump_plan(rb_vramdump_pack(0x00300000ull, 0x1000u), 1, 1, 0x00700001ull, NULL, NULL);
    ck(v == RB_VRAMDUMP_OFF_LOW, "F4 unaligned dial: a 3 MB offset still refuses");

    /* K1: the chunk size is the reader's own limit */
    ck(RB_VRAMDUMP_CHUNK_DW == RB_DMUBWSUB_VRAM_DW,
       "K1 chunk size equals rb_dmubwsub_vram_read's ndw limit");

    if (fails == 0)
        printf("vramdump: ok\n");
    return fails;
}
