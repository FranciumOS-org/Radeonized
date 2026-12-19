/* 3bnd-bt: -rbgpudalpg, DAL DOMAIN PG map (src/common/rb_dalpg.h). Every guard
 * has a case that only passes when that guard is present (rule 48; break-it
 * recorded in journal 3bnd-bt).
 */
#include <stdio.h>
#include <stdint.h>

#include "../../src/common/rb_dalpg.h"
#include "../../src/common/rb_dalwrite.h"   /* rb_pipe_allowed: the clock and IP-request dwords */

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dalpg: %s\n", what); fails++; }
}

static rb_dalpg_t armed_state(void) {
    rb_dalpg_t st = {0};
    st.armed = 1u;
    return st;
}

/* N1: the dword map. Both DAL and chip use 0x3540..0x3547 for DOMAIN0..3. */
static void case_map(void) {
    ck(RB_DALPG_D1_CFG == 0x3542u && RB_DALPG_D2_CFG == 0x3544u && RB_DALPG_D3_CFG == 0x3546u,
       "DAL DOMAIN1/2/3 PG_CONFIG are 0x3542/0x3544/0x3546");
    ck(RB_DALPG_D2_STA == 0x3545u && RB_DALPG_D3_STA == 0x3547u,
       "DAL DOMAIN2/3 PG_STATUS are 0x3545/0x3547");
    ck(RB_DALPG_CHIP_D1_CFG == 0x3542u && RB_DALPG_CHIP_D1_STA == 0x3543u,
       "chip DOMAIN1 PG_CONFIG/STATUS are 0x3542/0x3543");
    ck(RB_DALPG_IPREQ == 0x3553u, "chip DC_IP_REQUEST_CNTL is 0x3553 (DAL uses 0x3572)");
}

/* N2: the chip destinations the sequence writes are on the pipe allow list, so
 * the clock and IP-request dwords the plugin reaches are not walled by it. */
static void case_chip_dests(void) {
    ck(rb_pipe_allowed(RB_DALPG_CHIP_D1_CFG), "chip DOMAIN1_PG_CONFIG is on the pipe allow list");
    ck(rb_pipe_allowed(RB_DALPG_CHIP_D1_STA), "chip DOMAIN1_PG_STATUS is on the pipe allow list");
    ck(rb_pipe_allowed(RB_DALPG_IPREQ), "chip DC_IP_REQUEST_CNTL is on the pipe allow list");
}

/* N3: disarmed passes everything through and counts nothing. */
static void case_disarmed(void) {
    rb_dalpg_t st = {0};
    ck(rb_dalpg_wr(&st, RB_DALPG_D2_CFG, 0u) == RB_DALPG_PASS, "disarmed: DOMAIN2 write passes");
    ck(rb_dalpg_wr(&st, RB_DALPG_D1_CFG, 0x100u) == RB_DALPG_PASS, "disarmed: DOMAIN1 write passes");
    ck(rb_dalpg_wr(&st, RB_DALPG_D3_CFG, 0u) == RB_DALPG_PASS, "disarmed: DOMAIN3 write passes");
    ck(rb_dalpg_rd(&st, RB_DALPG_D2_STA) == RB_DALPG_D2_STA, "disarmed: DOMAIN2 status read passes");
    ck(st.seen == 0u && st.mapped == 0u && st.dropped == 0u && st.redir == 0u,
       "disarmed: counters stay at zero");
}

/* N4: DOMAIN2 config write is mapped, and the DAL value is what chip DOMAIN1 gets. */
static void case_map_write(void) {
    rb_dalpg_t st = armed_state();
    ck(rb_dalpg_wr(&st, RB_DALPG_D2_CFG, 0u) == RB_DALPG_MAP, "armed: DOMAIN2 write is MAP");
    ck(st.mapped == 1u && st.seen == 1u, "armed: DOMAIN2 write counted");
    ck(st.last_reg == RB_DALPG_D2_CFG && st.last_val == 0u, "armed: DOMAIN2 value recorded");
    ck(rb_dalpg_wr(&st, RB_DALPG_D2_CFG, 0x100u) == RB_DALPG_MAP, "armed: DOMAIN2 write of 0x100 is MAP");
    ck(st.mapped == 2u && st.last_val == 0x100u, "armed: DOMAIN2 value 0x100 recorded");
}

/* N5: DOMAIN1 and DOMAIN3 config writes are dropped (the pipe-1 gate and DPP1). */
static void case_drop_write(void) {
    rb_dalpg_t st = armed_state();
    ck(rb_dalpg_wr(&st, RB_DALPG_D1_CFG, 0x100u) == RB_DALPG_DROP, "armed: DOMAIN1 write is DROP");
    ck(rb_dalpg_wr(&st, RB_DALPG_D3_CFG, 0u) == RB_DALPG_DROP, "armed: DOMAIN3 write is DROP");
    ck(st.dropped == 2u && st.mapped == 0u, "armed: drops counted, no maps");
}

/* N6: DOMAIN0 (the internal panel) is never a target, read or write. */
static void case_panel(void) {
    rb_dalpg_t st = armed_state();
    ck(rb_dalpg_wr(&st, 0x3540u, 0u) == RB_DALPG_PASS, "DOMAIN0 config write passes");
    ck(rb_dalpg_wr(&st, 0x3541u, 0u) == RB_DALPG_PASS, "DOMAIN0 status dword write passes");
    ck(rb_dalpg_rd(&st, 0x3540u) == 0x3540u, "DOMAIN0 config read unchanged");
    ck(rb_dalpg_rd(&st, 0x3541u) == 0x3541u, "DOMAIN0 status read unchanged");
    ck(st.seen == 0u && st.redir == 0u, "DOMAIN0 never counted");
}

