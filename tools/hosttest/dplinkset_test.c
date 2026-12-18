/* 3dls: the runtime link dial's pure logic (src/common/rb_dplinkset.h).
 *
 * Guards, each with a case that only passes when that guard is present (rule 48):
 *   P1..P16  the plan refuses in priority order, one case per refusal
 *   U1       the packed argument unpacks exactly, bits above 23 refuse
 *   C1       the cfg bytes: rate LE at +4, lanes at +0xc, flags at +0x28 zero
 *   A1       anchor + delta is the verified setPreferred VA
 *   K1       the pointer rule: kalloc band only (objects), kext band (vtables),
 *            aligned, nonzero
 *   R1       the 24-byte prologue table equals the bytes in build/re (skipped when
 *            build/re/AMDRadeonX6000Framebuffer is absent)
 *   R2       the 3dlc sites store the lane qword at +0x70, so rate is +0x74
 *            (journal 3bnd-ai corrects the 3dlc note that said +0x78)
 *   CAP      the controller capture: first sane offer wins, equal offers
 *            count, a differing one sets conflict, refused offers change nothing
 *   CS       each chain stage maps to its verdict; the plan reports the stage
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dplinkset.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dplinkset: %s\n", what); fails++; }
}

static struct rb_dls_in base_in(void) {
    struct rb_dls_in in;
    memset(&in, 0, sizeof(in));
    in.op = RB_DLS_OP_SET;
    in.armed = 1; in.osOk = 1; in.ctrlOk = 1; in.chainOk = 1; in.dcOk = 1;
    in.fnTextOk = 1; in.prologueOk = 1; in.vtableOk = 1;
    in.linkCount = 4; in.idx = 1; in.linkPtrOk = 1;
    in.lanes = 2; in.rate = 0x0au; in.linkSig = RB_DLS_SIG_DP;
    return in;
}

static void case_plan(void) {
    struct rb_dls_in in;

    in = base_in();
    ck(rb_dls_plan(&in) == RB_DLS_V_READY, "base SET is READY");

    in = base_in(); in.armed = 0; in.osOk = 0; in.ctrlOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_DISARMED, "P1 disarmed beats every other refusal");

    in = base_in(); in.osOk = 0; in.ctrlOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_OS_UNMEASURED, "P2 unmeasured OS beats no controller");

    in = base_in(); in.op = 9;
    ck(rb_dls_plan(&in) == RB_DLS_V_OP_BAD, "P3 unknown op refuses");

    in = base_in(); in.ctrlOk = 0; in.chainOk = 0; in.dcOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_NO_CONTROLLER, "P4 no controller refuses first");

    in = base_in(); in.chainOk = 0; in.dcOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_CHAIN_REFUSED, "P5 chain refused before dc");

    in = base_in(); in.fnTextOk = 0; in.prologueOk = 0; in.vtableOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_FN_TEXT, "P6 function text refused first");

    in = base_in(); in.prologueOk = 0; in.vtableOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_PROLOGUE, "P7 prologue mismatch");

    in = base_in(); in.vtableOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_VTABLE, "P8 vtable slot mismatch");

    in = base_in(); in.dcOk = 0; in.idx = 9;
    ck(rb_dls_plan(&in) == RB_DLS_V_DC_REFUSED, "P9 dc refused beats index");

    in = base_in(); in.idx = 4; in.linkCount = 4;
    ck(rb_dls_plan(&in) == RB_DLS_V_LINK_IDX, "P10 index == count refuses");
    in = base_in(); in.idx = 3; in.linkCount = 4;
    ck(rb_dls_plan(&in) == RB_DLS_V_READY, "P10 index count-1 passes");

    in = base_in(); in.linkPtrOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_LINK_PTR, "P11 link pointer refused");

    in = base_in(); in.lanes = 3;
    ck(rb_dls_plan(&in) == RB_DLS_V_LANES, "P12 lanes 3 refuses");
    in = base_in(); in.lanes = 8;
    ck(rb_dls_plan(&in) == RB_DLS_V_LANES, "P12 lanes 8 refuses");

    in = base_in(); in.rate = 0x0c;
    ck(rb_dls_plan(&in) == RB_DLS_V_RATE, "P13 rate 0x0c refuses (not in the dial set)");
    in = base_in(); in.rate = 0x1e;
    ck(rb_dls_plan(&in) == RB_DLS_V_RATE, "P13 rate 0x1e refuses (HBR3 not asked)");

    in = base_in(); in.op = RB_DLS_OP_LIST; in.fnTextOk = 0; in.prologueOk = 0;
    in.vtableOk = 0; in.lanes = 0; in.rate = 0; in.idx = 99;
    ck(rb_dls_plan(&in) == RB_DLS_V_LISTED, "P14 LIST needs only chain and dc");
    in = base_in(); in.op = RB_DLS_OP_LIST; in.dcOk = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_DC_REFUSED, "P14 LIST still refuses without dc");

    in = base_in(); in.op = RB_DLS_OP_CLEAR; in.lanes = 0; in.rate = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_READY, "CLEAR ignores lanes and rate");

    in = base_in(); in.linkSig = RB_DLS_SIG_EDP;
    ck(rb_dls_plan(&in) == RB_DLS_V_PANEL, "P15 SET on eDP refuses");
    in.op = RB_DLS_OP_CLEAR;
    ck(rb_dls_plan(&in) == RB_DLS_V_PANEL, "P15 CLEAR on eDP refuses");
    in = base_in(); in.linkSig = RB_DLS_SIG_LVDS;
    ck(rb_dls_plan(&in) == RB_DLS_V_PANEL, "P15 SET on LVDS refuses");
    in = base_in(); in.linkSig = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_NOT_DP, "P16 an unknown signal refuses");
    in = base_in(); in.linkSig = 0x04u;
    ck(rb_dls_plan(&in) == RB_DLS_V_NOT_DP, "P16 HDMI refuses");
    in = base_in(); in.linkSig = RB_DLS_SIG_DP_MST;
    ck(rb_dls_plan(&in) == RB_DLS_V_READY, "P16 DP MST passes");
    in = base_in(); in.op = RB_DLS_OP_LIST; in.linkSig = RB_DLS_SIG_EDP;
    ck(rb_dls_plan(&in) == RB_DLS_V_LISTED, "P15 LIST still reads the panel link");

    ck(rb_dls_accepted(RB_DLS_V_LISTED) && rb_dls_accepted(RB_DLS_V_CALLED) &&
       rb_dls_accepted(RB_DLS_V_CLEARED), "accepted codes are the three successes");
    ck(!rb_dls_accepted(RB_DLS_V_READY) && !rb_dls_accepted(RB_DLS_V_LANES),
       "a refusal is not accepted");
}

static void case_lanes_rate(void) {
    ck(rb_dls_lanes_ok(1) && rb_dls_lanes_ok(2) && rb_dls_lanes_ok(4), "P12 1, 2, 4 pass");
    ck(!rb_dls_lanes_ok(0) && !rb_dls_lanes_ok(3) && !rb_dls_lanes_ok(8) && !rb_dls_lanes_ok(0xffffffffu),
       "P12 0, 3, 8 and -1 refuse");
    ck(rb_dls_rate_ok(0x06) && rb_dls_rate_ok(0x0a) && rb_dls_rate_ok(0x14), "P13 0x6, 0xa, 0x14 pass");
    ck(!rb_dls_rate_ok(0) && !rb_dls_rate_ok(0x0c) && !rb_dls_rate_ok(0x1e) && !rb_dls_rate_ok(0x0b),
       "P13 0, 0xc, 0x1e, 0xb refuse");
}

static void case_unpack(void) {
    uint32_t l = 99, n = 99, r = 99;
    ck(rb_dls_unpack(1u | (2u << 8) | (0x0au << 16), &l, &n, &r) == 1u, "U1 packed unpacks");
    ck(l == 1u && n == 2u && r == 0x0au, "U1 fields are link, lanes, rate in that order");
    ck(rb_dls_unpack(0xffu | (4u << 8) | (0x14u << 16), &l, &n, &r) == 1u && l == 0xffu && n == 4u && r == 0x14u,
       "U1 the top byte of the rate field is in range");
    ck(rb_dls_unpack(0x01000000u, &l, &n, &r) == 0u, "U1 bit 24 refuses");
    ck(rb_dls_unpack(0x80000000u, &l, &n, &r) == 0u, "U1 bit 31 refuses");
}

static void case_cfg(void) {
    uint8_t cfg[RB_DLS_CFG_BYTES];
    uint32_t i;
    memset(cfg, 0xa5, sizeof(cfg));
    rb_dls_fill_cfg(cfg, 2u, 0x0au);
    ck(cfg[4] == 0x0a && cfg[5] == 0 && cfg[6] == 0 && cfg[7] == 0, "C1 rate 0xa little-endian at +4");
    ck(cfg[0xc] == 2, "C1 lane count 2 at +0xc");
    ck(cfg[0x28] == 0 && cfg[0x29] == 0, "C1 flags word at +0x28 is zero");
    for (i = 0; i < RB_DLS_CFG_BYTES; i++) {
        if (i == 4 || i == 0xc) { continue; }
        if (cfg[i] != 0) { ck(0, "C1 a byte other than rate and lanes is nonzero"); break; }
    }
    rb_dls_fill_cfg(cfg, 4u, 0x14u);
    ck(cfg[4] == 0x14 && cfg[0xc] == 4, "C1 rate 0x14 and lanes 4");
    rb_dls_fill_cfg(cfg, 1u, 0x06u);
    ck(cfg[4] == 0x06 && cfg[0xc] == 1 && cfg[0x28] == 0, "C1 rate 0x6 lanes 1");
}

static void case_anchor(void) {
    ck(RB_DLS_FN_DELTA == 0x3491aULL, "A1 delta is 0x3491a");
    ck(RB_DLS_ANCHOR_VA + RB_DLS_FN_DELTA == RB_DLS_FN_VA, "A1 anchor + delta is the verified VA");
    /* A runtime anchor, 0xffffff7f80000000 + the static 0xbf876d0 - 0xbf54000 text base. */
    uint64_t anchor = 0xffffff7f80000000ULL + (RB_DLS_ANCHOR_VA - 0xbf54000ULL);
    ck(rb_dls_fn_from_anchor(anchor) == anchor + RB_DLS_FN_DELTA, "A1 computed function inside text");
    ck(rb_dls_fn_from_anchor(0) == 0u, "A1 a null anchor gives no function");
    ck(rb_dls_fn_from_anchor(0xffffff8000001000ULL) == 0u, "A1 a heap anchor gives no function");
}

