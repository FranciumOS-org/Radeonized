/* SPDX-License-Identifier: MIT */
/* rb_pipelog.h - 3bnd-cu / 3bnd-dc: which framebuffer is framebufferIndex N, and which
 * kernel call refuses external pipe creation (recording only).
 *
 * 3bnd-cu (IOAccelDisplayPipe::init, armed by -rbgpudalbind): the init stores its 4th
 * argument at pipe+0x284 (3bnd-ct); this record says, per call, which framebuffer was
 * passed, by its IORegistry entry ID and its metaclass name.
 *
 * 3bnd-dc (boot 2f23763 with -rbgpuagdcext: WindowServer logged "Pipe creation failed",
 * "Unable to create IOAccelDisplayPipe", "Interface creation error 0x2002" for five
 * external framebuffers, so no external transaction ran). The 0x2002 is a WindowServer
 * (userspace, IOPresentment) code; the kernel's answer reaches it through these calls,
 * which were the only kernel refusals the recorder did not see (25G342, IOAcceleratorFamily2,
 * UUID-checked, symbols from nm -m, prologues 55 48 89 e5 41, one RouteRequest each):
 *   kind P  IOAccelDisplayPipe::init(accel, machine, fb, index) -> bool   (3bnd-cu)
 *   kind S  IOAccelDisplayPipeUserClient2::setPipeIndex(index, out*) -> IOReturn
 *           (the userspace bind of a pipe index; 0xe00002c2 / 0xe00002c5 / 0 in the body)
 *   kind U  IOAccelDisplayPipeUserClient2::init(OSDictionary*, task*) -> bool  (open)
 *   kind T  IOAccelDisplayPipeUserClient2::start(IOService*) -> bool          (open)
 *   kind C  IOAccelDisplayPipeUserClient2::getCapabilitiesData(buf*, size*) -> IOReturn
 * The hooks call the original with the same arguments and return its value unchanged.
 * Nothing is written, locked, allocated or logged under a hook: one rb_pipelog_offer() on a
 * static record, then rbgpu_pub_request(). The refresh thread writes the blob RBPipeLog,
 * the pl* diag keys and, while the note budget lasts, the NVRAM note rbgpu-pipelog.
 *
 * Armed by -rbgpudalbind OR -rbgputxlog; disarmed by -rbgpunopipelog (and by stock).
 *
 * Refusal codes (rule 14), published as pipelog_why:
 *   0 routed      1 disarmed      2 solve or prologue refused (init)      3 routeMultiple refused
 * `kinds` (blob) is the bit mask of routes that were applied: bit k = kind k.
 * "Never called" is kinds set with pipelog_calls 0.
 *
 * NOT RECORDED (3bnd-cu): the periodic pipe fields (+0xd8, +0x2a0, +0x2a4, byte +0x281,
 * +0x390/+0x398). Their pipe object has no lifetime owner the plugin can see.
 * NOT ROUTED (3bnd-dc): IOAccelDisplayMachine::found_framebuffer (void return; the pipe
 * refusal is the init bool above), IOAccelDisplayPipe::canUseDisplayPipe (a tail call to
 * the entitlement check, not a per-pipe refusal).
 *
 * Pure logic, shared by the plugin and tools/hosttest/pipelog_test.c. Freestanding.
 */
#ifndef RB_PIPELOG_H
#define RB_PIPELOG_H

#include <stdint.h>

#define RB_PIPELOG_VER          2u
#define RB_PIPELOG_CAP          16u     /* calls kept in order; later calls counted in dropped */
#define RB_PIPELOG_CLS_BYTES    48u     /* metaclass name, NUL-terminated, truncated */
#define RB_PIPELOG_DIAG_N       4u      /* calls also published as pl<k>_* diag keys */
#define RB_PIPELOG_PUB_BIT      9u      /* rbgpu_pub_run mask bit (7 FLIPRAW, 8 WRANGLER) */
#define RB_PIPELOG_NOTE_CAP     24u     /* NVRAM rbgpu-pipelog writes per boot */
#define RB_PIPELOG_NOTE_BYTES   320u    /* note buffer; the caller adds "b=<seq> " (limit 352) */

/* Pointer floors (rule 19). */
#define RB_PIPELOG_KEXT_FLOOR   0xffffff7f80000000ULL

/* Kinds (see the header comment). */
#define RB_PIPELOG_K_INIT       0u
#define RB_PIPELOG_K_SETIDX     1u
#define RB_PIPELOG_K_UCINIT     2u
#define RB_PIPELOG_K_UCSTART    3u
#define RB_PIPELOG_K_CAPS       4u
#define RB_PIPELOG_KINDS        5u
#define RB_PIPELOG_KIND_LETTERS "PSUTC"

/* 25G342: IOAccelDisplayPipe framebufferIndex (3bnd-ct), read back after init (kind P). */
#define RB_PIPELOG_OFF_FBIX     0x284u

