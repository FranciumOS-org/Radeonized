/* blhist_test.c - 3bnd-ef: the brightness set history ring (src/common/rb_blhist.h).
 * Guards H1..H4 are cited in the header; the break-it for H2 is in the journal. */
#include <stdio.h>
#include <stdint.h>

#include "rb_blhist.h"

#define CHECK(cond, what) do { \
    printf((cond) ? "ok   %s\n" : "FAIL %s\n", (what)); \
    failures += !(cond); \
} while (0)

int blhist_tests(void);

int blhist_tests(void)
{
    int failures = 0;
    rb_blhist_t h;
    uint32_t i, ok_ring;
    int slot_ok;

    printf("\n-- brightness set history (3bnd-ef) --\n");

    rb_blhist_init(&h);
    CHECK(h.total == 0, "init: no sets recorded");
    CHECK(h.ring[0].asked == 0 && h.first[7].key == 0, "init: both arrays are zero");

    /* H3: ms is ns / 1000000 */
    rb_blhist_init(&h);
    rb_blhist_record(&h, 2500000000ull, RB_BLHIST_KEY_PERC, 100u, 100u);
    CHECK(h.ring[0].ms == 2500u, "H3 2.5 s of uptime is 2500 ms");
    rb_blhist_init(&h);
    rb_blhist_record(&h, 999999ull, RB_BLHIST_KEY_PERC, 1u, 1u);
    CHECK(h.ring[0].ms == 0u, "H3 a sub-millisecond time is 0 ms, not rounded up");

    /* the fields are stored as given, for all three keys, with the declined value */
    rb_blhist_init(&h);
    rb_blhist_record(&h, 1000000ull, RB_BLHIST_KEY_PERC, 500u, 480u);
    rb_blhist_record(&h, 2000000ull, RB_BLHIST_KEY_LIN, 600u, 590u);
    rb_blhist_record(&h, 3000000ull, RB_BLHIST_KEY_USABLE, 7u, RB_BLHIST_NOT_APPLIED);
    CHECK(h.total == 3, "H4 three sets, all three keys, count three");
    CHECK(h.ring[0].key == 1u && h.ring[0].asked == 500u && h.ring[0].applied == 480u && h.ring[0].ms == 1u,
          "a brightness set records its key, raw ask, and applied level");
    CHECK(h.ring[1].key == 2u && h.ring[1].applied == 590u,
          "a linear-brightness set records key 2");
    CHECK(h.ring[2].key == 3u && h.ring[2].applied == RB_BLHIST_NOT_APPLIED,
          "H4 a declined usable-linear set is recorded, applied all-ones");

    /* H1, H2, H4 over more than one ring: 40 sets, asked = index */
    rb_blhist_init(&h);
    for (i = 0; i < 40u; i++) {
        rb_blhist_record(&h, (uint64_t)i * 1000000ull, RB_BLHIST_KEY_PERC, i, i);
    }
    CHECK(h.total == 40u, "H4 forty sets, total forty");
    slot_ok = 1;
    for (i = 0; i < RB_BLHIST_RING; i++) {
        /* the newest set that landed in slot i is index n with n % 32 == i, n < 40 */
        uint32_t want = (i < 8u) ? i + 32u : i;
        if (h.ring[i].asked != want) {
            slot_ok = 0;
        }
    }
    CHECK(slot_ok, "H1 the ring holds the last 32 sets; slot i carries the newest set with index % 32 == i");
    CHECK(h.ring[39 % RB_BLHIST_RING].asked == 39u, "H1 the newest set (index 39) is in slot 7");
    CHECK(h.ring[0].asked == 32u, "H1 index 32 overwrote index 0 in slot 0");

    ok_ring = 1;
    for (i = 0; i < RB_BLHIST_FIRST; i++) {
        if (h.first[i].asked != i) {
            ok_ring = 0;
        }
    }
    CHECK(ok_ring, "H2 the first 8 sets are kept in their own array");
    CHECK(h.first[7].asked == 7u,
          "H2 the first array is not overwritten by later sets (sets 8..39 went to the ring only)");

    /* H2 at exactly 8 sets, and a declined set after the first eight is not in first */
    rb_blhist_init(&h);
    for (i = 0; i < 8u; i++) {
        rb_blhist_record(&h, (uint64_t)i * 1000000ull, RB_BLHIST_KEY_PERC, 10u + i, 10u + i);
    }
    rb_blhist_record(&h, 9000000ull, RB_BLHIST_KEY_USABLE, 99u, RB_BLHIST_NOT_APPLIED);
    CHECK(h.first[7].asked == 17u && h.first[7].key == 1u,
          "H2 the eighth set is first[7]; the ninth (declined) is not in first");
    CHECK(h.ring[8].key == 3u && h.ring[8].asked == 99u,
          "H4 the ninth set, declined usable-linear, is in the ring at slot 8");

    return failures;
}
