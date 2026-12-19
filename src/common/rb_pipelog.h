/* SPDX-License-Identifier: MIT */
/* rb_pipelog.h - 3bnd-cu: -rbgpudalbind, which framebuffer is framebufferIndex N?
 * (recording only).
 *
 * 3bnd-ct measured that IOAccelDisplayPipe::init(IOGraphicsAccelerator2 *accel,
 * IOAccelDisplayMachine *machine, IOFramebuffer *fb, unsigned int index) stores
 * `index` at pipe+0x284 (r8d spilled to -0x234(%rbp), reloaded to r15d, then
 * movl %r15d, 0x284(%rbx); 25G342, IOAcceleratorFamily2 at 0x14bae358). This record
 * says, per call, which framebuffer was passed with that index, by its IORegistry
 * entry ID and its metaclass name.
 *
 * One route: IOAccelDisplayPipe::init, prologue 55 48 89 e5 41 (checked in the
 * plugin before the route, rule 2). The hook calls the original with the same four
 * arguments and returns its bool. Nothing is written, nothing is locked, nothing is
 * allocated under the hook: the hook makes one call to rb_pipelog_offer() on a
 * static record and asks for a publish (RB_PIPELOG_PUB_BIT). The refresh thread
 * writes the blob RBPipeLog and the pl* diag keys.
 *
 * Refusal codes (rule 14), published as pipelog_why:
 *   0 routed      1 disarmed (no -rbgpudalbind, or -rbgpunopipelog, or stock)
 *   2 solve or prologue refused      3 routeMultiple refused
 * "Never called" is pipelog_routed 1 with pipelog_calls 0. "Route failed" is
 * pipelog_routed 0 with pipelog_why 2 or 3.
 *
 * Pure logic, shared by the plugin and tools/hosttest/pipelog_test.c. Freestanding.
 *
 * NOT RECORDED (3bnd-cu): the periodic pipe fields (+0xd8, +0x2a0, +0x2a4, byte
 * +0x281, +0x390/+0x398). Their pipe object has no lifetime owner the plugin can
 * see: nothing retains it, and IOAccelDisplayPipe::free (0x14baea94) would need a
 * second route whose clear still races the refresh thread. Left out on purpose.
 */
#ifndef RB_PIPELOG_H
#define RB_PIPELOG_H

#include <stdint.h>

#define RB_PIPELOG_VER          1u
#define RB_PIPELOG_CAP          16u     /* calls kept in order; later calls counted in dropped */
#define RB_PIPELOG_CLS_BYTES    48u     /* metaclass name, NUL-terminated, truncated */
#define RB_PIPELOG_DIAG_N       4u      /* calls also published as pl<k>_* diag keys */
#define RB_PIPELOG_PUB_BIT      9u      /* rbgpu_pub_run mask bit (7 FLIPRAW, 8 WRANGLER) */

/* Pointer floors (rule 19). A kalloc object (the framebuffer) is at or above
 * RB_FBSTUBS_HEAP_FLOOR; a kext's rodata (the metaclass name) is at or above
 * 0xffffff7f80000000. The plugin passes the floor, so the test can use plain numbers. */
#define RB_PIPELOG_KEXT_FLOOR   0xffffff7f80000000ULL

#define RB_PIPELOG_F_FB         (1u << 0)   /* fb_id read from the framebuffer */
#define RB_PIPELOG_F_CLS        (1u << 1)   /* cls copied from the metaclass */

#define RB_PIPELOG_WHY_OK       0u
#define RB_PIPELOG_WHY_DISARMED 1u
#define RB_PIPELOG_WHY_REFUSED  2u          /* solve or prologue */
#define RB_PIPELOG_WHY_ROUTE    3u          /* routeMultiple */

/* IOAccelDisplayPipe::init entry bytes at 25G342: push rbp; mov rbp,rsp; push r15. */
#define RB_PIPELOG_PRO_N        5u

/* One call. 72 bytes; fb_id at +16 and cls at +24 keep the struct 8-aligned. */
typedef struct {
    uint32_t seq;                       /* total at this call, 1-based */
    uint32_t index;                     /* the init's 4th argument: pipe+0x284 */
    uint32_t ret;                       /* the init's bool return, low byte */
    uint32_t flags;                     /* RB_PIPELOG_F_* */
    uint64_t fb_id;                     /* IORegistry entry ID of the framebuffer */
    char     cls[RB_PIPELOG_CLS_BYTES]; /* framebuffer metaclass name */
} rb_pipelog_call_t;

