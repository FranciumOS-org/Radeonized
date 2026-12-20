/* rb_blhist.h - 3bnd-ef: the brightness set history (RBFBBlHist*).
 *
 * The last RB_BLHIST_RING sets, all three keys, including the usable-linear
 * ones that are declined, and the first RB_BLHIST_FIRST sets since start in a
 * separate array so boot-time sets are not overwritten by later ones.
 *
 * Entry: ms (uptime, 32-bit ms), key (1 "brightness", 2 "linear-brightness",
 * 3 "usable-linear-brightness"), asked (the raw value the client sent),
 * applied (the clamped level the chip was given, or RB_BLHIST_NOT_APPLIED when
 * it was declined or the write failed).
 *
 * PURE. No allocation, no locks, no kernel calls. The set path calls
 * rb_blhist_record() with plain stores; the periodic publisher copies the
 * arrays out with setProperty. A copy that races one store can show the new
 * entry against the old total, which is why the total is published beside it.
 *
 * BREAK-IT GUARDS (rule 48):
 *   H1  the ring index is total % RB_BLHIST_RING (entry n lives at n % 32).
 *   H2  the first array takes exactly the first RB_BLHIST_FIRST records and
 *       is never written after that.
 *   H3  ms is ns / 1000000.
 *   H4  every record counts, declined or not (total is the number of sets).
 */
#ifndef RB_BLHIST_H
#define RB_BLHIST_H

#include <stdint.h>

#define RB_BLHIST_RING        32u
#define RB_BLHIST_FIRST       8u
#define RB_BLHIST_KEY_PERC    1u
#define RB_BLHIST_KEY_LIN     2u
#define RB_BLHIST_KEY_USABLE  3u
#define RB_BLHIST_NOT_APPLIED 0xFFFFFFFFu

typedef struct {
    uint32_t ms;
    uint32_t key;
    uint32_t asked;
    uint32_t applied;
} rb_blhist_entry_t;

typedef struct {
    uint64_t           total;
    rb_blhist_entry_t  ring[RB_BLHIST_RING];
    rb_blhist_entry_t  first[RB_BLHIST_FIRST];
} rb_blhist_t;

static inline void rb_blhist_init(rb_blhist_t *h)
{
    uint32_t i;
    h->total = 0;
    for (i = 0; i < RB_BLHIST_RING; i++) {
        h->ring[i].ms = 0; h->ring[i].key = 0;
        h->ring[i].asked = 0; h->ring[i].applied = 0;
    }
    for (i = 0; i < RB_BLHIST_FIRST; i++) {
        h->first[i].ms = 0; h->first[i].key = 0;
        h->first[i].asked = 0; h->first[i].applied = 0;
    }
}

/* H1-H4. */
static inline void rb_blhist_record(rb_blhist_t *h, uint64_t ns, uint32_t key,
                                    uint32_t asked, uint32_t applied)
{
    rb_blhist_entry_t e;
    const uint64_t n = h->total;

    e.ms      = (uint32_t)(ns / 1000000u);        /* H3 */
    e.key     = key;
    e.asked   = asked;
    e.applied = applied;
    h->ring[n % RB_BLHIST_RING] = e;              /* H1 */
    if (n < RB_BLHIST_FIRST) {                    /* H2 */
        h->first[n] = e;
    }
    h->total = n + 1u;                            /* H4 */
}

#endif /* RB_BLHIST_H */
