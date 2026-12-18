/* 3bnd-bb: -rbgpudmubopt, the DMCUB_SCRATCH14 boot-options decision
 * (src/common/rb_dmubwin.h, rb_dmubopt_apply).
 *
 * The register's abs dword is checked against the upstream header entry
 * (regDMCUB_SCRATCH14 in dcn_3_1_2_offset.h), not against our own transcription
 * (rule 26). Every guard has a break-it case run by hand (rule 48); see the
 * journal entry 3bnd-bb.
 */
#include <stdio.h>
#include <stdint.h>

#include "dcn_3_1_2_offset.h"
#include "../../src/common/rb_dmubwin.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dmubopt: %s\n", what); fails++; }
}

int dmubopt_tests(void);

int dmubopt_tests(void) {
    rb_dmubopt_t o;
    uint32_t out = 0xdeadbeefu;
    uint32_t code;
    uint32_t v;

    /* ---- the register: same dword as the upstream header ---------------- */
    ck(RB_DMUBOPT_DW == (RB_DMUBWIN_SEG2 + (uint32_t)regDMCUB_SCRATCH14),
       "RB_DMUBOPT_DW is SEG2 + regDMCUB_SCRATCH14");
    ck(RB_DMUBOPT_DW == 0x36b1u, "RB_DMUBOPT_DW is abs dword 0x36b1");
    ck(RB_DMUBOPT_DW == 0x36b1u && (uint32_t)regDMCUB_SCRATCH14 == 0x1f1u,
       "regDMCUB_SCRATCH14 is 0x1f1 in the upstream header");
    /* The OR mask is bit 7 (enable_dpia) and bit 10 (sel_mux_phy_c_d_phy_f_g). */
    ck(RB_DMUBOPT_OR == ((1u << 7) | (1u << 10)), "the OR mask is bits 7 and 10 (0x480)");

    /* ---- off: tracked, value unchanged ---------------------------------- */
    o.n = 0; o.req_last = 0; o.req_or = 0; o.sent_last = 0; o.subbed = 0;
    code = rb_dmubopt_apply(&o, RB_DMUBOPT_DW, 0u, 0, &out);
    ck(code == RB_DMUBOPT_OFF, "SCRATCH14 with the token off is OFF");
    ck(out == 0u, "off: the value sent is the value the DAL asked for (0)");
    ck(o.n == 1u && o.subbed == 0u, "off: the write is counted, not substituted");
    ck(o.req_last == 0u && o.sent_last == 0u, "off: requested and sent are both 0");

    code = rb_dmubopt_apply(&o, RB_DMUBOPT_DW, 0x480u, 0, &out);
    ck(code == RB_DMUBOPT_OFF && out == 0x480u, "off: a 0x480 write passes unchanged");

    /* ---- on: val | 0x480 ----------------------------------------------- */
    o.n = 0; o.req_last = 0; o.req_or = 0; o.sent_last = 0; o.subbed = 0;
    code = rb_dmubopt_apply(&o, RB_DMUBOPT_DW, 0u, 1, &out);
    ck(code == RB_DMUBOPT_SUB, "SCRATCH14 armed is SUB");
    ck(out == 0x480u, "on: a write of 0 is sent as 0x480");
    ck(o.subbed == 1u && o.n == 1u, "on: one substitution, one write counted");
    ck(o.req_last == 0u && o.sent_last == 0x480u, "on: requested 0, sent 0x480");

    code = rb_dmubopt_apply(&o, RB_DMUBOPT_DW, 0x1000u, 1, &out);
    ck(code == RB_DMUBOPT_SUB && out == 0x1480u, "on: other bits are kept, 0x480 is ORed in");

    code = rb_dmubopt_apply(&o, RB_DMUBOPT_DW, 0x480u, 1, &out);
    ck(out == 0x480u, "on: a write that already has 0x480 is unchanged");
    ck(o.subbed == 3u, "on: every armed SCRATCH14 write counts as a substitution");

    /* Over any value: OR never clears a bit the DAL set, always sets 0x480. */
    for (v = 0; v < 0x10000u; v += 0x101u) {
        code = rb_dmubopt_apply(&o, RB_DMUBOPT_DW, v, 1, &out);
        if ((out & v) != v || (out & 0x480u) != 0x480u) {
            ck(0, "on: no value loses a bit the DAL wrote, and 0x480 is always set");
            break;
        }
    }

    /* ---- other registers unchanged -------------------------------------- */
    o.n = 0; o.req_last = 0; o.req_or = 0; o.sent_last = 0; o.subbed = 0;
    code = rb_dmubopt_apply(&o, 0x36b2u, 0x480u, 1, &out);     /* SCRATCH15 */
    ck(code == RB_DMUBOPT_NOT_TARGET && out == 0x480u, "SCRATCH15 armed is unchanged");
    code = rb_dmubopt_apply(&o, 0x36aau, 0x1u, 1, &out);       /* SCRATCH7 */
    ck(code == RB_DMUBOPT_NOT_TARGET && out == 0x1u, "SCRATCH7 armed is unchanged");
    code = rb_dmubopt_apply(&o, 0x3696u, 0xc0u, 1, &out);      /* INBOX1_WPTR */
    ck(code == RB_DMUBOPT_NOT_TARGET && out == 0xc0u, "INBOX1_WPTR armed is unchanged");
    code = rb_dmubopt_apply(&o, 0x36b0u, 0u, 1, &out);         /* SCRATCH13 */
    ck(code == RB_DMUBOPT_NOT_TARGET && out == 0u, "SCRATCH13 (one below) is unchanged");
    ck(o.n == 0u && o.subbed == 0u && o.req_or == 0u,
       "other registers touch none of the counters");

    /* ---- the wrong-width case: a byte address must not be taken as the dword --- */
    code = rb_dmubopt_apply(&o, RB_DMUBOPT_DW * 4u, 0u, 1, &out);
    ck(code == RB_DMUBOPT_NOT_TARGET && out == 0u, "the byte address of SCRATCH14 is not a target");

    /* ---- OR accumulates over every request, not just the last --------- */
    o.n = 0; o.req_last = 0; o.req_or = 0; o.sent_last = 0; o.subbed = 0;
    (void)rb_dmubopt_apply(&o, RB_DMUBOPT_DW, 0x100u, 0, &out);
    (void)rb_dmubopt_apply(&o, RB_DMUBOPT_DW, 0x0u, 0, &out);
    (void)rb_dmubopt_apply(&o, RB_DMUBOPT_DW, 0x2u, 1, &out);
    ck(o.n == 3u, "three SCRATCH14 writes counted");
    ck(o.req_or == 0x102u, "req_or is the OR of all three requests");
    ck(o.req_last == 0x2u, "req_last is the last request");
    ck(o.sent_last == 0x482u && o.subbed == 1u, "sent_last and subbed follow the armed write");

    printf("dmubopt: %s (%d fail)\n", fails ? "FAILED" : "ok", fails);
    return fails;
}