static void case_ptr(void) {
    ck(rb_dls_ptr_ok(0xffffff8000001000ULL) == 1u, "K1 a kalloc pointer passes");
    ck(rb_dls_ptr_ok(0) == 0u, "K1 null refuses");
    ck(rb_dls_ptr_ok(0xffffff8000001004ULL) == 0u, "K1 unaligned refuses");
    ck(rb_dls_ptr_ok(0xffffff7f80001000ULL) == 0u, "K1 kext text band refuses");
    /* Addresses read off a live 25G342 boot (journal 3bnd-al). */
    ck(rb_dls_ptr_ok(0xfffffffffa5b0000ULL) == 1u, "K1 the live controller (large allocation) passes");
    ck(rb_dls_ptr_ok(0xffffffdc990c1000ULL) == 1u, "K1 a live zone object passes");
    ck(rb_dls_ptr_ok(0xffffff8b6a77a400ULL) == 1u, "K1 a live low heap object passes");
    ck(rb_dls_vt_ok(0xffffff7f9aadf7f0ULL) == 1u, "K1 a live vtable passes");
    ck(rb_dls_text_ok(0xffffff7f9a88fd84ULL) == 1u, "K1 a live vtable slot passes");
    ck(rb_dls_ptr_ok(0xfffffffffffff000ULL) == 0u, "K1 the top page refuses");
    ck(rb_dls_ptr_ok(0xfffffffffffffff8ULL) == 0u, "K1 -8 refuses");
    ck(rb_dls_ptr_ok(0x1000ULL) == 0u, "K1 low user address refuses");
    ck(rb_dls_vt_ok(0xffffff7fb9594810ULL) == 1u, "K1 a kext vtable passes the vtable band");
    ck(rb_dls_vt_ok(0xffffff8000001000ULL) == 0u, "K1 a heap pointer is not a vtable");
    ck(rb_dls_vt_ok(0xffffff7fb9594812ULL) == 0u, "K1 an unaligned vtable refuses");
}

