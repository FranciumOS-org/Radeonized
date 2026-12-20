/* boardid_test.c - 3bnd-ee: the board verdict at the first consult, when the
 * IORegistry holds no GPU yet.
 *
 * Runs src/common/rb_boardid.h against a simulated PCI configuration space, so
 * the config scan (the path the plugin takes at kext start) is exercised the
 * same way the kernel runs it: the same loop, the same address encoding, and
 * the same decision. Labels B1..B8 are the break-it guards cited in rb_boardid.h.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "rb_boardid.h"

#define CHECK(cond, what) do { \
    printf((cond) ? "ok   %s\n" : "FAIL %s\n", (what)); \
    failures += !(cond); \
} while (0)

int boardid_tests(void);

/* One simulated function. Reads of an absent function return 0xFFFFFFFF, the
 * way the bus does. */
typedef struct {
    uint32_t bus, dev, fn;
    uint32_t ven, did, sven, sdev;
    int      multi;            /* header bit 23 on this function */
} simfn_t;

typedef struct {
    const simfn_t *fns;
    unsigned       n;
    unsigned       reads;     /* every config read the scan makes */
} sim_t;

static uint32_t sim_read(void *ctx, uint32_t addr)
{
    sim_t *s = (sim_t *)ctx;
    unsigned i;
    uint32_t bus, dev, fn, off;

    s->reads++;
    if (!(addr & 0x80000000u)) {
        return 0xFFFFFFFFu;
    }
    bus = (addr >> 16) & 0xFFu;
    dev = (addr >> 11) & 0x1Fu;
    fn  = (addr >> 8) & 0x7u;
    off = addr & 0xFCu;
    for (i = 0; i < s->n; i++) {
        const simfn_t *f = &s->fns[i];
        if (f->bus == bus && f->dev == dev && f->fn == fn) {
            if (off == 0x00u) {
                return (f->did << 16) | f->ven;
            }
            if (off == 0x0Cu) {
                return f->multi ? (1u << 23) : 0u;
            }
            if (off == 0x2Cu) {
                return (f->sdev << 16) | f->sven;
            }
            return 0;
        }
    }
    return 0xFFFFFFFFu;
}

#define GPU_OK   0x1002u, 0x1681u, 0x1043u, 0x14c3u
#define GPU_BAD  0x1002u, 0x1681u, 0x1043u, 0x14c2u   /* same GPU, other subsystem */