/* Flags. The kind sits in bits 8..10. */
#define RB_PIPELOG_F_FB         (1u << 0)   /* fb_id read from the framebuffer */
#define RB_PIPELOG_F_CLS        (1u << 1)   /* cls copied from the metaclass */
#define RB_PIPELOG_F_SELF       (1u << 2)   /* selfidx read back from the pipe after init */
#define RB_PIPELOG_KIND_SHIFT   8u

#define RB_PIPELOG_WHY_OK       0u
#define RB_PIPELOG_WHY_DISARMED 1u
#define RB_PIPELOG_WHY_REFUSED  2u          /* solve or prologue (init) */
#define RB_PIPELOG_WHY_ROUTE    3u          /* routeMultiple */

/* Entry bytes at 25G342 for all five routed functions: push rbp; mov rbp,rsp; 0x41 (REX.B). */
#define RB_PIPELOG_PRO_N        5u

/* One call. 80 bytes; fb_id at +24 and cls at +32 keep the struct 8-aligned. */
typedef struct {
    uint32_t seq;                       /* total at this call, 1-based */
    uint32_t index;                     /* INIT: 4th argument (pipe+0x284); SETIDX: its index; others 0 */
    uint32_t ret;                       /* the original's return, full 32 bits (IOReturn or bool) */
    uint32_t flags;                     /* RB_PIPELOG_F_* | kind << KIND_SHIFT */
    uint32_t selfidx;                   /* INIT only: pipe+0x284 after the call (F_SELF) */
    uint32_t pad;
    uint64_t fb_id;                     /* IORegistry entry ID of the framebuffer (INIT) */
    char     cls[RB_PIPELOG_CLS_BYTES]; /* framebuffer metaclass name (INIT) */
} rb_pipelog_call_t;

/* The record. 48-byte header (12 dwords); blob total 48 + CAP * 80 = 1328 bytes. */
typedef struct {
    uint32_t ver;
    uint32_t armed;                     /* 1 when the routes were asked for */
    uint32_t routed;                    /* 1 when the INIT route was accepted (3bnd-cu meaning) */
    uint32_t why;                       /* RB_PIPELOG_WHY_* */
    uint32_t total;                     /* every routed call, saturating */
    uint32_t kept;                      /* calls stored, <= CAP */
    uint32_t dropped;                   /* calls with no free slot, saturating */
    uint32_t notes;                     /* NVRAM notes written, <= NOTE_CAP */
    uint32_t kinds;                     /* bit k set: kind k was routed */
    uint32_t noted;                     /* total at the last NVRAM note */
    uint32_t pad0;
    uint32_t pad1;
    rb_pipelog_call_t call[RB_PIPELOG_CAP];
} rb_pipelog_t;

/* Armed by -rbgpudalbind or -rbgputxlog, and never with -rbgpunopipelog. Stock boots
 * are decided by the caller (rbgpu_stock()). */
static inline uint32_t rb_pipelog_armed(int dalbind, int txlog, int nopipelog)
{
    return ((dalbind || txlog) && !nopipelog) ? 1u : 0u;
}

/* Entry bytes check (rule 2): exactly push rbp; mov rbp,rsp; then 0x41 (REX.B of
 * push r14/r15). A branch in the first five bytes is refused. */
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

/* Bounded, NUL-terminated copy of a metaclass name. Returns the number of characters
 * copied (0 for a NULL source or an empty name). Never writes past dstn bytes. */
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
    st->notes = 0u;
    st->kinds = 0u;
    st->noted = 0u;
    st->pad0 = 0u;
    st->pad1 = 0u;
    for (i = 0u; i < RB_PIPELOG_CAP; i++) {
        st->call[i].seq = 0u;
        st->call[i].index = 0u;
        st->call[i].ret = 0u;
        st->call[i].flags = 0u;
        st->call[i].selfidx = 0u;
        st->call[i].pad = 0u;
        st->call[i].fb_id = 0u;
        st->call[i].cls[0] = 0;
    }
}

/* Stage one call. kind must be below RB_PIPELOG_KINDS (else nothing is recorded: returns 0).
 * self_ok says selfidx was read (INIT only). fb_ok says fb_id was read; cls_ok says cls
 * is a checked pointer. Returns 1 when a publish should be requested, 0 for a NULL state
 * or a refused kind. Writes only into *st. No allocation, no locks. */