static void case_prologue(void) {
    uint8_t copy[RB_DLS_PROLOGUE_N];
    uint32_t i;
    memcpy(copy, rb_dls_prologue, sizeof(copy));
    ck(rb_dls_prologue_eq(copy) == 1u, "P7 an equal copy passes");
    ck(rb_dls_prologue_eq(NULL) == 0u, "P7 NULL refuses");
    for (i = 0; i < RB_DLS_PROLOGUE_N; i++) {
        copy[i] ^= 0x01u;
        if (rb_dls_prologue_eq(copy) != 0u) {
            ck(0, "P7 a one-bit change in any byte refuses");
            break;
        }
        copy[i] ^= 0x01u;
    }
}

/* 3bnd-aj: the capture. First sane offer wins, later equal offers only count,
 * a differing sane offer sets conflict, a refused offer changes nothing. */
static void case_capture(void) {
    struct rb_dls_cap c;
    const uint64_t A = 0xffffff8000001000ULL, B = 0xffffff8000002000ULL;
    memset(&c, 0, sizeof(c));
    ck(rb_dls_offer(&c, RB_DLS_SRC_NONE, A) == 0u && c.offers == 0u, "CAP src 0 refuses");
    ck(rb_dls_offer(&c, RB_DLS_SRC_N, A) == 0u && c.offers == 0u, "CAP src past the table refuses");
    ck(rb_dls_offer(&c, RB_DLS_SRC_FM, 0) == 0u && c.ctrl == 0u, "CAP null pointer refuses");
    ck(rb_dls_offer(&c, RB_DLS_SRC_FM, 0xffffff7f80001000ULL) == 0u && c.mask == 0u,
       "CAP kext-band pointer refuses (not an object)");
    ck(rb_dls_offer(&c, RB_DLS_SRC_FM, A + 4) == 0u && c.offers == 0u, "CAP unaligned pointer refuses");
    ck(c.rej_n == 2u && c.rej_src == RB_DLS_SRC_FM && c.rej_ptr == A + 4,
       "CAP a refused nonzero pointer is kept raw, null is not counted");
    ck(rb_dls_offer(&c, RB_DLS_SRC_FM, A) == 1u, "CAP first sane offer is taken");
    ck(c.ctrl == A && c.src == RB_DLS_SRC_FM && c.offers == 1u, "CAP ctrl and src from the first offer");
    ck(rb_dls_offer(&c, RB_DLS_SRC_INITWITH, A) == 1u && c.src == RB_DLS_SRC_FM,
       "CAP an equal later offer keeps the first source");
    ck(c.mask == ((1u << RB_DLS_SRC_FM) | (1u << RB_DLS_SRC_INITWITH)) && c.offers == 2u && c.conflict == 0u,
       "CAP equal offers set the mask and count, no conflict");
    ck(rb_dls_offer(&c, RB_DLS_SRC_DAL, B) == 1u && c.ctrl == A && c.conflict == 1u,
       "CAP a differing sane offer sets conflict and keeps ctrl");
}

