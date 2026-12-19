/* rb_dalbind.h - 3bnd: the decision logic for `-rbgpudalbind`.
 *
 * Apple's AMDRadeonX6000_AmdRadeonFramebuffer::initializeFixedDisplayBinding
 * (25G342, VM 0xbf691e6, 195 bytes) does nothing when its dependent index byte
 * at fb+0x1e0 is not 0: the body is skipped. Index 0 is ATY,Belknap@0 (AMD
 * framebuffer, IOAccelIndex 1), NOT the panel (the panel is RBAMDFramebuffer).
 * Index 0's body RUNS and binds Belknap@0 to the USB-C link, which is why
 * Belknap@0 also shows the monitor (journal 3bnd-cw). This bind handles index 1
 * (ATY,Belknap@1, IOAccelIndex 2), which the original never binds.
 *
 * The opt-in body re-runs the original's sequence for index 1 with link index 2:
 *
 *     link = controller->getLink(2)                     vtable +0x8e8
 *     conn = link->isConnected()                        vtable +0x188
 *     if (!conn)  refuse - change nothing
 *     link->setStreamState(0, 0)                        vtable +0x1b8
 *     fb->disp[A=+0x81d0 , B=+0x81c8]:  +0x719 = conn, +0xd0 = 1, +0xec = 2
 *     fb->flags(+0x89a4) |= 0x20
 *
 * The ORDER DIFFERS from the original on purpose: the original calls
 * setStreamState before isConnected, and here isConnected gates it, so an
 * unconnected link is never streamed. Recorded in the journal (3bnd).
 *
 * THE OS GATE IS PER BUILD, NOT PER OS. rb_osver.h's rows are per Darwin major,
 * and 26.7.2 (25G332) and 26.7.3 (25G342) share the Tahoe row. So the bind also
 * requires the function's own bytes to hash to the value measured on 25G342
 * (rule 41: a constant is only a constant on the build it was measured on).
 * The hash is FNV-1a 64 over the 195 bytes, taken from the Mach-O.
 *
 * Every decision is a function returning a REFUSAL CODE, never a bool (rule
 * 14), and the code is what the kext publishes as `bind_why`. The guards are
 * ordered so that nothing with a side effect runs until every read it depends
 * on has been checked. Freestanding: the kext and the hosttest share this file.
 */
#ifndef RB_DALBIND_H
#define RB_DALBIND_H

#include <stdint.h>
#include "rb_fbstubs.h"   /* rb_fbstubs_text_ok, RB_FBSTUBS_HEAP_FLOOR */

#define RB_DALBIND_FB_IDX        1u
#define RB_DALBIND_LINK_IDX      2u
#define RB_DALBIND_FN_BYTES      0xc3u
#define RB_DALBIND_FN_HASH       0x2243c6fc37f82840ULL

#define RB_DALBIND_OFF_IDX       0x1e0u   /* byte: framebuffer index (guard)  */
#define RB_DALBIND_OFF_CTRL      0x8a40u  /* pointer: controller               */
#define RB_DALBIND_OFF_DISP_A    0x81d0u  /* pointer: display object A         */
#define RB_DALBIND_OFF_DISP_B    0x81c8u  /* pointer: display object B         */
#define RB_DALBIND_OFF_FLAGS     0x89a4u  /* byte: done flag                   */
#define RB_DALBIND_FLAG_DONE     0x20u
#define RB_DALBIND_CTRL_NLINKS   0x120u   /* byte: link count (incb'd)         */
#define RB_DALBIND_CTRL_LINKS    0x128u   /* inline array of link pointers     */
#define RB_DALBIND_VT_GETLINK    0x8e8u   /* controller vtable call offset     */
#define RB_DALBIND_VT_SETSTREAM  0x1b8u   /* link vtable call offset           */
#define RB_DALBIND_VT_ISCONN     0x188u   /* link vtable call offset           */
#define RB_DALBIND_DISP_CONN     0x719u   /* byte                              */
#define RB_DALBIND_DISP_BOUND    0xd0u    /* dword                             */
#define RB_DALBIND_DISP_LINK     0xecu    /* dword                             */

/* Refusal codes. OK means the bind was applied. NOT_IDX1 is not a refusal: the
 * framebuffer is index 0 (or some other index) and there is nothing to do. */
