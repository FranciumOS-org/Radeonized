/* rb_vahw.h - vcn-p2c: opt-in video property publication gate and constants. */
#ifndef RB_VAHW_H
#define RB_VAHW_H

#include <stdint.h>

#define RB_VAHW_BUNDLE_NAME "AMDRadeonVADriver2"
#define RB_VAHW_CODEC_NAME   "AMDVCN2"
#define RB_VAHW_HEVC_LEVEL   153u

enum {
    RB_VAHW_OK         = 0,
    RB_VAHW_E_TOKEN    = 1,
    RB_VAHW_E_VCNFW    = 2,
    RB_VAHW_E_NO_ACCEL = 3,
    RB_VAHW_E_STOCK    = 4,
    RB_VAHW_E_ALLOC    = 5,
    RB_VAHW_E_SET      = 6,
    RB_VAHW_E_READBACK = 7
};

static inline int rb_vahw_armed(int token_on, int vcnfw_on, int stock)
{
    return token_on == 1 && vcnfw_on == 1 && stock == 0;
}

static inline int rb_vahw_path(int token_on, int vcnfw_on, int stock,
                               int have_accel)
{
    if (token_on != 1) {
        return RB_VAHW_E_TOKEN;
    }
    if (stock) {
        return RB_VAHW_E_STOCK;
    }
    if (vcnfw_on != 1) {
        return RB_VAHW_E_VCNFW;
    }
    if (have_accel != 1) {
        return RB_VAHW_E_NO_ACCEL;
    }
    return RB_VAHW_OK;
}

#endif
