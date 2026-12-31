/* SPDX-License-Identifier: MIT */
/* rb_poke.h - 3dpk: -rbgpudalpoke, a runtime read/write dial on the live DCN 3.1.2
 * register space. Pure policy. The plugin (src/plugin/kern_start.cpp, from
 * RembrandtGPUPeer setProperties) and tools/rbpoke.m share the packed argument;
 * tools/hosttest/poke_test.c tests every decision here.
 *
 * WHY. Every display experiment so far cost a restart to change one register. This
 * dial reads and writes one dword on the running chip, so a try needs no reboot.
 *
 * ARMING. -rbgpudalpoke, and only with the pipe arm live (-rbgpudalpipe, which
 * needs the DIG2 route and rbgpudalenc=). Exact boot-arg match (rule 30). Not
 * armed on a stock boot.
 *
 * THE ARGUMENT. One 64-bit number, set as the RBGPUPoke property:
 *     bits  0..7   op      1 = read, 2 = write
 *     bits  8..31  dw      absolute BAR5 dword (below 0x20000, so 18 bits are used)
 *     bits 32..63  value   write value; must be 0 on a read
 * Any other op refuses. There are no spare bits.
 *
 * ACCESS. The same path the pipe snapshot reads (rb_dmub_arg on the DAL object,
 * the original accessor). Writes use the original write accessor, not the DAL hook
 * path, so the DAL's own filters never see them. Performed from setProperties,
 * never from a hook (3bnd-af).
 *
 * POLICY (order is the refusal order; each refusal is a distinct code, rule 14):
 *   R1 disarmed                       -> DISARMED
 *   R2 op not 1 or 2                  -> OP_BAD
 *   R3 dw zero or outside BAR5        -> DW_BAD
 *   R4 dw in the DPCS wedge band      -> WEDGE  (rb_dpg_in_wedge)
 *   R5 dw is AUX, *_INDEX, *_DATA     -> IO     (rb_poke_io_tbl, reads and writes)
 *   R6 read: dw in none of the pipe, DIG2/DP2, RBPipe1Snap or 3bu read table -> NOT_LISTED
 *   R7 write: dw not in the pipe, DIG2/DP2 or write table (DET1, COMPBUF, and the 3bnv
 *      display-hub GART context 0 dwords 0x3a19..0x3a1f) -> NOT_LISTED
 *   R8 write to display instance 0 (PHY0, DIG0, DP0, DOMAIN0, pipe 0) -> INST0
 *   R9 read with a nonzero value field -> READ_VAL
 *   R10 no live DAL object            -> NO_LIVE
 * Reads of the instance-0 registers in the RBPipe1Snap list stay allowed: the
 * snapshot reads them already and they are read-only.
 */
#ifndef RB_POKE_H
#define RB_POKE_H

#include <stdint.h>

#include "rb_dalwrite.h"    /* rb_dig2_allowed, rb_pipe_allowed */
#include "rb_mmhub.h"   /* 3bnd-im: MMHUB read list */
#include "rb_pipesnap.h"    /* rb_pipesnap_tbl, rb_dpg_in_wedge */
#include "rb_poke_tbl.h"    /* rb_poke_inst0_tbl, rb_poke_io_tbl */

#define RB_POKE_OP_READ    1u
#define RB_POKE_OP_WRITE   2u
#define RB_POKE_DW_SHIFT   8u
#define RB_POKE_VAL_SHIFT  32u
#define RB_POKE_OP_MASK    0xffull
#define RB_POKE_DW_MASK    0xffffffull

#define RB_POKE_V_UNSET      0u
#define RB_POKE_V_DISARMED   1u
#define RB_POKE_V_OP_BAD     2u
#define RB_POKE_V_DW_BAD     3u
#define RB_POKE_V_WEDGE      4u
#define RB_POKE_V_IO         5u
#define RB_POKE_V_NOT_LISTED 6u
#define RB_POKE_V_INST0      7u
#define RB_POKE_V_READ_VAL   8u
#define RB_POKE_V_NO_LIVE    9u
#define RB_POKE_V_READ_OK    10u
#define RB_POKE_V_WRITE_OK   11u

static inline uint64_t rb_poke_pack(uint32_t op, uint32_t dw, uint32_t val)
{
    return ((uint64_t)op & RB_POKE_OP_MASK) |
           (((uint64_t)dw & RB_POKE_DW_MASK) << RB_POKE_DW_SHIFT) |
           ((uint64_t)val << RB_POKE_VAL_SHIFT);
}

static inline void rb_poke_unpack(uint64_t arg, uint32_t *op, uint32_t *dw,
                                  uint32_t *val)
{
    if (op)  { *op  = (uint32_t)(arg & RB_POKE_OP_MASK); }
    if (dw)  { *dw  = (uint32_t)((arg >> RB_POKE_DW_SHIFT) & RB_POKE_DW_MASK); }
    if (val) { *val = (uint32_t)(arg >> RB_POKE_VAL_SHIFT); }
}

