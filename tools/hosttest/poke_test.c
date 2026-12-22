/* 3dpk: the runtime register dial's pure policy (src/common/rb_poke.h).
 *
 * Guards, each with a case that only passes when that guard is present (rule 48):
 *   R1  disarmed refuses              R2  op other than 1 or 2 refuses
 *   R3  dw zero or >= BAR5 refuses    R4  wedge band refuses
 *   R5  AUX / index / data refuses, read and write
 *   R6  read outside the three lists refuses; read of an RBPipe1Snap-only entry passes
 *   R7  write outside the pipe and DIG2 lists refuses
 *   R8  write to instance 0 refuses (the table disjointness invariant below)
 *   R9  read with a value refuses
 *   R10 no live DAL refuses
 *   U1  pack / unpack round-trip, value field is the top 32 bits
 *   T1  both generated tables are strictly sorted and their counts match
 *   T2  the instance-0 table holds no write-listed dword
 *   T3  every IO dword refuses on read and write, including the pipe-listed LUT pairs
 *   T4  (3bu) write table = exactly COMPBUF_CTRL, DET1_CTRL; no instance-0, IO or wedge
 *       dword in it; pipe-0 DET0, HUBP0, MPCC0, VTG0 read passes and write refuses
 *   T5  (3bnv) write table = the 9 entries above; DCN_VM_CONTEXT0 (0x3a19..0x3a1f) writes
 *       pass; DCN_VM_CONTEXT1 and GCVM_CONTEXT0 (graphics hub) writes refuse; GCVM_CONTEXT0
 *       reads pass with value 0 and refuse with a value
 *   BK  break-it (rule 48): the disjointness counter reports a listed dword that is
 *       planted in a fixture table, so a counter that always returns 0 is caught
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_poke.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL poke: %s\n", what); fails++; }
}

static int sorted_strict(const uint32_t *t, uint32_t n) {
    uint32_t i;
    if (!t || n == 0u) return 0;
    for (i = 1u; i < n; i++)
        if (t[i] <= t[i - 1u]) return 0;
    return 1;
}

/* Count entries of tbl that the write set (pipe + DIG2/DP2) also lists. */
static uint32_t write_listed_in(const uint32_t *tbl, uint32_t n) {
    uint32_t i, c = 0u;
    for (i = 0u; i < n; i++)
        if (rb_poke_write_listed(tbl[i])) c++;
    return c;
}

/* A dword the RBPipe1Snap list reads but neither write list holds, not io, not
 * wedge. 0 when none (the test then fails on R6). */
static uint32_t snap_only_dw(void) {
    uint32_t i;
    for (i = 0u; i < RB_PIPESNAP_N; i++) {
        const uint32_t dw = rb_pipesnap_tbl[i].dw;
        if (!rb_poke_write_listed(dw) && !rb_poke_is_io(dw) && !rb_dpg_in_wedge(dw))
            return dw;
    }
    return 0u;
}

