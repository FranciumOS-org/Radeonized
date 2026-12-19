/* rb_fields.h - 3bnd-bp: -rbgpudalfields. Pure logic, shared by the plugin and
 * hosttest (tools/hosttest/fields_test.c).
 *
 * Apple's DAL is built for DCN 3.0.2. The chip is DCN 3.1.2. Register addresses
 * are remapped (rb_dcn_remap.h), but the field layouts were never translated.
 * Proven on boot 3bnd-bo: ODM1_OPTC_DATA_SOURCE_SELECT reads 0x00ff0100, which
 * is the DAL's 3.0.2 SEG0_SRC_SEL = 1 (mask 0xf00) written into 3.1.2 bits that
 * mean something else. OPTC1 has no source and underflows.
 * tools/re/fields.py gives the full comparison. Only these registers are moved
 * here, the ones that are both in the pipe 1..3 allow list and have a moved
 * field that changes a value's position or width:
 *
 *   ODMn_OPTC_DATA_SOURCE_SELECT, n = 1..3 (dwords 0x4f9b, 0x4fab, 0x4fbb)
 *     NUM_OF_OUTPUT_SEGMENT  3.0.2 0xc@2    -> 3.1.2 0x300@8
 *     OPTC_SEG0_SRC_SEL      3.0.2 0xf00@8  -> 3.1.2 0xf0000@16
 *     OPTC_SEG1_SRC_SEL      3.0.2 0xf000@12 -> 3.1.2 0xf00000@20
 *     OPTC_SEG2_SRC_SEL      3.0.2 0xf0000@16 -> 3.1.2 0xf000000@24
 *     OPTC_SEG3_SRC_SEL      3.0.2 0xf00000@20 -> 3.1.2 0xf0000000@28
 *     OPTC_NUM_OF_INPUT_SEGMENT (0x3) is the same in both and is not listed.
 *   HUBPRETn_HUBPRET_CONTROL, n = 1..3 (dwords 0x3c08, 0x3ce4, 0x3dc0)
 *     DET_BUF_PLANE1_BASE_ADDRESS  3.0.2 0xfff@0    -> 3.1.2 0x1ff0@4
 *       (12 bits into a 9-bit field: a value above 0x1ff loses its top bits)
 *     PACK_3TO2_ELEMENT_DISABLE    3.0.2 0x1000@12  -> 3.1.2 0x8000@15
 *   Not translated: OTG_OUT_MUX (OTGn_OTG_CONTROL, bit 20). The position is the
 *   same and the 3.1.2 field is wider (2 bits, values 0 and 1 are identical), so
 *   a bit-for-bit pass-through is already the translation.
 *
 * Pipe 0 is never a target (ODM0 0x4f8b and HUBPRET0 0x3b2c are not in the table).
 *
 * The translation keeps the bits no moved field covers. For one register:
 *   U   = every mask of every moved field, in both layouts
 *   out = (in & ~U) | (each moved field taken from the source layout and placed
 *                      at its position in the destination layout)
 * The same function runs both ways; only the source and destination swap.
 *
 * Which hooks call it (src/plugin/kern_start.cpp):
 *   writes: hooked_dal_w2_2ph only, 3.0.2 -> 3.1.2.
 *   reads:  hooked_dal_rvr and hooked_dal_hwr_2pj, 3.1.2 -> 3.0.2.
 * The 4-arg writeReg32 is a read-modify-write that tail-calls the raw read
 * (hwReadReg32) and the 2-arg writer, so it merges in the DAL's 3.0.2 layout and
 * is translated once, in the 2-arg writer. The atom wrappers tail-call the same
 * raw accessors (journal 3bnd-w, "Duplicate cause, verified by
 * disassembly"), so they are not translated again. A REG_UPDATE is a raw read
 * plus a raw write, so both directions cover it.
 *
 * The hooks never block. The state is plain integers; the plugin stages the
 * counters for the diag (rule: hooks only stage).
 */
#ifndef RB_FIELDS_H
#define RB_FIELDS_H

#include <stdint.h>

#define RB_FLD_ODM1_DW     0x4f9bu   /* ODM1_OPTC_DATA_SOURCE_SELECT, BASE_IDX 2 */
#define RB_FLD_ODM2_DW     0x4fabu   /* ODM2_OPTC_DATA_SOURCE_SELECT */
#define RB_FLD_ODM3_DW     0x4fbbu   /* ODM3_OPTC_DATA_SOURCE_SELECT */
#define RB_FLD_HUBPRET1_DW 0x3c08u   /* HUBPRET1_HUBPRET_CONTROL, BASE_IDX 2 */
#define RB_FLD_HUBPRET2_DW 0x3ce4u   /* HUBPRET2_HUBPRET_CONTROL */
#define RB_FLD_HUBPRET3_DW 0x3dc0u   /* HUBPRET3_HUBPRET_CONTROL */

#define RB_FLD_KIND_NONE   0u
#define RB_FLD_KIND_ODM    1u
#define RB_FLD_KIND_HUBPRET 2u

/* One moved field: its mask and shift in the 3.0.2 layout (from) and in the
 * 3.1.2 layout (to). */
typedef struct {
    uint32_t from_mask;
    uint32_t from_sh;
    uint32_t to_mask;
    uint32_t to_sh;
} rb_fld_move_t;

