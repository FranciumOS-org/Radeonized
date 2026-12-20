/* hardening_ec_test.c - 3bnd-ec. One guard per case, each with a break-it: the
 * guarded input must be refused by the shipped code, and the same input must
 * come back wrong with the guard removed (rule 48). Every case here is a pure
 * function in src/common; nothing touches hardware.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "rb_discovery.h"
#include "rb_dmub.h"
#include "rb_vramdump.h"
#include "rb_fbstubs.h"
#include "rb_dplinkset.h"
#include "rb_strenc.h"
#include "rb_blobgate.h"

static int fails;
static void ok(int cond, const char *what)
{
    if (cond) { printf("ok   %s\n", what); }
    else      { printf("FAIL %s\n", what); fails++; }
}

int hardening_ec_tests(void);
int hardening_ec_tests(void)
{
    struct rb_disc d;
    uint32_t out = 0xdeadbeefu;
    struct rb_dmub_loc l;
    struct rb_dmub_loc_out o;
    uint32_t top;

    /* E1: discovery register offset. base + reg must not wrap 32 bits. */
    memset(&d, 0, sizeof d);
    d.nips = 2;
    d.ips[0].hw_id = 0x1234; d.ips[0].inst = 0; d.ips[0].nbase = 1; d.ips[0].base[0] = 0x100u;
    d.ips[1].hw_id = 0x5678; d.ips[1].inst = 0; d.ips[1].nbase = 1; d.ips[1].base[0] = 0xfffffff0u;
    ok(rb_disc_reg(&d, 0x1234, 0, 0, 0x10u, &out) == 0 && out == 0x110u,
       "E1 an ordinary base plus register is computed");
    out = 0xdeadbeefu;
    ok(rb_disc_reg(&d, 0x5678, 0, 0, 0x20u, &out) == -1 && out == 0xdeadbeefu,
       "E1 a sum that wraps 32 bits is refused and nothing is written");

    /* E2: DMUB window span. mem = off_hi:off_lo can sit near 2^64; mem + span must not
     * wrap into the window. The fb base is 0xF400 in 16 MB units. */
    memset(&l, 0, sizeof l);
    l.fb_location = 0xF400u;
    l.fb_offset = 1u;
    top = RB_DMUB_CW_ENABLE | 0xfffu;       /* span 0x1000 */
    ok(rb_dmub_reg_locate(&l, 0x100u, 0xF4u, top, &o) == RB_DMUB_LOC_OK,
       "E2 an in-window register offset is located");
    ok(rb_dmub_reg_locate(&l, 0xffffff00u, 0xffffffffu, top, &o) == RB_DMUB_LOC_ADDR,
       "E2 a 64-bit offset whose span wraps is refused as an address");

    /* E3: DMUB ring full. A ring smaller than one command, or a pointer outside it,
     * reads as full, never as an underflowed count. */
    ok(rb_dmub_rb_full(0u, 0u, 8u) == 1,
       "E3 a ring smaller than one command reads as full");
    ok(rb_dmub_rb_full(0x2000u, 0u, 0x2000u) == 1,
       "E3 a write pointer outside the ring reads as full");
    ok(rb_dmub_rb_full(64u, 0u, 8192u) == 0,
       "E3 an ordinary not-full ring stays not-full");

    /* E4: VRAM dump chunk walk always advances, including a sub-dword tail. */
    ok(rb_vramdump_chunk_dw(3u, 0u) == 1u,
       "E4 a 3-byte remainder takes one dword, so the walk advances");
    ok(rb_vramdump_chunk_dw(7u, 4u) == 1u,
       "E4 a 3-byte tail after an aligned step takes one dword");
    ok(rb_vramdump_chunk_dw(4u, 4u) == 0u,
       "E4 nothing left after the end is still zero");
    {
        uint32_t done = 0u, n = 0u;
        while (done < 7u && n < 16u) { done += 4u * rb_vramdump_chunk_dw(7u, done); n++; }
        ok(done >= 7u && n <= 2u, "E4 a 7-byte walk finishes in two steps");
    }

    /* E5: the anchor-relative function must stay in text. */
    ok(rb_dls_fn_from_anchor(0xffffff7f80001000ULL) == 0xffffff7f80001000ULL + RB_DLS_FN_DELTA,
       "E5 an anchor whose function stays in text resolves");
    ok(rb_dls_fn_from_anchor(RB_FBSTUBS_HEAP_FLOOR - 0x10ULL) == 0u,
       "E5 an anchor whose function would leave text gives no function");

    /* E6: the VRAM blobs that can carry kernel addresses or raw memory. */
    ok(rb_blob_sensitive("RBFlipRaw") && rb_blob_sensitive("RBWrangler") &&
       rb_blob_sensitive("RBSurfRes") && rb_blob_sensitive("RBSurfRec") &&
       rb_blob_sensitive("RBTrainLast") && rb_blob_sensitive("RBDMUBWVram"),
       "E6 the kernel-address and raw-memory blobs are withheld by default");
    ok(!rb_blob_sensitive("RBDIG2Pass") && !rb_blob_sensitive("RBPipe1Snap") &&
       !rb_blob_sensitive("RBFlipRa") && !rb_blob_sensitive("RBFlipRawX") &&
       !rb_blob_sensitive(NULL),
       "E6 other blobs, a prefix, a suffix and NULL are not withheld");

    /* E7: link rate times 27000 must fit 32 bits. 0x20000001 * 27000 wraps to 27000. */
    ok(rb_strenc_m_vid(148500u, 0x20000001u) == 0u,
       "E7 a link rate whose divisor wraps is refused");
    ok(rb_strenc_m_vid(148500u, 0x0au) != 0u,
       "E7 an ordinary link rate still gives an M");

    return fails;
}
