/* SPDX-License-Identifier: MIT */
#ifndef RB_AGDC_EXT_H
#define RB_AGDC_EXT_H
#include "rb_agdc.h"

/* 3bnd-cq: -rbgpuagdcext. The AGDC capability (0x980) reply lists every
 * AMDRadeonX6000_AmdRadeonFramebuffer on this GPU, not only the panel (3bnd-cp:
 * IOPresentment matches only what this reply lists).
 *
 * Layout, from rb_agdc.h (2ra): count u32 at +0x30 = 1 + N; the panel's kernel
 * pointer at +0x3c; each further kernel pointer 8 bytes after the last, at
 * +0x44, +0x4c, ... Apple's filter converts every pointer to a registry ID, so
 * these never reach userspace raw. The last one must end inside 0xdc: N <= 19.
 *
 * Order: the panel stays first; the rest are in ascending registry-ID order.
 * Index: a 0x711 request's framebuffer index names an entry of THIS list (0 =
 * panel, k = the k-th list entry). That mapping is an assumption, stated here
 * because nothing measured it yet. */
#define RB_AGDC_EXT_MAX       19u
#define RB_AGDC_EXT_FIRST_OFF 0x44u

typedef struct { uint64_t id; uint64_t ptr; } rb_agdc_fb_t;

/* Insertion sort, ascending by registry ID. n <= RB_AGDC_EXT_MAX. Equal IDs
 * keep their order. */
static inline void rb_agdc_fb_sort(rb_agdc_fb_t *a, unsigned n) {
    for (unsigned i=1; i<n; i++) {
        rb_agdc_fb_t v=a[i];
        unsigned j=i;
        while (j>0 && a[j-1].id > v.id) { a[j]=a[j-1]; j--; }
        a[j]=v;
    }
}

/* Writes the 0x980 reply: the panel first, then the n extras in ascending ID
 * order. Returns the listed count (1 + n), or -1 with the output untouched.
 * Refused: a size other than 0xdc, a missing pci or panel, n > RB_AGDC_EXT_MAX,
 * a NULL or duplicate extra, or an extra equal to the panel. The bounds check on
 * the last pointer is the real limit: with 20 extras it would end at 0xe4. */
static inline int rb_agdc_capability_ext(void *out, size_t size,
                                         uint64_t pci, uint64_t panel,
                                         const rb_agdc_fb_t *extra, unsigned n) {
    if (!out || size != RB_AGDC_CAP_SIZE || !pci || !panel) return -1;
    if (n > RB_AGDC_EXT_MAX || (n && !extra)) return -1;
    if ((uint64_t)RB_AGDC_EXT_FIRST_OFF + 8u*n > size) return -1;
    rb_agdc_fb_t tmp[RB_AGDC_EXT_MAX];
    for (unsigned i=0; i<n; i++) {
        if (!extra[i].ptr || extra[i].ptr==panel) return -1;
        for (unsigned j=0; j<i; j++)
            if (extra[j].ptr==extra[i].ptr) return -1;
        tmp[i]=extra[i];
    }
    rb_agdc_fb_sort(tmp,n);
    uint8_t *p=(uint8_t *)out;
    for (size_t i=0; i<size; i++) p[i]=0;
    rb_agdc_put32(p+0x20, 1);
    rb_agdc_put32(p+0x30, 1u+n);
    rb_agdc_put64(p+0x34, pci);
    rb_agdc_put64(p+0x3c, panel);
    for (unsigned i=0; i<n; i++)
        rb_agdc_put64(p+RB_AGDC_EXT_FIRST_OFF+8u*i, tmp[i].ptr);
    return (int)(1u+n);
}
#endif
