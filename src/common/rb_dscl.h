/* SPDX-License-Identifier: MIT */
/* B3: pure DPP DSCL plan for the first scaled detailed-timing tier.
 *
 * Linux v6.6 sources (read from the real tree, not remembered):
 *   - core/dc_resource.c calculate_scaling_ratios()/calculate_init_and_vp()
 *   - dcn30/dcn30_dpp.c dpp3_get_optimal_number_of_taps()
 *   - dcn20/dcn20_dpp.c dscl2_calc_lb_num_partitions()
 *   - dcn10/dcn10_dpp_dscl.c dpp1_dscl_find_lb_memory_config()
 *   - dce/dce_scl_filters.c get_filter_4tap_64p()/get_filter_3tap_64p()
 *
 * Only the _116 filter tables (1.0 <= ratio < 4/3) are carried. A plan
 * outside that range is refused with its own code rather than silently
 * programming a table that is not this one. No IOKit, no register I/O.
 */
#ifndef RB_DSCL_H
#define RB_DSCL_H

#include <stddef.h>
#include <stdint.h>

#define RB_DSCL_MAX_W 5120u
#define RB_DSCL_MAX_H 3200u
#define RB_DSCL_MAX_RATIO_Q19 (4u << 19)
#define RB_DSCL_FLAG_VALID 0x1u
#define RB_DSCL_STRIDE_ALIGN_BYTES 512u
#define RB_DSCL_STRIDE_ALIGN_PX (RB_DSCL_STRIDE_ALIGN_BYTES / 4u)

/* 3bnd-il: padded backing-store stride for scaled modes. 2880 px rounds up
 * to 2944 px (11776 B, 512 B aligned); already aligned widths are unchanged
 * (3200 px -> 3200 px, 12800 B). */
static inline uint32_t rb_dscl_aligned_stride_px(uint32_t width)
{
    if (width == 0u) {
        return 0u;
    }
    return ((width + RB_DSCL_STRIDE_ALIGN_PX - 1u) /
            RB_DSCL_STRIDE_ALIGN_PX) * RB_DSCL_STRIDE_ALIGN_PX;
}

static inline uint32_t rb_dscl_aligned_bytes_per_row(uint32_t width)
{
    return rb_dscl_aligned_stride_px(width) * 4u;
}

enum rb_dscl_lb_config {
    RB_DSCL_LB_0 = 0,
    RB_DSCL_LB_1 = 1,
    RB_DSCL_LB_2 = 2,
    RB_DSCL_LB_3 = 3
};

enum rb_dscl_err {
    RB_DSCL_OK = 0,
    RB_DSCL_E_ARGS = 1,
    RB_DSCL_E_RANGE = 2,
    RB_DSCL_E_RATIO = 3,
    RB_DSCL_E_TAPS = 4,
    RB_DSCL_E_LB = 5,
    RB_DSCL_E_TABLE = 6
};

#define RB_DSCL_LINUX_PHASES 33u
#define RB_DSCL_COEF_4TAP_LEN (RB_DSCL_LINUX_PHASES * 4u)
#define RB_DSCL_COEF_3TAP_LEN (RB_DSCL_LINUX_PHASES * 3u)

struct rb_dscl_plan {
    uint32_t src_w, src_h;       /* backing store (scaled) */
    uint32_t dst_w, dst_h;       /* native scanout raster */
    uint32_t h_ratio_q19, v_ratio_q19;
    uint32_t h_init_q19, v_init_q19;
    uint32_t h_taps, v_taps;
    uint32_t lb_config;
    uint32_t flags;
    uint32_t why;
    uint32_t allow_unverified;
};