static inline int rb_pipelog_offer(rb_pipelog_t *st, uint32_t kind, uint32_t index,
                                   uint32_t ret, int self_ok, uint32_t selfidx,
                                   int fb_ok, uint64_t fb_id, int cls_ok, const char *cls)
{
    rb_pipelog_call_t *c;
    uint32_t flags;

    if (st == 0 || kind >= RB_PIPELOG_KINDS)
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
    c->ret = ret;                       /* full value: a 0xe00002xx code must survive */
    flags = kind << RB_PIPELOG_KIND_SHIFT;
    if (fb_ok) {
        flags |= RB_PIPELOG_F_FB;
        c->fb_id = fb_id;
    } else {
        c->fb_id = 0u;
    }
    if (self_ok) {
        flags |= RB_PIPELOG_F_SELF;
        c->selfidx = selfidx;
    } else {
        c->selfidx = 0u;
    }
    c->cls[0] = 0;
    if (cls_ok && rb_pipelog_cls_copy(c->cls, RB_PIPELOG_CLS_BYTES, cls) > 0u)
        flags |= RB_PIPELOG_F_CLS;
    c->flags = flags;
    st->kept++;
    return 1;
}

/* NVRAM note due: something was recorded since the last note, and the budget is not used up. */
static inline int rb_pipelog_note_due(const rb_pipelog_t *st)
{
    if (st == 0 || st->kept == 0u)
        return 0;
    if (st->total == st->noted || st->notes >= RB_PIPELOG_NOTE_CAP)
        return 0;
    return 1;
}

/* The caller wrote (or tried) the note: record the total it covered. */
static inline void rb_pipelog_note_mark(rb_pipelog_t *st)
{
    if (st == 0)
        return;
    st->noted = st->total;
    if (st->notes < RB_PIPELOG_NOTE_CAP)
        st->notes++;
}

/* ---- note text: bounded writers (freestanding, no printf) ---- */
typedef struct { char *b; uint32_t cap; uint32_t len; } rb_pl_w_t;

static inline void rb_pl_put(rb_pl_w_t *w, char ch)
{
    if (w->len + 1u < w->cap)
        w->b[w->len++] = ch;
}

static inline void rb_pl_puts(rb_pl_w_t *w, const char *s)
{
    while (*s)
        rb_pl_put(w, *s++);
}

static inline void rb_pl_putdec(rb_pl_w_t *w, uint32_t v)
{
    char d[10];
    uint32_t n = 0u;
    do {
        d[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v != 0u);
    while (n != 0u)
        rb_pl_put(w, d[--n]);
}

static inline void rb_pl_puthex(rb_pl_w_t *w, uint32_t v)
{
    static const char hx[] = "0123456789abcdef";
    int started = 0;
    int sh;
    for (sh = 28; sh >= 0; sh -= 4) {
        const uint32_t nib = (v >> sh) & 0xfu;
        if (nib != 0u || started || sh == 0) {
            rb_pl_put(w, hx[nib]);
            started = 1;
        }
    }
}

/* One line for the NVRAM note: "n=<total> P1/1=0 S1=e00002c5 U-=1 T-=1 C-=e00002c5".
 * A token is kind letter, index ('-' when none), "/selfidx" for an INIT with F_SELF, '=',
 * hex return. Tokens that do not fit are left out and counted as " +<omitted>" at the end.
 * Returns the length written (NUL-terminated when n > 0). */
static inline uint32_t rb_pipelog_note(const rb_pipelog_t *st, char *buf, uint32_t n)
{
    rb_pl_w_t w;
    uint32_t i, omitted = 0u;
    static const char letters[] = RB_PIPELOG_KIND_LETTERS;
    w.b = buf;
    w.cap = n;
    w.len = 0u;
    if (buf == 0 || n == 0u || st == 0)
        return 0u;
    rb_pl_puts(&w, "n=");
    rb_pl_putdec(&w, st->total);
    for (i = 0u; i < st->kept; i++) {
        const rb_pipelog_call_t *c = &st->call[i];
        const uint32_t kind = (c->flags >> RB_PIPELOG_KIND_SHIFT) & 0x7u;
        const uint32_t before = w.len;
        uint32_t room_ok;
        rb_pl_put(&w, ' ');
        rb_pl_put(&w, letters[kind < RB_PIPELOG_KINDS ? kind : 0u]);
        if (kind == RB_PIPELOG_K_INIT || kind == RB_PIPELOG_K_SETIDX)
            rb_pl_putdec(&w, c->index);
        else
            rb_pl_put(&w, '-');
        if (kind == RB_PIPELOG_K_INIT && (c->flags & RB_PIPELOG_F_SELF)) {
            rb_pl_put(&w, '/');
            rb_pl_putdec(&w, c->selfidx);
        }
        rb_pl_put(&w, '=');
        rb_pl_puthex(&w, c->ret);
        /* the token did not fit whole: take it back, count it, and stop */
        room_ok = (w.len + 1u < w.cap) ? 1u : 0u;
        if (!room_ok) {
            w.len = before;
            omitted = st->kept - i;
            break;
        }
    }
    if (omitted != 0u) {
        rb_pl_puts(&w, " +");
        rb_pl_putdec(&w, omitted);
    }
    if (w.len < w.cap)
        buf[w.len] = 0;
    else
        buf[w.cap - 1u] = 0;
    return w.len;
}

#endif /* RB_PIPELOG_H */