/* 3bnd-aj: each chain stage maps to its own verdict, and the plan reports it. */
static void case_chain(void) {
    struct rb_dls_in in;
    ck(rb_dls_chain_verdict(RB_DLS_CS_CTRL_VT) == RB_DLS_V_CTRL_VT, "CS ctrl vtable stage maps to its verdict");
    ck(rb_dls_chain_verdict(RB_DLS_CS_CTRL_SLOT) == RB_DLS_V_CTRL_SLOT, "CS ctrl slot stage maps");
    ck(rb_dls_chain_verdict(RB_DLS_CS_X_PTR) == RB_DLS_V_X_PTR, "CS X pointer stage maps");
    ck(rb_dls_chain_verdict(RB_DLS_CS_X_VT) == RB_DLS_V_X_VT, "CS X vtable stage maps");
    ck(rb_dls_chain_verdict(RB_DLS_CS_X_SLOT) == RB_DLS_V_X_SLOT, "CS X slot stage maps");
    ck(rb_dls_chain_verdict(RB_DLS_CS_SRV_PTR) == RB_DLS_V_SRV_PTR, "CS srv pointer stage maps");
    ck(rb_dls_chain_verdict(RB_DLS_CS_OK) == RB_DLS_V_CHAIN_REFUSED, "CS a good stage is not a chain verdict");

    in = base_in(); in.chainOk = 0; in.chainStage = RB_DLS_CS_X_SLOT;
    ck(rb_dls_plan(&in) == RB_DLS_V_X_SLOT, "CS plan reports the stage that stopped");
    in = base_in(); in.chainOk = 0; in.chainStage = RB_DLS_CS_SRV_PTR; in.op = RB_DLS_OP_LIST;
    ck(rb_dls_plan(&in) == RB_DLS_V_SRV_PTR, "CS LIST reports the stage too");
    in = base_in(); in.chainOk = 0; in.chainStage = 0;
    ck(rb_dls_plan(&in) == RB_DLS_V_CHAIN_REFUSED, "CS an unset stage falls back to chain refused");
    in = base_in(); in.ctrlOk = 0; in.chainOk = 0; in.chainStage = RB_DLS_CS_X_VT;
    ck(rb_dls_plan(&in) == RB_DLS_V_NO_CONTROLLER, "CS no controller still wins over a stage");
}