/* dc_fixpt_from_fraction() + truncate(19) + dc_fixpt_u3d19(). */
static inline uint32_t rb_dscl_fixpt_u3d19(uint32_t numerator,
                                           uint32_t denominator)
{
    uint64_t integer_part;
    uint64_t remainder;
    uint64_t fraction;
    uint64_t value;
    unsigned i;

    if (denominator == 0) {
        return 0;
    }
    integer_part = numerator / denominator;
    remainder = numerator % denominator;
    fraction = 0;
    for (i = 0; i < 32; i++) {
        remainder <<= 1;
        fraction <<= 1;
        if (remainder >= denominator) {
            fraction |= 1;
            remainder -= denominator;
        }
    }
    if ((remainder << 1) >= denominator) {
        fraction++;
    }
    value = (integer_part << 32) + fraction;
    return (uint32_t)((value >> 13) & 0x3fffffu);
}

static inline uint32_t rb_dscl_ceil_q19(uint32_t q19)
{
    return (q19 + (1u << 19) - 1u) >> 19;
}

static inline uint32_t rb_dscl_linux_taps(uint32_t q19, int vertical)
{
    const uint32_t ceiling = rb_dscl_ceil_q19(q19);

    if (ceiling > 1) {
        uint32_t taps = vertical ? rb_dscl_ceil_q19(q19 << 1)
                                 : 2 * ceiling;
        return taps > 8 ? 8 : taps;
    }
    return 4;
}

static inline int rb_dscl_h_taps_ok(uint32_t taps)
{
    return taps == 1 || (taps >= 2 && taps <= 8 && (taps & 1u) == 0);
}

static inline int rb_dscl_v_taps_ok(uint32_t taps)
{
    return taps >= 1 && taps <= 8;
}

static inline uint32_t rb_dscl_linux_init_q19(uint32_t ratio_q19,
                                              uint32_t taps)
{
    return (ratio_q19 + ((taps + 1u) << 19)) >> 1;
}

static inline uint32_t rb_dscl_linux_viewport_width(uint32_t ratio_q19,
                                                    uint32_t recout_w)
{
    return (uint32_t)(((uint64_t)ratio_q19 * recout_w +
                       ((1u << 19) - 1u)) >> 19);
}

static inline uint32_t rb_dscl_lb_num_partitions(uint32_t line_size,
                                                 uint32_t lb_config)
{
    uint32_t memory_size;
    uint32_t memory_line_size;
    uint32_t partitions;

    if (line_size == 0) {
        line_size = 1;
    }
    memory_line_size = (line_size + 5) / 6;
    if (memory_line_size == 0) {
        memory_line_size = 1;
    }
    if (lb_config == RB_DSCL_LB_1) {
        memory_size = 970;
    } else if (lb_config == RB_DSCL_LB_2) {
        memory_size = 1290;
    } else if (lb_config == RB_DSCL_LB_3) {
        memory_size = 970 + 1290 + 484 + 484 + 484;
    } else {
        memory_size = 970 + 1290 + 484;
    }
    partitions = memory_size / memory_line_size;
    if (partitions > 64) {
        partitions = 64;
    }
    return partitions;
}

static inline int rb_dscl_lb_conf_valid(uint32_t ceil_vratio,
                                        uint32_t num_partitions,
                                        uint32_t vtaps)
{
    if (ceil_vratio > 2) {
        return vtaps <= num_partitions - ceil_vratio + 2;
    }
    return vtaps <= num_partitions;
}