int boardid_tests(void)
{
    int failures = 0;
    rb_board_scan_t none = { 0, 0 }, s, reg, cfg;
    rb_board_verdict_t v;
    uint32_t a;
    sim_t sim;

    printf("\n-- board verdict at the first consult (3bnd-ee) --\n");

    /* B1: the configuration address encoding */
    a = rb_pci_cfg_addr(0xC4u, 0, 1, 0x2Cu);
    CHECK(a == 0x80C4012Cu, "B1 bus 0xC4 dev 0 fn 1 off 0x2C encodes to 0x80C4012C");
    CHECK(rb_pci_cfg_addr(0, 0, 0, 0x2Fu) == 0x8000002Cu,
          "B1 an unaligned offset is masked to its dword (0x2F -> 0x2C)");
    CHECK(rb_pci_cfg_addr(0, 0x1Fu, 7, 0) == 0x8000FF00u,
          "B1 dev 31 fn 7 lands in bits 15:8 and 15:11 without overlap");
    CHECK((rb_pci_cfg_addr(0, 0, 0, 0) & 0x80000000u) != 0,
          "B1 bit 31 (enable) is set on every address");

    /* B2: absent functions */
    CHECK(rb_board_vendor_absent(0xFFFFFFFFu), "B2 an all-ones read is an absent function");
    CHECK(rb_board_vendor_absent(0u), "B2 an all-zero read is an absent function");
    CHECK(rb_board_vendor_absent(0xFFFF0000u), "B2 a vendor of 0 with a device word is absent");
    CHECK(!rb_board_vendor_absent(0x1002u), "B2 AMD's vendor word is not absent");

    /* B3, B4: only the GPU's identity counts, and the subsystem decides the match */
    s = none;
    rb_board_scan_feed(&s, 0x1022u, 0x1681u, 0x1043u, 0x14c3u);
    CHECK(s.seen == 0, "B3 a different vendor with the same device word is not the GPU");
    s = none;
    rb_board_scan_feed(&s, 0x1002u, 0x1638u, 0x1043u, 0x14c3u);
    CHECK(s.seen == 0, "B3 a different device word is not the GPU");
    s = none;
    rb_board_scan_feed(&s, GPU_OK);
    CHECK(s.seen == 1 && s.match == 1, "B4 the FA507NU's GPU is seen and matches");
    s = none;
    rb_board_scan_feed(&s, GPU_BAD);
    CHECK(s.seen == 1 && s.match == 0, "B8 the same GPU with another subsystem is seen, no match");
    s = none;
    rb_board_scan_feed(&s, 0x1002u | 0x10000u, 0x1681u, 0x1043u, 0x14c3u);
    CHECK(s.seen == 1, "B3 the vendor is masked to its low 16 bits (a 32-bit registry word)");

    /* the bounded config scan */
    {
        static const simfn_t gpu_behind_bridge[] = {
            { 0xC4u, 0, 0, GPU_OK, 0 },
        };
        sim.fns = gpu_behind_bridge; sim.n = 1; sim.reads = 0;
        s = rb_board_scan_cfg(sim_read, &sim);
        CHECK(s.seen == 1 && s.match == 1,
              "the scan finds the GPU on bus 0xC4, the bus the registry places it behind");
    }
    {
        static const simfn_t none_at_all[1] = { { 0, 0, 0, 0xFFFFu, 0, 0, 0, 0 } };
        sim.fns = none_at_all; sim.n = 0; sim.reads = 0;
        s = rb_board_scan_cfg(sim_read, &sim);
        CHECK(s.seen == 0 && s.match == 0, "B7 an empty configuration space sees no GPU");
        CHECK(sim.reads == 256u * 32u,
              "the scan is bounded: exactly one read per bus and device when nothing is present");
    }
    {
        /* B5: the GPU at function 1 of a multi-function device is found ... */
        static const simfn_t multi_fn[] = {
            { 0, 8, 0, 0x1022u, 0x1649u, 0, 0, 1 },  /* the bridge's fn0: multi-function */
            { 0, 8, 1, GPU_OK, 0 },
        };
        sim.fns = multi_fn; sim.n = 2; sim.reads = 0;
        s = rb_board_scan_cfg(sim_read, &sim);
        CHECK(s.seen == 1 && s.match == 1, "B5 function 1 of a multi-function device is scanned");
    }
    {
        /* ... and the same function behind a single-function header is not read */
        static const simfn_t single_fn[] = {
            { 0, 8, 0, 0x1022u, 0x1649u, 0, 0, 0 },  /* single-function: fn1 is not there */
            { 0, 8, 1, GPU_OK, 0 },
        };
        sim.fns = single_fn; sim.n = 2; sim.reads = 0;
        s = rb_board_scan_cfg(sim_read, &sim);
        CHECK(s.seen == 0, "B5 function 1 is not scanned behind a single-function header");
    }
    {
        static const simfn_t bad_sub[] = {
            { 0x20u, 3, 0, GPU_BAD, 0 },
        };
        sim.fns = bad_sub; sim.n = 1; sim.reads = 0;
        s = rb_board_scan_cfg(sim_read, &sim);
        CHECK(s.seen == 1 && s.match == 0,
              "B8 a GPU with the wrong subsystem is seen and does not match");
    }
    {
        /* an unreadable subsystem word counts as seen with no match, never a match */
        static const simfn_t sub_gone[] = {
            { 0x20u, 3, 0, 0x1002u, 0x1681u, 0xFFFFu, 0xFFFFu, 0 },
        };
        sim.fns = sub_gone; sim.n = 1; sim.reads = 0;
        s = rb_board_scan_cfg(sim_read, &sim);
        CHECK(s.seen == 1 && s.match == 0,
              "B4 an all-ones subsystem word is seen with no match");
    }

    /* the decision: registry first, the config scan only when the registry is empty */
    reg = none; cfg = none;
    rb_board_scan_feed(&cfg, GPU_OK);
    v = rb_board_decide(none, cfg);
    CHECK(v.ok == 1 && v.cacheable == 1 && v.how == RB_BOARD_HOW_CFG && v.gpus == 1,
          "no GPU in the registry yet, config space has it: MATCH, cached, by config (the kext-start case)");

    v = rb_board_decide(none, none);
    CHECK(v.ok == 0 && v.cacheable == 0 && v.how == RB_BOARD_HOW_NONE,
          "B7 no GPU by either source: no board, NOT cacheable (the old cached 0 is refused)");

    reg = none;
    rb_board_scan_feed(&reg, GPU_BAD);
    v = rb_board_decide(reg, none);
    CHECK(v.ok == 0 && v.cacheable == 1 && v.how == RB_BOARD_HOW_REGISTRY,
          "B8 the registry saw the GPU with the wrong subsystem: a real negative, cached");

    reg = none;
    rb_board_scan_feed(&reg, GPU_OK);
    v = rb_board_decide(reg, none);
    CHECK(v.ok == 1 && v.cacheable == 1 && v.how == RB_BOARD_HOW_REGISTRY && v.gpus == 1,
          "the registry has the GPU and matches: MATCH by registry");

    /* B6: the registry wins over a disagreeing config scan */
    reg = none; cfg = none;
    rb_board_scan_feed(&reg, GPU_OK);
    rb_board_scan_feed(&cfg, GPU_BAD);
    v = rb_board_decide(reg, cfg);
    CHECK(v.ok == 1 && v.how == RB_BOARD_HOW_REGISTRY,
          "B6 when both see the GPU, the registry verdict stands (the framebuffer's source)");

    reg = none; cfg = none;
    rb_board_scan_feed(&cfg, GPU_OK);
    v = rb_board_decide(reg, cfg);
    CHECK(v.how == RB_BOARD_HOW_CFG, "B6 the config scan answers only when the registry saw nothing");

    /* the two sources give the same verdict for the same hardware, so the
     * plugin (registry or config) and the framebuffer cannot disagree */
    {
        static const simfn_t hw[] = { { 0xC4u, 0, 0, GPU_OK, 0 } };
        sim_t hwsim;
        rb_board_scan_t from_cfg, from_reg = none;
        hwsim.fns = hw; hwsim.n = 1; hwsim.reads = 0;
        from_cfg = rb_board_scan_cfg(sim_read, &hwsim);
        rb_board_scan_feed(&from_reg, GPU_OK);
        CHECK(rb_board_decide(from_reg, none).ok == rb_board_decide(none, from_cfg).ok,
              "the registry and the config scan agree on the same hardware (rule 38)");
    }

    /* the first consult at kext start: nothing on the bus yet, then the GPU
     * appears. The first answer must not be cached; the second one is. */
    {
        sim_t empty, later;
        static const simfn_t gpu_later[] = { { 0xC4u, 0, 0, GPU_OK, 0 } };
        rb_board_verdict_t first, second;
        empty.fns = NULL; empty.n = 0; empty.reads = 0;
        first = rb_board_decide(none, rb_board_scan_cfg(sim_read, &empty));
        later.fns = gpu_later; later.n = 1; later.reads = 0;
        second = rb_board_decide(none, rb_board_scan_cfg(sim_read, &later));
        CHECK(first.cacheable == 0 && second.cacheable == 1 && second.ok == 1,
              "B7 an early consult with no GPU is not kept; the next one with the GPU is");
    }

    /* the publish codes the diag keys carry */
    CHECK(RB_BOARDID_ABSENT == 0xFFFFFFFFu && RB_BOARD_HOW_NONE == 0u &&
          RB_BOARD_HOW_REGISTRY == 1u && RB_BOARD_HOW_CFG == 2u,
          "the how codes are the values the diag keys publish (0 none, 1 registry, 2 config)");

    return failures;
}