#define RB_DALBIND_OK              0u
#define RB_DALBIND_W_NOT_ARMED     1u
#define RB_DALBIND_W_OS            2u   /* rb_osver row does not claim it   */
#define RB_DALBIND_W_FNHASH        3u   /* the function bytes are not 25G342 */
#define RB_DALBIND_W_SELF          4u   /* framebuffer pointer unusable      */
#define RB_DALBIND_W_NOT_IDX1      5u   /* index is not 1: nothing to do     */
#define RB_DALBIND_W_CTRL          6u   /* controller pointer/vtable unusable */
#define RB_DALBIND_W_NLINKS        7u   /* link count not above the index    */
#define RB_DALBIND_W_DISP_A        8u
#define RB_DALBIND_W_DISP_B        9u
#define RB_DALBIND_W_LINK_NULL    10u   /* getLink(2) returned unusable ptr  */
#define RB_DALBIND_W_LINK_MISMATCH 11u  /* getLink(2) != array entry 2       */
#define RB_DALBIND_W_VT_LINK      12u   /* link vtable or a slot unusable    */
#define RB_DALBIND_W_NOT_CONN     13u   /* isConnected() false: change nothing */
#define RB_DALBIND_W_READBACK     14u   /* stores did not read back: not applied */

/* Stage 5, after the stores. `applied` is claimed only when BOTH display objects
 * read back the wanted link index (rule 20: a write that was not read back is not
 * applied, however the call returned). */
static inline uint32_t rb_dalbind_readback(uint32_t a, uint32_t b, uint32_t want)
{
    if (a != want || b != want) return RB_DALBIND_W_READBACK;
    return RB_DALBIND_OK;
}

/* FNV-1a 64. Pure and tested against the published vectors. */
static inline uint64_t rb_dalbind_fnv1a(const uint8_t *p, uint32_t n)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    uint32_t i;

    for (i = 0u; i < n; i++) {
        h ^= (uint64_t)p[i];
        h *= 0x100000001b3ULL;
    }
    return h;
}

/* Kalloc'd heap pointer and 8-aligned (rule 19: a NULL check is not a pointer
 * check; the floor is 0xffffff8000000000). */
static inline int rb_dalbind_heap_ok(uint64_t v)
{
    return v >= RB_FBSTUBS_HEAP_FLOOR && (v & 7u) == 0u;
}

/* Kext text: function pointers and vtables. */
static inline int rb_dalbind_text_ok(uint64_t v)
{
    return rb_fbstubs_text_ok(v);
}

/* Stage 1, before any call is made. Every argument is a fact the caller has
 * already read and checked; this function only orders the refusals. */
static inline uint32_t rb_dalbind_pre(int armed, int osOk, int fnOk,
                                      int selfOk, uint32_t idx, int ctrlOk,
                                      uint32_t nlinks, int dispAOk,
                                      int dispBOk)
{
    if (!armed)                       return RB_DALBIND_W_NOT_ARMED;
    if (!osOk)                        return RB_DALBIND_W_OS;
    if (!fnOk)                        return RB_DALBIND_W_FNHASH;
    if (!selfOk)                      return RB_DALBIND_W_SELF;
    if (idx != RB_DALBIND_FB_IDX)     return RB_DALBIND_W_NOT_IDX1;
    if (!ctrlOk)                      return RB_DALBIND_W_CTRL;
    if (nlinks <= RB_DALBIND_LINK_IDX) return RB_DALBIND_W_NLINKS;
    if (!dispAOk)                     return RB_DALBIND_W_DISP_A;
    if (!dispBOk)                     return RB_DALBIND_W_DISP_B;
    return RB_DALBIND_OK;
}

/* Stage 2, after getLink(2) and before isConnected. */
static inline uint32_t rb_dalbind_link(int linkOk, int matchOk, int vtOk)
{
    if (!linkOk)  return RB_DALBIND_W_LINK_NULL;
    if (!matchOk) return RB_DALBIND_W_LINK_MISMATCH;
    if (!vtOk)    return RB_DALBIND_W_VT_LINK;
    return RB_DALBIND_OK;
}

/* Stage 3, after isConnected. A disconnected link is never streamed. */
static inline uint32_t rb_dalbind_conn(int conn)
{
    if (!conn) return RB_DALBIND_W_NOT_CONN;
    return RB_DALBIND_OK;
}

/* The per-build gate: 1 only when the function's own bytes are the 25G342
 * bytes. Refuses a zero length as well, so a failed read cannot hash to a
 * plausible value by accident. */
static inline int rb_dalbind_fn_ok(const uint8_t *p, uint32_t n)
{
    if (p == 0 || n != RB_DALBIND_FN_BYTES) return 0;
    return rb_dalbind_fnv1a(p, n) == RB_DALBIND_FN_HASH;
}

#endif /* RB_DALBIND_H */
