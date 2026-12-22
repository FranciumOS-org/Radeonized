/* rb_portmap.h - 3bnd-gx: the external port as a parameter.
 *
 * Everything that looks at the external port's registers is written for
 * instance 2 (this board's USB-C: DIG2, DP2, AUX2, HPD2, DDC3, SYMCLKC).
 * rb_portmap() swaps instance 2 with the picked port: applied to a register
 * DAL wrote, the existing lists answer for that port; applied to a constant of
 * ours, it gives that port's register. It is its own inverse, never touches
 * instance 0 (the panel's) and leaves every other address alone. */
#ifndef RB_PORTMAP_H
#define RB_PORTMAP_H

#include "rb_portmap_tbl.h"

#define RB_PORT_DEFAULT 2u

static inline uint32_t rb_portmap(uint32_t dw, uint32_t port)
{
    uint32_t r;
    if (port == RB_PORT_DEFAULT || port < 1u || port > 4u)
        return dw;
    for (r = 0u; r < RB_PORTMAP_ROWS; r++) {
        if (dw == rb_portmap_tbl[r][RB_PORT_DEFAULT])
            return rb_portmap_tbl[r][port];
        if (dw == rb_portmap_tbl[r][port])
            return rb_portmap_tbl[r][RB_PORT_DEFAULT];
    }
    return dw;
}

#endif /* RB_PORTMAP_H */
