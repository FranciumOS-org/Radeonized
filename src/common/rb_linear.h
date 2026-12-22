/* 3bnd-ge: which surfaces the linear force (2ld/2lf) may rewrite.
 *
 * Both hooks read ADDR2_COMPUTE_SURFACE_INFO_INPUT: flags at +0x04, numSamples
 * at +0x28. GFX10 has no linear depth, stencil or multisample layout: AddrLib
 * refuses it, the surface size stays 0 and the kernel reports "no memory". */
#ifndef RB_LINEAR_H
#define RB_LINEAR_H

#include <stdint.h>

#define RB_LINEAR_IN_FLAGS    0x04u
#define RB_LINEAR_IN_SAMPLES  0x28u
#define RB_LINEAR_FLAG_DEPTH   (1u << 1)
#define RB_LINEAR_FLAG_STENCIL (1u << 2)

static inline int rb_linear_possible(uint32_t flags, uint32_t samples) {
    return !(flags & (RB_LINEAR_FLAG_DEPTH | RB_LINEAR_FLAG_STENCIL)) && samples <= 1u;
}

#endif