/* dce/dce_scl_filters.c:495-529, filter_4tap_64p_116[132], Linux v6.6. */
static const uint16_t rb_dscl_coef_4tap_116[RB_DSCL_COEF_4TAP_LEN] = {
    0x01A8, 0x0CB4, 0x01A4, 0x0000,
    0x017C, 0x0CB8, 0x01D0, 0x3FFC,
    0x0158, 0x0CB8, 0x01F8, 0x3FF8,
    0x0130, 0x0CB4, 0x0228, 0x3FF4,
    0x0110, 0x0CB0, 0x0254, 0x3FEC,
    0x00EC, 0x0CA8, 0x0284, 0x3FE8,
    0x00CC, 0x0C9C, 0x02B4, 0x3FE4,
    0x00AC, 0x0C90, 0x02E8, 0x3FDC,
    0x0090, 0x0C80, 0x031C, 0x3FD4,
    0x0070, 0x0C70, 0x0350, 0x3FD0,
    0x0058, 0x0C5C, 0x0384, 0x3FC8,
    0x003C, 0x0C48, 0x03BC, 0x3FC0,
    0x0024, 0x0C2C, 0x03F4, 0x3FBC,
    0x0010, 0x0C10, 0x042C, 0x3FB4,
    0x3FFC, 0x0BF4, 0x0464, 0x3FAC,
    0x3FE8, 0x0BD4, 0x04A0, 0x3FA4,
    0x3FD8, 0x0BAC, 0x04DC, 0x3FA0,
    0x3FC4, 0x0B8C, 0x0518, 0x3F98,
    0x3FB4, 0x0B68, 0x0554, 0x3F90,
    0x3FA8, 0x0B40, 0x0590, 0x3F88,
    0x3F9C, 0x0B14, 0x05CC, 0x3F84,
    0x3F90, 0x0AEC, 0x0608, 0x3F7C,
    0x3F84, 0x0ABC, 0x0648, 0x3F78,
    0x3F7C, 0x0A90, 0x0684, 0x3F70,
    0x3F70, 0x0A60, 0x06C4, 0x3F6C,
    0x3F6C, 0x0A2C, 0x0700, 0x3F68,
    0x3F64, 0x09F8, 0x0740, 0x3F64,
    0x3F60, 0x09C4, 0x077C, 0x3F60,
    0x3F5C, 0x098C, 0x07BC, 0x3F5C,
    0x3F58, 0x0958, 0x07F8, 0x3F58,
    0x3F58, 0x091C, 0x0834, 0x3F58,
    0x3F54, 0x08E4, 0x0870, 0x3F58,
    0x3F54, 0x08AC, 0x08AC, 0x3F54
};

/* dce/dce_scl_filters.c:315-348, filter_3tap_64p_116[99], Linux v6.6. */
static const uint16_t rb_dscl_coef_3tap_116[RB_DSCL_COEF_3TAP_LEN] = {
    0x0804, 0x07FC, 0x0000,
    0x07C0, 0x0844, 0x3FFC,
    0x0780, 0x0888, 0x3FF8,
    0x0740, 0x08D0, 0x3FF0,
    0x0700, 0x0914, 0x3FEC,
    0x06C0, 0x0958, 0x3FE8,
    0x0684, 0x0998, 0x3FE4,
    0x0644, 0x09DC, 0x3FE0,
    0x0604, 0x0A1C, 0x3FE0,
    0x05C4, 0x0A5C, 0x3FE0,
    0x0588, 0x0A9C, 0x3FDC,
    0x0548, 0x0ADC, 0x3FDC,
    0x050C, 0x0B14, 0x3FE0,
    0x04CC, 0x0B54, 0x3FE0,
    0x0490, 0x0B8C, 0x3FE4,
    0x0458, 0x0BC0, 0x3FE8,
    0x041C, 0x0BF4, 0x3FF0,
    0x03E0, 0x0C28, 0x3FF8,
    0x03A8, 0x0C58, 0x0000,
    0x0374, 0x0C88, 0x0004,
    0x0340, 0x0CB0, 0x0010,
    0x0308, 0x0CD8, 0x0020,
    0x02D8, 0x0CFC, 0x002C,
    0x02A0, 0x0D20, 0x0040,
    0x0274, 0x0D3C, 0x0050,
    0x0244, 0x0D58, 0x0064,
    0x0214, 0x0D70, 0x007C,
    0x01E8, 0x0D84, 0x0094,
    0x01C0, 0x0D94, 0x00AC,
    0x0198, 0x0DA0, 0x00C8,
    0x0170, 0x0DAC, 0x00E4,
    0x014C, 0x0DB0, 0x0104,
    0x0128, 0x0DB4, 0x0124
};