/* N7: status reads of DOMAIN2 and DOMAIN3 go to chip DOMAIN1 status. */
static void case_status_read(void) {
    rb_dalpg_t st = armed_state();
    ck(rb_dalpg_rd(&st, RB_DALPG_D2_STA) == RB_DALPG_CHIP_D1_STA, "DOMAIN2 status -> chip DOMAIN1 status");
    ck(rb_dalpg_rd(&st, RB_DALPG_D3_STA) == RB_DALPG_CHIP_D1_STA, "DOMAIN3 status -> chip DOMAIN1 status");
    ck(st.redir == 2u, "status redirects counted");
    /* DOMAIN1 status and DOMAIN2/DOMAIN1 config reads are not redirected. */
    ck(rb_dalpg_rd(&st, 0x3543u) == 0x3543u, "DOMAIN1 status read unchanged");
    ck(rb_dalpg_rd(&st, RB_DALPG_D2_CFG) == RB_DALPG_D2_CFG, "DOMAIN2 config read unchanged");
    ck(rb_dalpg_rd(&st, RB_DALPG_D3_CFG) == RB_DALPG_D3_CFG, "DOMAIN3 config read unchanged");
}

/* N8: nothing else is touched: the DAL's own IP request (0x3572 is not 0x3553),
 * the HUBP1 clock enable (0x3b90), the DPP1 clock enable (0x42f0) and the DCCG
 * gate registers all pass the PG logic unchanged. */
static void case_other_dwords(void) {
    rb_dalpg_t st = armed_state();
    ck(rb_dalpg_wr(&st, 0x3572u, 1u) == RB_DALPG_PASS, "DAL DC_IP_REQUEST (0x3572) is not the PG logic's");
    ck(rb_dalpg_wr(&st, 0x3553u, 1u) == RB_DALPG_PASS, "chip DC_IP_REQUEST (0x3553) passes the PG logic");
    ck(rb_dalpg_wr(&st, 0x3b90u, 1u) == RB_DALPG_PASS, "HUBP1_HUBP_CLK_CNTL passes");
    ck(rb_dalpg_wr(&st, 0x42f0u, 0x10u) == RB_DALPG_PASS, "DPP_TOP1_DPP_CONTROL passes");
    ck(rb_dalpg_wr(&st, 0x0074u, 0u) == RB_DALPG_PASS, "DCCG_GATE_DISABLE_CNTL passes");
    ck(rb_dalpg_rd(&st, 0x3572u) == 0x3572u, "DAL DC_IP_REQUEST read unchanged");
    ck(rb_dalpg_rd(&st, 0x3b90u) == 0x3b90u, "HUBP1_HUBP_CLK_CNTL read unchanged");
    ck(st.seen == 0u && st.redir == 0u, "other dwords never counted");
    /* The DAL clock enables are on the pipe allow list, so they are not dropped there. */
    ck(rb_pipe_allowed(0x3b90u), "HUBP1_HUBP_CLK_CNTL is on the pipe allow list");
    ck(rb_pipe_allowed(0x42f0u), "DPP_TOP1_DPP_CONTROL is on the pipe allow list");
}

/* N9: byte-addressed DAL accesses encode the dword, and misaligned ones never match. */
static void case_byte(void) {
    rb_dalpg_t st = armed_state();
    ck(rb_dalpg_dword(RB_DALPG_D2_CFG * 4u, 1) == RB_DALPG_D2_CFG, "byte DOMAIN2 decodes to the dword");
    ck(rb_dalpg_dword(RB_DALPG_D2_CFG * 4u + 1u, 1) == 0xffffffffu, "misaligned byte address is refused");
    ck(rb_dalpg_wr(&st, rb_dalpg_dword(RB_DALPG_D2_CFG * 4u + 1u, 1), 0u) == RB_DALPG_PASS,
       "misaligned byte write passes");
    ck(rb_dalpg_addr(RB_DALPG_IPREQ, 1) == RB_DALPG_IPREQ * 4u, "byte encoding of the IP request");
    ck(rb_dalpg_addr(RB_DALPG_IPREQ, 0) == RB_DALPG_IPREQ, "dword encoding of the IP request");
    ck(rb_dalpg_dword(rb_dalpg_addr(RB_DALPG_CHIP_D1_CFG, 1), 1) == RB_DALPG_CHIP_D1_CFG,
       "byte encode and decode round-trip");
    ck(rb_dalpg_dword(RB_DALPG_D3_STA, 0) == RB_DALPG_D3_STA, "dword encoding passes the dword through");
}

/* N10: NULL state passes through. */
static void case_null(void) {
    ck(rb_dalpg_wr(0, RB_DALPG_D2_CFG, 0u) == RB_DALPG_PASS, "NULL state: write passes");
    ck(rb_dalpg_rd(0, RB_DALPG_D2_STA) == RB_DALPG_D2_STA, "NULL state: read passes");
}

int dalpg_tests(void) {
    const int before = fails;
    case_map();
    case_chip_dests();
    case_disarmed();
    case_map_write();
    case_drop_write();
    case_panel();
    case_status_read();
    case_other_dwords();
    case_byte();
    case_null();
    if (fails == before) printf("dalpg: all guards pass\n");
    return fails - before;
}
