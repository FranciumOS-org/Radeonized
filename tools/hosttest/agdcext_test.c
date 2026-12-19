/* SPDX-License-Identifier: MIT */
/* 3bnd-cq: -rbgpuagdcext pure logic (src/common/rb_agdc_ext.h, and the _n forms
 * in rb_agdc.h). Every guard has a case that only passes while the guard is
 * present (rule 48). Break-it runs are recorded in journal 3bnd-cq. */
#include "rb_agdc_ext.h"
#include <stdio.h>
#include <string.h>

#define CANARY 0xa5u
#define BUFN   (RB_AGDC_CAP_SIZE + 64u)

static int same(const uint8_t *a, const uint8_t *b, size_t n) { return !memcmp(a, b, n); }

int agdcext_tests(void) {
    int bad = 0;
#define A(x) do { if (!(x)) { printf("  FAIL AGDCEXT:%d: %s\n", __LINE__, #x); bad++; } } while (0)
    const uint64_t PCI   = 0xffffff8012340000ULL;
    const uint64_t PANEL = 0xffffff8012350000ULL;
    const uint64_t BASE  = 0xffffff8012360000ULL;
    uint8_t b[BUFN], ref[BUFN], snap[BUFN];
    rb_agdc_fb_t ex[RB_AGDC_EXT_MAX + 1];

    /* E1: with no extras the reply is byte-identical to the default reply. */
    memset(b, CANARY, sizeof b);
    memset(ref, CANARY, sizeof ref);
    A(rb_agdc_capability(ref, RB_AGDC_CAP_SIZE, PCI, PANEL) == 0);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, PANEL, NULL, 0) == 1);
    A(same(b, ref, RB_AGDC_CAP_SIZE));
    A(rb_agdc_get32(b + 0x30) == 1);
    for (size_t i = RB_AGDC_CAP_SIZE; i < sizeof b; i++) A(b[i] == CANARY);

    /* E2: three extras given out of order come back ascending by registry ID,
     * the panel stays at +0x3c, and the count is 1 + 3. */
    ex[0].id = 0x300; ex[0].ptr = BASE + 0x000;
    ex[1].id = 0x100; ex[1].ptr = BASE + 0x100;
    ex[2].id = 0x200; ex[2].ptr = BASE + 0x200;
    memset(b, CANARY, sizeof b);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, PANEL, ex, 3) == 4);
    A(rb_agdc_get32(b + 0x30) == 4);
    A(rb_agdc_get32(b + 0x20) == 1);
    A(rb_agdc_get64(b + 0x34) == PCI);
    A(rb_agdc_get64(b + 0x3c) == PANEL);
    A(rb_agdc_get64(b + 0x44) == BASE + 0x100);   /* id 0x100 */
    A(rb_agdc_get64(b + 0x4c) == BASE + 0x200);   /* id 0x200 */
    A(rb_agdc_get64(b + 0x54) == BASE + 0x000);   /* id 0x300 */
    for (size_t i = 0x5c; i < RB_AGDC_CAP_SIZE; i++) A(b[i] == 0);   /* nothing past 3 extras */
    for (size_t i = RB_AGDC_CAP_SIZE; i < sizeof b; i++) A(b[i] == CANARY);

    /* E3: the input array is not reordered by the call. */
    A(ex[0].id == 0x300 && ex[1].id == 0x100 && ex[2].id == 0x200);

    /* E4: the largest legal list, 19 extras, ends exactly at 0xdc. Given in
     * descending ID order, it must come back ascending. */
    for (unsigned i = 0; i < RB_AGDC_EXT_MAX; i++) {
        ex[i].id  = 1000u - i;                    /* 1000 down to 982 */
        ex[i].ptr = BASE + 0x1000u * (i + 1u);
    }
    memset(b, CANARY, sizeof b);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, PANEL, ex, RB_AGDC_EXT_MAX) == 20);
    A(rb_agdc_get32(b + 0x30) == 20);
    /* lowest ID (982) is ex[18] -> ptr base + 0x1000*19 */
    A(rb_agdc_get64(b + 0x44) == BASE + 0x1000u * 19u);
    /* highest ID (1000) is ex[0] -> ptr base + 0x1000 at the last slot 0xd4 */
    A(rb_agdc_get64(b + 0xd4) == BASE + 0x1000u);
    for (size_t i = RB_AGDC_CAP_SIZE; i < sizeof b; i++) A(b[i] == CANARY);

    /* E5: too many, 20 extras. Refused, and the buffer is untouched. */
    ex[RB_AGDC_EXT_MAX].id  = 5;
    ex[RB_AGDC_EXT_MAX].ptr = BASE + 0x9000;
    memset(b, CANARY, sizeof b); memcpy(snap, b, sizeof b);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, PANEL, ex, RB_AGDC_EXT_MAX + 1) == -1);
    A(same(b, snap, sizeof b));

    /* E6: every refusal writes nothing. */
    memset(b, CANARY, sizeof b); memcpy(snap, b, sizeof b);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE - 1, PCI, PANEL, ex, 1) == -1);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE + 1, PCI, PANEL, ex, 1) == -1);
    A(rb_agdc_capability_ext(NULL, RB_AGDC_CAP_SIZE, PCI, PANEL, ex, 1) == -1);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, 0, PANEL, ex, 1) == -1);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, 0, ex, 1) == -1);
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, PANEL, NULL, 1) == -1);
    A(same(b, snap, sizeof b));

    /* E7: an extra that is NULL, equal to the panel, or a duplicate is refused. */
    ex[0].id = 1; ex[0].ptr = BASE;
    ex[1].id = 2; ex[1].ptr = 0;
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, PANEL, ex, 2) == -1);
    ex[1].ptr = PANEL;
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, PANEL, ex, 2) == -1);
    ex[1].ptr = BASE;
    A(rb_agdc_capability_ext(b, RB_AGDC_CAP_SIZE, PCI, PANEL, ex, 2) == -1);
    A(same(b, snap, sizeof b));

    /* E8: the sort on its own. Equal IDs keep their order. */
    {
        rb_agdc_fb_t s[4];
        s[0].id = 2; s[0].ptr = 0xA;
        s[1].id = 1; s[1].ptr = 0xB;
        s[2].id = 2; s[2].ptr = 0xC;
        s[3].id = 0; s[3].ptr = 0xD;
        rb_agdc_fb_sort(s, 4);
        A(s[0].ptr == 0xD && s[1].ptr == 0xB && s[2].ptr == 0xA && s[3].ptr == 0xC);
    }

    /* E9: index. Listed 1 is the old rule: index 0 only. */
    {
        uint8_t q[RB_AGDC_EXTCAP_SIZE];
        for (unsigned idx = 0; idx < 4; idx++) {
            memset(q, 0, sizeof q);
            q[0] = (uint8_t)idx;
            rb_agdc_put32(q + 4, RB_AGDC_CAP_SCALER);
            const int r = rb_agdc_extcap_n(q, sizeof q, 1920, 1080, 1);
            A(idx == 0 ? r == 0 : r == -1);
        }
        /* Listed 3: indices 0..2 answer, 3 and 0xff refuse. */
        const unsigned idxs[] = { 0, 1, 2, 3, 0xff };
        for (unsigned k = 0; k < 5; k++) {
            memset(q, 0, sizeof q);
            q[0] = (uint8_t)idxs[k];
            rb_agdc_put32(q + 4, RB_AGDC_CAP_SCALER);
            const int r = rb_agdc_extcap_n(q, sizeof q, 1920, 1080, 3);
            A(idxs[k] < 3 ? r == 0 : r == -1);
            if (idxs[k] < 3) {
                A(q[0] == (uint8_t)idxs[k]);              /* index preserved */
                A(rb_agdc_get32(q + RB_AGDC_EXTCAP_COUNT_OFF) == 1);
            }
        }
        /* The old wrapper is the listed-1 form. */
        memset(q, 0, sizeof q);
        q[0] = 1;
        rb_agdc_put32(q + 4, RB_AGDC_CAP_SCALER);
        A(rb_agdc_extcap(q, sizeof q, 1920, 1080) == -1);
        /* A refused index writes nothing: the type word survives. */
        A(rb_agdc_get32(q + 4) == RB_AGDC_CAP_SCALER);
    }

    /* E10: the reply layer. 0x711 honours the listed count; 0x921 still refuses
     * any index other than 0 (its timing is the panel's, so it must not be
     * lent to another framebuffer). */
    {
        uint8_t timing[RB_AGDC_TIMING_SIZE];
        uint8_t q[RB_AGDC_EXTCAP_SIZE];
        uint8_t l[RB_AGDC_LINK_SIZE];
        size_t qs = RB_AGDC_EXTCAP_SIZE, ls = RB_AGDC_LINK_SIZE;
        memset(timing, 0, sizeof timing);
        rb_agdc_put64(timing + RB_AGDC_V2_PIXELCLOCK, 241500000ull);
        rb_agdc_put32(timing + RB_AGDC_V2_HACTIVE, 1920);
        rb_agdc_put32(timing + RB_AGDC_V2_VACTIVE, 1080);
        rb_agdc_put32(timing + RB_AGDC_V2_HBLANKING, 160);
        rb_agdc_put32(timing + RB_AGDC_V2_VBLANKING, 40);

        memset(q, 0, sizeof q);
        q[0] = 2;
        rb_agdc_put32(q + 4, RB_AGDC_CAP_SCALER);
        A(rb_agdc_reply_n(0x711, RB_AGDC_EXTCAP_SIZE, q, &qs, PCI, PANEL, timing, 3) == 0);
        A(rb_agdc_get32(q + RB_AGDC_EXTCAP_COUNT_OFF) == 1);
        q[0] = 3;
        qs = RB_AGDC_EXTCAP_SIZE;
        rb_agdc_put32(q + 4, RB_AGDC_CAP_SCALER);
        A(rb_agdc_reply_n(0x711, RB_AGDC_EXTCAP_SIZE, q, &qs, PCI, PANEL, timing, 3)
          == RB_AGDC_BAD_ARGUMENT);
        /* Default listed 1 still refuses index 1, exactly as before. */
        q[0] = 1; qs = RB_AGDC_EXTCAP_SIZE;
        rb_agdc_put32(q + 4, RB_AGDC_CAP_SCALER);
        A(rb_agdc_reply(0x711, RB_AGDC_EXTCAP_SIZE, q, &qs, PCI, PANEL, timing)
          == RB_AGDC_BAD_ARGUMENT);

        memset(l, 0, sizeof l);
        l[0] = 1;                              /* index 1 on 0x921 */
        A(rb_agdc_reply_n(0x921, RB_AGDC_LINK_SIZE, l, &ls, PCI, PANEL, timing, 3)
          == RB_AGDC_BAD_ARGUMENT);
        l[0] = 0; ls = RB_AGDC_LINK_SIZE;      /* index 0 still answers */
        A(rb_agdc_reply_n(0x921, RB_AGDC_LINK_SIZE, l, &ls, PCI, PANEL, timing, 3) == 0);
    }

    printf("agdcext: 0x980 list order, bounds (19 max, 20 refused, size 0xdc), "
           "refusals write nothing, 0x711 index against listed count, 0x921 "
           "index 0 only: %s\n", bad ? "FAILED" : "passed");
    return bad;
#undef A
}