/* The record. Header is 8 dwords (32 bytes); total blob 32 + CAP * 72 = 1184 bytes. */
typedef struct {
    uint32_t ver;
    uint32_t armed;                     /* 1 when the route was asked for */
    uint32_t routed;                    /* 1 when routeMultiple accepted the route */
    uint32_t why;                       /* RB_PIPELOG_WHY_* */
    uint32_t total;                     /* every init call, saturating */
    uint32_t kept;                      /* calls stored, <= CAP */
    uint32_t dropped;                   /* calls with no free slot, saturating */
    uint32_t pad;
    rb_pipelog_call_t call[RB_PIPELOG_CAP];
} rb_pipelog_t;

/* Armed only when -rbgpudalbind is set and -rbgpunopipelog is not. Stock boots are
 * decided by the caller (rbgpu_stock()). */
static inline uint32_t rb_pipelog_armed(int dalbind, int nopipelog)
{
    return (dalbind && !nopipelog) ? 1u : 0u;
}

/* Entry bytes check (rule 2): exactly push rbp; mov rbp,rsp; then 0x41 (REX.B of
 * push r15). A branch in the first five bytes is refused. */
static inline int rb_pipelog_prologue_ok(const uint8_t *p, uint32_t n)
{
    static const uint8_t want[RB_PIPELOG_PRO_N] = { 0x55u, 0x48u, 0x89u, 0xe5u, 0x41u };
    uint32_t i;
    if (p == 0 || n < RB_PIPELOG_PRO_N)
        return 0;
    for (i = 0u; i < RB_PIPELOG_PRO_N; i++) {
        if (p[i] != want[i])
            return 0;
    }
    return 1;
}

/* A pointer is usable only at or above its floor and not zero. */
static inline int rb_pipelog_ptr_ok(uint64_t p, uint64_t floor)
{
    return (p != 0u && p >= floor) ? 1 : 0;
}

/* Bounded, NUL-terminated copy of a metaclass name. Returns the number of
 * characters copied (0 for a NULL source or an empty name). Never writes past
 * dstn bytes. */
static inline uint32_t rb_pipelog_cls_copy(char *dst, uint32_t dstn, const char *src)
{
    uint32_t n = 0u;
    if (dst == 0 || dstn == 0u)
        return 0u;
    dst[0] = 0;
    if (src == 0)
        return 0u;
    while (n + 1u < dstn && src[n] != 0) {
        dst[n] = src[n];
        n++;
    }
    dst[n] = 0;
    return n;
}

static inline void rb_pipelog_init(rb_pipelog_t *st, uint32_t armed, uint32_t routed,
                                   uint32_t why)
{
    uint32_t i;
    if (st == 0)
        return;
    st->ver = RB_PIPELOG_VER;
    st->armed = armed ? 1u : 0u;
    st->routed = routed ? 1u : 0u;
    st->why = why;
    st->total = 0u;
    st->kept = 0u;
    st->dropped = 0u;
    st->pad = 0u;
    for (i = 0u; i < RB_PIPELOG_CAP; i++) {
        st->call[i].seq = 0u;
        st->call[i].index = 0u;
        st->call[i].ret = 0u;
        st->call[i].flags = 0u;
        st->call[i].fb_id = 0u;
        st->call[i].cls[0] = 0;
    }
}

/* Stage one call. fb_ok says whether fb_id was read (the caller checked the
 * framebuffer pointer); cls_ok says whether cls is a checked pointer. Returns 1
 * when the state changed and a publish should be requested, 0 for a NULL state.
 * Writes only into *st. No allocation, no locks. */
static inline int rb_pipelog_offer(rb_pipelog_t *st, uint32_t index, uint32_t ret,
                                   int fb_ok, uint64_t fb_id, int cls_ok, const char *cls)
{
    rb_pipelog_call_t *c;
    uint32_t flags = 0u;

    if (st == 0)
        return 0;
    if (st->total != 0xffffffffu)
        st->total++;
    if (st->kept >= RB_PIPELOG_CAP) {
        if (st->dropped != 0xffffffffu)
            st->dropped++;
        return 1;
    }
    c = &st->call[st->kept];
    c->seq = st->total;
    c->index = index;
    c->ret = ret & 0xffu;
    if (fb_ok) {
        flags |= RB_PIPELOG_F_FB;
        c->fb_id = fb_id;
    } else {
        c->fb_id = 0u;
    }
    if (cls_ok && rb_pipelog_cls_copy(c->cls, RB_PIPELOG_CLS_BYTES, cls) > 0u)
        flags |= RB_PIPELOG_F_CLS;
    else if (!cls_ok)
        c->cls[0] = 0;
    c->flags = flags;
    st->kept++;
    return 1;
}

#endif /* RB_PIPELOG_H */