static inline const uint16_t *rb_dscl_linux_coef_4tap(uint32_t ratio_q19)
{
    const uint32_t four_thirds = rb_dscl_fixpt_u3d19(4, 3);

    if (ratio_q19 < (1u << 19) || ratio_q19 >= four_thirds) {
        return NULL;
    }
    return rb_dscl_coef_4tap_116;
}

static inline const uint16_t *rb_dscl_linux_coef_3tap(uint32_t ratio_q19)
{
    const uint32_t four_thirds = rb_dscl_fixpt_u3d19(4, 3);

    if (ratio_q19 < (1u << 19) || ratio_q19 >= four_thirds) {
        return NULL;
    }
    return rb_dscl_coef_3tap_116;
}

/* 3bnd-ig: only the verified 5:4 ratio is accepted by default. The
 * diagnostic 1440x900 tier is exact 9:8 and is accepted only when the
 * caller passes allow_unverified. */
static inline int rb_dscl_ratio_allowed(uint32_t src_w, uint32_t src_h,
                                        uint32_t dst_w, uint32_t dst_h,
                                        int allow_unverified)
{
    if ((uint64_t)src_w * 4ull == (uint64_t)dst_w * 5ull &&
        (uint64_t)src_h * 4ull == (uint64_t)dst_h * 5ull) {
        return 1;
    }
    if (allow_unverified &&
        (uint64_t)src_w * 8ull == (uint64_t)dst_w * 9ull &&
        (uint64_t)src_h * 8ull == (uint64_t)dst_h * 9ull) {
        return 1;
    }
    return 0;
}

/* Build a Linux-direction plan (src/dst). Writes *out only on success. */
static inline int rb_dscl_plan_build_opt(uint32_t src_w, uint32_t src_h,
                                         uint32_t dst_w, uint32_t dst_h,
                                         int allow_unverified,
                                         struct rb_dscl_plan *out)
{
    struct rb_dscl_plan plan;
    uint32_t ceil_vratio;
    uint32_t viewport_w;
    uint32_t line_size;
    uint32_t lb_config = RB_DSCL_LB_0;
    uint32_t num_partitions;
    int found = 0;

    if (!out) {
        return RB_DSCL_E_ARGS;
    }
    if (src_w == 0 || src_h == 0 || dst_w == 0 || dst_h == 0) {
        return RB_DSCL_E_ARGS;
    }
    if (src_w > RB_DSCL_MAX_W || src_h > RB_DSCL_MAX_H ||
        dst_w > RB_DSCL_MAX_W || dst_h > RB_DSCL_MAX_H) {
        return RB_DSCL_E_RANGE;
    }
    if (src_w <= dst_w || src_h <= dst_h) {
        return RB_DSCL_E_RATIO;
    }
    if ((uint64_t)src_w > 4ull * dst_w ||
        (uint64_t)src_h > 4ull * dst_h) {
        return RB_DSCL_E_RATIO;
    }
    if (!rb_dscl_ratio_allowed(src_w, src_h, dst_w, dst_h,
                               allow_unverified)) {
        return RB_DSCL_E_TABLE;
    }

    {
        const int verified =
            ((uint64_t)src_w * 4ull == (uint64_t)dst_w * 5ull &&
             (uint64_t)src_h * 4ull == (uint64_t)dst_h * 5ull);
        plan.allow_unverified = (allow_unverified && !verified) ? 1u : 0u;
    }
    plan.src_w = src_w;
    plan.src_h = src_h;
    plan.dst_w = dst_w;
    plan.dst_h = dst_h;
    plan.h_ratio_q19 = rb_dscl_fixpt_u3d19(src_w, dst_w);
    plan.v_ratio_q19 = rb_dscl_fixpt_u3d19(src_h, dst_h);
    if (plan.h_ratio_q19 == RB_DSCL_MAX_RATIO_Q19) {
        plan.h_ratio_q19--;
    }
    if (plan.v_ratio_q19 == RB_DSCL_MAX_RATIO_Q19) {
        plan.v_ratio_q19--;
    }
    if (!rb_dscl_linux_coef_4tap(plan.h_ratio_q19) ||
        !rb_dscl_linux_coef_3tap(plan.v_ratio_q19)) {
        return RB_DSCL_E_TABLE;
    }