static void case_build_re(void) {
    const char *path = "build/re/AMDRadeonX6000Framebuffer";
    FILE *f = fopen(path, "rb");
    uint8_t buf[0x80];
    if (!f) { printf("dplinkset: R1/R2 skipped (%s absent)\n", path); return; }
    /* R1: the prologue at the function's file offset (VA - __TEXT vmaddr). */
    if (fseek(f, (long)(RB_DLS_FN_VA - 0xbf54000ULL), SEEK_SET) == 0 &&
        fread(buf, 1, RB_DLS_PROLOGUE_N, f) == RB_DLS_PROLOGUE_N) {
        ck(rb_dls_prologue_eq(buf) == 1u, "R1 25G342 prologue matches the table");
    } else {
        ck(0, "R1 could not read the function bytes");
    }
    /* R2: the 3dlc site at 0x6b173 stores the lane+rate qword at +0x70 (49 89 46 70)
     * and zeroes the dword at +0x78 (41 c7 46 78). Rate is therefore +0x74. */
    if (fseek(f, 0x6b173L + 10, SEEK_SET) == 0 && fread(buf, 1, 8, f) == 8) {
        ck(buf[0] == 0x49 && buf[1] == 0x89 && buf[2] == 0x46 && buf[3] == 0x70,
           "R2 site stores the qword at +0x70");
        ck(buf[4] == 0x41 && buf[5] == 0xc7 && buf[6] == 0x46 && buf[7] == 0x78,
           "R2 site zeroes the dword at +0x78 (rate is not there)");
    } else {
        ck(0, "R2 could not read the 3dlc site");
    }
    fclose(f);
}

int dplinkset_tests(void) {
    fails = 0;
    case_plan();
    case_lanes_rate();
    case_unpack();
    case_cfg();
    case_anchor();
    case_ptr();
    case_prologue();
    case_capture();
    case_chain();
    case_build_re();
    if (fails == 0) { printf("dplinkset: all guards pass\n"); }
    return fails;
}
