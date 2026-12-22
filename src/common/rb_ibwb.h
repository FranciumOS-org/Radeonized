/* rb_ibwb.h - 3bnd-gs: Metal's command buffers in cached, not write-combined,
 * memory.
 *
 * -[GFX10_MtlDevice initWithAcceleratorPort:] (AMDRadeonX6000MTLDriver) builds
 * the template for its four command-buffer pools with cache mode 0x400
 * (write-combine) at args+4. With write-combine working (PAT fix, 3bnd-gk) the
 * GPU met whole cache lines of zeros in those buffers and hung (3bnd-gm/go).
 * With the field 0 the pool memory is cached and snooped: CPU writes are as fast
 * and 500 command buffers ran correctly.
 *
 *   movabsq $0x0001000100000400, %rax     ; args+4 = 0x400, args+8 = 0x10001
 *   movq    %rax, 0x4(%r12)
 *
 * The address is in the shared cache of 26.7.3; anywhere else the bytes do not
 * match and nothing is written. Pure C, shared with tools/hosttest. */
#ifndef RB_IBWB_H
#define RB_IBWB_H

#include <stdint.h>

#define RB_IBWB_DARWIN   25u
#define RB_IBWB_SITE_VM  0x7ffb111eaac0ULL
#define RB_IBWB_LEN      15u
#define RB_IBWB_BYTE     3u      /* the one byte that changes: 04 -> 00 */

static const uint8_t rb_ibwb_find[RB_IBWB_LEN] = {
    0x48, 0xb8, 0x00, 0x04, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    0x49, 0x89, 0x44, 0x24, 0x04,
};
static const uint8_t rb_ibwb_repl[RB_IBWB_LEN] = {
    0x48, 0xb8, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
    0x49, 0x89, 0x44, 0x24, 0x04,
};

#endif /* RB_IBWB_H */