    plan.h_taps = rb_dscl_linux_taps(plan.h_ratio_q19, 0);
    plan.v_taps = rb_dscl_linux_taps(plan.v_ratio_q19, 1);
    if (!rb_dscl_h_taps_ok(plan.h_taps) ||
        !rb_dscl_v_taps_ok(plan.v_taps)) {
        return RB_DSCL_E_TAPS;
    }
    if (plan.h_taps != 4u || plan.v_taps != 3u) {
        return RB_DSCL_E_TAPS;
    }

    ceil_vratio = rb_dscl_ceil_q19(plan.v_ratio_q19);
    viewport_w = rb_dscl_linux_viewport_width(plan.h_ratio_q19, dst_w);
    line_size = viewport_w < dst_w ? viewport_w : dst_w;
    for (unsigned i = 0; i < 3; i++) {
        static const uint32_t order[3] = {
            RB_DSCL_LB_1, RB_DSCL_LB_2, RB_DSCL_LB_0
        };
        lb_config = order[i];
        num_partitions = rb_dscl_lb_num_partitions(line_size, lb_config);
        if (rb_dscl_lb_conf_valid(ceil_vratio, num_partitions,
                                  plan.v_taps)) {
            found = 1;
            break;
        }
    }
    if (!found) {
        return RB_DSCL_E_LB;
    }
    plan.lb_config = lb_config;
    plan.h_init_q19 = rb_dscl_linux_init_q19(plan.h_ratio_q19,
                                             plan.h_taps);
    plan.v_init_q19 = rb_dscl_linux_init_q19(plan.v_ratio_q19,
                                             plan.v_taps);
    plan.flags = RB_DSCL_FLAG_VALID;
    plan.why = RB_DSCL_OK;

    *out = plan;
    return RB_DSCL_OK;
}

static inline int rb_dscl_plan_build(uint32_t src_w, uint32_t src_h,
                                     uint32_t dst_w, uint32_t dst_h,
                                     struct rb_dscl_plan *out)
{
    return rb_dscl_plan_build_opt(src_w, src_h, dst_w, dst_h, 0, out);
}

/* Recompute from the plan's own dimensions; report the first mismatch. */
static inline int rb_dscl_plan_check(const struct rb_dscl_plan *p)
{
    struct rb_dscl_plan rebuilt;
    int why;

    if (!p) {
        return RB_DSCL_E_ARGS;
    }
    if (p->allow_unverified > 1u) {
        return RB_DSCL_E_ARGS;
    }
    why = rb_dscl_plan_build_opt(p->src_w, p->src_h, p->dst_w, p->dst_h,
                                 p->allow_unverified ? 1 : 0, &rebuilt);
    if (why != RB_DSCL_OK) {
        return why;
    }
    if (p->allow_unverified != rebuilt.allow_unverified) {
        return RB_DSCL_E_TABLE;
    }
    if (p->h_ratio_q19 != rebuilt.h_ratio_q19 ||
        p->v_ratio_q19 != rebuilt.v_ratio_q19 ||
        p->h_init_q19 != rebuilt.h_init_q19 ||
        p->v_init_q19 != rebuilt.v_init_q19) {
        return RB_DSCL_E_RATIO;
    }
    if (p->h_taps != rebuilt.h_taps || p->v_taps != rebuilt.v_taps) {
        return RB_DSCL_E_TAPS;
    }
    if (p->lb_config != rebuilt.lb_config) {
        return RB_DSCL_E_LB;
    }
    if ((p->flags & RB_DSCL_FLAG_VALID) == 0) {
        return RB_DSCL_E_ARGS;
    }
    return RB_DSCL_OK;
}

#endif /* RB_DSCL_H */