/* 1 if dw is one of the RBPipe1Snap entries (rb_pipesnap_tbl). */
static inline int rb_poke_snap_listed(uint32_t dw)
{
    uint32_t i;
    for (i = 0u; i < RB_PIPESNAP_N; i++) {
        if (rb_pipesnap_tbl[i].dw == dw)
            return 1;
    }
    return 0;
}

/* Linear membership in a dword table of n entries. */
static inline int rb_poke_in_tbl(const uint32_t *tbl, uint32_t n, uint32_t dw)
{
    uint32_t i;
    if (!tbl)
        return 0;
    for (i = 0u; i < n; i++) {
        if (tbl[i] == dw)
            return 1;
    }
    return 0;
}

static inline int rb_poke_is_io(uint32_t dw)
{
    return rb_poke_in_tbl(rb_poke_io_tbl, RB_POKE_IO_COUNT, dw);
}

static inline int rb_poke_is_inst0(uint32_t dw)
{
    return rb_poke_in_tbl(rb_poke_inst0_tbl, RB_POKE_INST0_COUNT, dw);
}

/* The write set: the pipe and DIG2/DP2 lists, the same two the DAL path uses, plus
 * the write table (DCHUBBUB_DET1_CTRL, DCHUBBUB_COMPBUF_CTRL, and 3bnv the seven
 * DCN_VM_CONTEXT0 dwords). Pipe 0 is in none of them: rb_poke_wr_tbl holds no
 * instance-0 dword (hosttest T4, T5). GCVM_CONTEXT0 is read-only (GC_RD). */
static inline int rb_poke_write_listed(uint32_t dw)
{
    return (rb_dig2_allowed(dw) || rb_pipe_allowed(dw) ||
            rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, dw)) ? 1 : 0;
}

/* 3bnd-fs: the interrupt ring, READ ONLY. OSSSYS seg0 0x10A0 (this chip's IP
 * discovery) + osssys_5_0_0_offset.h: RB_CNTL, RB_BASE, BASE_HI, RPTR, WPTR,
 * WPTR_ADDR_HI, WPTR_ADDR_LO, DOORBELL_RPTR (0x1120..0x1127), IH_CNTL 0x1160,
 * IH_STATUS 0x1162, IH_CHICKEN 0x122c (0x122d on this OSSSYS). */
static inline int rb_poke_ih_listed(uint32_t dw)
{
    return ((dw >= 0x1120u && dw <= 0x1127u) || dw == 0x1160u ||
            dw == 0x1162u || dw == 0x122cu || dw == 0x122du) ? 1 : 0;
}

/* The read set: the write set, the RBPipe1Snap list, and the 3bu read-only table
 * (pipe-0 HUBP/MPCC/CNVC/DSCL, DCHUBBUB_DET0..3, COMPBUF, ARB watermark, DCN_VM) and
 * the graphics hub GCVM_CONTEXT0 dwords (poke_gen GC_RD, 3bnv). */
static inline int rb_poke_read_listed(uint32_t dw)
{
    return (rb_poke_write_listed(dw) || rb_poke_snap_listed(dw) ||
            rb_poke_ih_listed(dw) || rb_mmhub_rd_listed(dw) ||
            rb_poke_in_tbl(rb_poke_rd_tbl, RB_POKE_RD_COUNT, dw)) ? 1 : 0;
}

/* The decision. `arg` is the packed argument. `armed` and `live` are the plugin's
 * state. Writes the unpacked fields to *op_o, *dw_o, *val_o when given. */
static inline uint32_t rb_poke_plan(uint64_t arg, int armed, int live,
                                    uint32_t *op_o, uint32_t *dw_o, uint32_t *val_o)
{
    uint32_t op, dw, val;

    rb_poke_unpack(arg, &op, &dw, &val);
    if (op_o) { *op_o = op; }
    if (dw_o) { *dw_o = dw; }
    if (val_o) { *val_o = val; }

    if (!armed)
        return RB_POKE_V_DISARMED;
    if (op != RB_POKE_OP_READ && op != RB_POKE_OP_WRITE)
        return RB_POKE_V_OP_BAD;
    if (dw == 0u || dw >= 0x20000u)
        return RB_POKE_V_DW_BAD;
    if (rb_dpg_in_wedge(dw))
        return RB_POKE_V_WEDGE;
    if (rb_poke_is_io(dw))
        return RB_POKE_V_IO;

    if (op == RB_POKE_OP_READ) {
        if (val != 0u)
            return RB_POKE_V_READ_VAL;
        if (!rb_poke_read_listed(dw))
            return RB_POKE_V_NOT_LISTED;
    } else {
        if (!rb_poke_write_listed(dw))
            return RB_POKE_V_NOT_LISTED;
        if (rb_poke_is_inst0(dw))
            return RB_POKE_V_INST0;
    }
    if (!live)
        return RB_POKE_V_NO_LIVE;
    return (op == RB_POKE_OP_READ) ? RB_POKE_V_READ_OK : RB_POKE_V_WRITE_OK;
}

/* 1 when the verdict lets the plugin make the access. */
static inline int rb_poke_accepted(uint32_t v)
{
    return (v == RB_POKE_V_READ_OK || v == RB_POKE_V_WRITE_OK) ? 1 : 0;
}

#endif /* RB_POKE_H */