static const rb_fld_move_t rb_fld_odm_moves[] = {
    { 0x0000000cu,  2, 0x00000300u,  8 },   /* OPTC_NUM_OF_OUTPUT_SEGMENT */
    { 0x00000f00u,  8, 0x000f0000u, 16 },   /* OPTC_SEG0_SRC_SEL */
    { 0x0000f000u, 12, 0x00f00000u, 20 },   /* OPTC_SEG1_SRC_SEL */
    { 0x000f0000u, 16, 0x0f000000u, 24 },   /* OPTC_SEG2_SRC_SEL */
    { 0x00f00000u, 20, 0xf0000000u, 28 },   /* OPTC_SEG3_SRC_SEL */
};

static const rb_fld_move_t rb_fld_hubpret_moves[] = {
    { 0x00000fffu,  0, 0x00001ff0u,  4 },   /* DET_BUF_PLANE1_BASE_ADDRESS */
    { 0x00001000u, 12, 0x00008000u, 15 },   /* PACK_3TO2_ELEMENT_DISABLE */
};

#define RB_FLD_ODM_N     (sizeof(rb_fld_odm_moves) / sizeof(rb_fld_odm_moves[0]))
#define RB_FLD_HUBPRET_N (sizeof(rb_fld_hubpret_moves) / sizeof(rb_fld_hubpret_moves[0]))

typedef struct {
    uint32_t armed;      /* 1 when -rbgpudalfields is in effect */
    uint32_t wr;         /* writes translated 3.0.2 -> 3.1.2 */
    uint32_t rd;         /* reads translated 3.1.2 -> 3.0.2 */
    uint32_t last_reg;   /* dword of the last translated access */
    uint32_t last_in;    /* the value before translation */
    uint32_t last_out;   /* the value after translation */
} rb_fields_t;

/* The dword an access goes to. byte_enc is 1 for byte-addressed accesses, where the
 * address is a byte offset and must be dword aligned. A misaligned byte address
 * returns 0xffffffff, which is never a target. */
static inline uint32_t rb_fields_dword(uint32_t reg, int byte_enc)
{
    if (!byte_enc)
        return reg;
    if ((reg & 3u) != 0u)
        return 0xffffffffu;
    return reg >> 2;
}

/* Which translation a dword needs. Pipe 0 is not in the table, so its dwords
 * return RB_FLD_KIND_NONE. */
static inline uint32_t rb_fields_kind(uint32_t dw)
{
    switch (dw) {
    case RB_FLD_ODM1_DW:
    case RB_FLD_ODM2_DW:
    case RB_FLD_ODM3_DW:
        return RB_FLD_KIND_ODM;
    case RB_FLD_HUBPRET1_DW:
    case RB_FLD_HUBPRET2_DW:
    case RB_FLD_HUBPRET3_DW:
        return RB_FLD_KIND_HUBPRET;
    default:
        return RB_FLD_KIND_NONE;
    }
}

static inline uint32_t rb_fld_apply(const rb_fld_move_t *mv, uint32_t n, uint32_t in, int to_new)
{
    uint32_t U = 0u, out = 0u, v, i;

    for (i = 0u; i < n; i++)
        U |= mv[i].from_mask | mv[i].to_mask;
    for (i = 0u; i < n; i++) {
        if (to_new) {
            v = (in & mv[i].from_mask) >> mv[i].from_sh;
            out |= (v << mv[i].to_sh) & mv[i].to_mask;
        } else {
            v = (in & mv[i].to_mask) >> mv[i].to_sh;
            out |= (v << mv[i].from_sh) & mv[i].from_mask;
        }
    }
    return (in & ~U) | out;
}

/* The value the chip sees for `val`, a 3.0.2 value the DAL writes to `dw`. */
static inline uint32_t rb_fields_wr(rb_fields_t *st, uint32_t dw, uint32_t val)
{
    uint32_t kind, out;

    if (!st || st->armed == 0u)
        return val;
    kind = rb_fields_kind(dw);
    if (kind == RB_FLD_KIND_NONE)
        return val;
    out = (kind == RB_FLD_KIND_ODM)
              ? rb_fld_apply(rb_fld_odm_moves, (uint32_t)RB_FLD_ODM_N, val, 1)
              : rb_fld_apply(rb_fld_hubpret_moves, (uint32_t)RB_FLD_HUBPRET_N, val, 1);
    st->wr++;
    st->last_reg = dw;
    st->last_in = val;
    st->last_out = out;
    return out;
}

/* The value the DAL sees for `val`, the chip's 3.1.2 value read from `dw`. */
static inline uint32_t rb_fields_rd(rb_fields_t *st, uint32_t dw, uint32_t val)
{
    uint32_t kind, out;

    if (!st || st->armed == 0u)
        return val;
    kind = rb_fields_kind(dw);
    if (kind == RB_FLD_KIND_NONE)
        return val;
    out = (kind == RB_FLD_KIND_ODM)
              ? rb_fld_apply(rb_fld_odm_moves, (uint32_t)RB_FLD_ODM_N, val, 0)
              : rb_fld_apply(rb_fld_hubpret_moves, (uint32_t)RB_FLD_HUBPRET_N, val, 0);
    st->rd++;
    st->last_reg = dw;
    st->last_in = val;
    st->last_out = out;
    return out;
}

#endif /* RB_FIELDS_H */