int poke_tests(void) {
    const uint64_t RD = rb_poke_pack(RB_POKE_OP_READ, 0x3553u, 0u);   /* DC_IP_REQUEST_CNTL */
    const uint64_t WR = rb_poke_pack(RB_POKE_OP_WRITE, 0x3553u, 0x1u);
    uint32_t op, dw, val, v, snap;

    fails = 0;

    /* R1 */
    v = rb_poke_plan(RD, 0, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_DISARMED, "R1 disarmed read refuses");
    v = rb_poke_plan(WR, 0, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_DISARMED, "R1 disarmed write refuses");

    /* R2 */
    v = rb_poke_plan(rb_poke_pack(0u, 0x3553u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_OP_BAD, "R2 op 0 refuses");
    v = rb_poke_plan(rb_poke_pack(3u, 0x3553u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_OP_BAD, "R2 op 3 refuses");

    /* R3 */
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, 0u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_DW_BAD, "R3 dw 0 refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x20000u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_DW_BAD, "R3 dw 0x20000 (past BAR5) refuses");

    /* R4: 0x5de8 is the first wedge dword (rb_dalphy.h, 0x5de8..0x624e). */
    ck(rb_dpg_in_wedge(0x5de8u) == 1, "R4 positive control: 0x5de8 is in the wedge");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, 0x5de8u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_WEDGE, "R4 wedge read refuses");

    /* R5: DP_AUX0_AUX_CONTROL (0x05410) is in the io table. */
    ck(rb_poke_is_io(0x05410u) == 1, "R5 positive control: DP_AUX0_AUX_CONTROL is io");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, 0x05410u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_IO, "R5 AUX read refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x05410u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_IO, "R5 AUX write refuses");

    /* R6 */
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, 0x0100u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "R6 unlisted read refuses");
    snap = snap_only_dw();
    ck(snap != 0u, "R6 a snapshot-only dword exists (else the case is vacuous)");
    if (snap != 0u) {
        v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, snap, 0u), 1, 1, NULL, NULL, NULL);
        ck(v == RB_POKE_V_READ_OK, "R6 snapshot-only read passes");
        v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, snap, 1u), 1, 1, NULL, NULL, NULL);
        ck(v == RB_POKE_V_NOT_LISTED, "R7 snapshot-only write refuses");
    }

    /* R7: a pipe dword, a DIG2 dword and DC_IP_REQUEST_CNTL are write-listed. */
    v = rb_poke_plan(WR, 1, 1, &op, &dw, &val);
    ck(v == RB_POKE_V_WRITE_OK, "R7 DC_IP_REQUEST_CNTL write passes");
    ck(op == RB_POKE_OP_WRITE && dw == 0x3553u && val == 1u, "U1 unpack gives op, dw, value");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x574bu, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_WRITE_OK, "R7 DIG2_DIG_FE_CNTL write passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x0144u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_WRITE_OK, "R7 OTG1_PIXEL_RATE_CNTL write passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x554bu, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "R8 DIG0_DIG_FE_CNTL write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x3540u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "R8 DOMAIN0_PG_CONFIG write refuses");

    /* R9 */
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, 0x3553u, 5u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_VAL, "R9 read with a value refuses");

    /* R10 */
    v = rb_poke_plan(WR, 1, 0, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NO_LIVE, "R10 write without a live DAL refuses");
    v = rb_poke_plan(RD, 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "R10 read with a live DAL passes");
    ck(rb_poke_accepted(v) == 1 && rb_poke_accepted(RB_POKE_V_NOT_LISTED) == 0,
       "accepted only for READ_OK and WRITE_OK");

    /* U1 */
    {
        const uint64_t a = rb_poke_pack(RB_POKE_OP_WRITE, 0x1ffffu, 0xdeadbeefu);
        uint32_t o2, d2, v2;
        rb_poke_unpack(a, &o2, &d2, &v2);
        ck(o2 == RB_POKE_OP_WRITE && d2 == 0x1ffffu && v2 == 0xdeadbeefu,
           "U1 round-trip keeps op, dw and the full 32-bit value");
        ck((a >> 32) == 0xdeadbeefull, "U1 value field is the top 32 bits");
    }

    /* T1 */
    ck(sorted_strict(rb_poke_inst0_tbl, RB_POKE_INST0_COUNT), "T1 inst0 table sorted");
    ck(sorted_strict(rb_poke_io_tbl, RB_POKE_IO_COUNT), "T1 io table sorted");
    ck(RB_POKE_INST0_COUNT > 0u && RB_POKE_IO_COUNT > 0u, "T1 tables are not empty");

    /* T2: the instance-0 table holds no write-listed dword. */
    ck(write_listed_in(rb_poke_inst0_tbl, RB_POKE_INST0_COUNT) == 0u,
       "T2 no instance-0 dword is write-listed");

    /* T3: every IO dword is refused, read and write, even where the pipe list holds
     * it. 39 of them are: the CM1..3 and MPCC_OGAM1..3 LUT INDEX/DATA pairs and the
     * DSCL1..3 coefficient RAM tap (3dpk finding). The positive control is that the
     * pipe list really holds some of them, so the refusal is exercised. */
    {
        uint32_t i, listed_io = 0u, bad = 0u;
        for (i = 0u; i < RB_POKE_IO_COUNT; i++) {
            const uint32_t d = rb_poke_io_tbl[i];
            if (rb_poke_write_listed(d)) listed_io++;
            if (rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, d, 0u), 1, 1, NULL, NULL, NULL)
                    != RB_POKE_V_IO) bad++;
            if (rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, d, 0u), 1, 1, NULL, NULL, NULL)
                    != RB_POKE_V_IO) bad++;
        }
        ck(listed_io > 0u, "T3 positive control: the pipe list holds IO dwords");
        ck(bad == 0u, "T3 every IO dword refuses on read and on write");
    }

    /* 3bu, T1/T4: the read-only table and the write table. The write table is exactly
     * DCHUBBUB_DET1_CTRL, DCHUBBUB_COMPBUF_CTRL, the seven DCN_VM_CONTEXT0 dwords
     * (3bnv) and HPD2_DC_HPD_INT_CONTROL, 0x53e5 (3bnd-gw): no instance-0 dword, no IO dword, no pipe-0 dword. The read table holds
     * no IO and no wedge dword. */
    ck(sorted_strict(rb_poke_rd_tbl, RB_POKE_RD_COUNT), "T1 read table sorted");
    ck(sorted_strict(rb_poke_wr_tbl, RB_POKE_WR_COUNT), "T1 write table sorted");
    ck(RB_POKE_WR_COUNT == 10u &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, 0x53e5u) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCHUBBUB_COMPBUF_CTRL) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCHUBBUB_DET1_CTRL) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCN_VM_CONTEXT0_CNTL) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCN_VM_CONTEXT0_PAGE_TABLE_BASE_ADDR_HI32) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCN_VM_CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCN_VM_CONTEXT0_PAGE_TABLE_START_ADDR_HI32) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCN_VM_CONTEXT0_PAGE_TABLE_START_ADDR_LO32) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCN_VM_CONTEXT0_PAGE_TABLE_END_ADDR_HI32) &&
       rb_poke_in_tbl(rb_poke_wr_tbl, RB_POKE_WR_COUNT, RB_POKE_DW_DCN_VM_CONTEXT0_PAGE_TABLE_END_ADDR_LO32),
       "T4 write table is exactly COMPBUF_CTRL, DET1_CTRL, the 7 CONTEXT0 dwords and HPD2 control");
    ck(RB_POKE_RD_COUNT > 300u, "T4 read table is populated");
    {
        uint32_t i, bad = 0u;
        for (i = 0u; i < RB_POKE_RD_COUNT; i++)
            if (rb_poke_is_io(rb_poke_rd_tbl[i]) || rb_dpg_in_wedge(rb_poke_rd_tbl[i])) bad++;
        ck(bad == 0u, "T4 read table holds no IO and no wedge dword");
    }
    ck(rb_poke_in_tbl(rb_poke_rd_tbl, RB_POKE_RD_COUNT, RB_POKE_DW_HUBP0_DCSURF_SURFACE_CONFIG)
       == 1, "3bu positive control: HUBP0 config is in the read table");

    /* 3bu, R6: pipe-0 reads pass; R7: only DET1 and COMPBUF write, pipe 0 refused. */
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_DCHUBBUB_DET0_CTRL, 0u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bu DET0 read passes (read-only)");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_DCHUBBUB_DET1_CTRL, 0u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bu DET1 read passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_HUBP0_DCSURF_SURFACE_CONFIG, 0u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bu pipe-0 HUBP0 read passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_MPCC0_MPCC_CONTROL, 0u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bu pipe-0 MPCC0 read passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_VTG0_CONTROL, 0u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bu pipe-0 VTG0 read passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_DCHUBBUB_DET1_CTRL, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_WRITE_OK, "3bu DET1 write passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_DCHUBBUB_COMPBUF_CTRL, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_WRITE_OK, "3bu COMPBUF write passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_DCHUBBUB_DET0_CTRL, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bu pipe-0 DET0 write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_HUBP0_DCSURF_SURFACE_CONFIG, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bu pipe-0 HUBP0 write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_MPCC0_MPCC_CONTROL, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bu pipe-0 MPCC0 write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_VTG0_CONTROL, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bu pipe-0 VTG0 write refuses");

    /* 3bnv, T5: the display hub's GART context 0 is writable; its neighbours and the
     * graphics hub's GCVM_CONTEXT0 are read-only. Writes are decided by the write table,
     * so a planted extra dword (BK3) must flip one of these. */
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_DCN_VM_CONTEXT0_CNTL, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_WRITE_OK, "3bnv DCN_VM_CONTEXT0_CNTL write passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_DCN_VM_CONTEXT0_PAGE_TABLE_END_ADDR_LO32, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_WRITE_OK, "3bnv DCN_VM_CONTEXT0 END_ADDR_LO32 write passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x03a20u, 0x1u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bnv DCN_VM_CONTEXT1_CNTL write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x03935u, 0x1u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bnv DCN_VM_FB_LOCATION_BASE write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_GCVM_CONTEXT0_CNTL, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bnv GCVM_CONTEXT0_CNTL write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, RB_POKE_DW_GCVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32, 0x1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bnv GCVM_CONTEXT0 BASE_ADDR_LO32 write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_GCVM_CONTEXT0_PAGE_TABLE_BASE_ADDR_LO32, 0u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bnv GCVM_CONTEXT0 BASE_ADDR_LO32 read passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_GCVM_CONTEXT0_PAGE_TABLE_END_ADDR_HI32, 0u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bnv GCVM_CONTEXT0 END_ADDR_HI32 read passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_GCVM_CONTEXT0_CNTL, 1u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_VAL, "3bnv GCVM_CONTEXT0_CNTL read with a value refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, RB_POKE_DW_DCN_VM_CONTEXT0_CNTL, 0u),
                     1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bnv DCN_VM_CONTEXT0_CNTL read passes");

    /* BK: a fixture that holds a listed dword must count 1, so the counter is live. */
    {
        const uint32_t fixture[2] = { 0x3540u, 0x3553u };   /* 0x3553 is write-listed */
        ck(write_listed_in(fixture, 2u) == 1u,
           "BK break-it: the disjointness counter fires on a planted listed dword");
    }

    /* 3bnd-fs: the IH ring reads, never writes. */
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, 0x1124u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_READ_OK, "3bnd-fs IH_RB_WPTR read passes");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_WRITE, 0x1120u, 1u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bnd-fs IH_RB_CNTL write refuses");
    v = rb_poke_plan(rb_poke_pack(RB_POKE_OP_READ, 0x1128u, 0u), 1, 1, NULL, NULL, NULL);
    ck(v == RB_POKE_V_NOT_LISTED, "3bnd-fs one past the IH block refuses");

    if (fails == 0)
        printf("poke: ok\n");
    return fails;
}
