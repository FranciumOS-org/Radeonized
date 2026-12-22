/* 3bnd-p: -rbgpudmubwin INBOX1 command filter (src/common/rb_dmubfilter.h).
 *
 * The positive vector is the transmitter command the firmware consumed in boot
 * 682 (VRAM 0x4aae00, capture /var/tmp/rbgpu-hangcap/20261217-210922-313):
 *   80 01 00 3c 02 0b 18 01 48 3f 00 00 03 00 13 f6 (then zeros)
 * It must PASS. Every refusal is checked against the same vector with one field
 * changed, so each guard is the only thing that differs (rule 48).
 *
 * The walk runs against a fake 8 KB ring with fault injection for reads and
 * for header writes that do not stick. The VRAM write helper runs against a
 * fake MM_INDEX chip. Break-it copies are run by hand; see journal 3bnd-p.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_dmubfilter.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL dmubfilter: %s\n", what); fails++; }
}

int dmubfilter_tests(void);

/* ---- byte slots -------------------------------------------------------- */
static void pack(const uint8_t *b, uint32_t *w) {
    uint32_t i;
    for (i = 0; i < RB_DMUBF_SLOT_DW; i++)
        w[i] = (uint32_t)b[4 * i] | ((uint32_t)b[4 * i + 1] << 8) |
               ((uint32_t)b[4 * i + 2] << 16) | ((uint32_t)b[4 * i + 3] << 24);
}

/* The captured transmitter: phyid 2, action 11, symclk 16200 (10 kHz), DP. */
static void xmit_captured(uint8_t *b) {
    static const uint8_t c[16] = { 0x80, 0x01, 0x00, 0x3c, 0x02, 0x0b, 0x18, 0x01,
                                   0x48, 0x3f, 0x00, 0x00, 0x03, 0x00, 0x13, 0xf6 };
    memset(b, 0, 64);
    memcpy(b, c, 16);
}

static void clear_slot(uint8_t *b) { memset(b, 0, 64); }

/* ---- the fake ring ----------------------------------------------------- */
static uint8_t ring[RB_DMUBF_RING_BYTES];
static int64_t fault_read_off = -1;     /* reads at this offset fail          */
static int64_t fault_nowrite_off = -1;  /* header writes here do not stick    */

static uint32_t f_read(void *ctx, uint32_t off, uint32_t *w) {
    (void)ctx;
    if ((int64_t)off == fault_read_off)
        return 1u;
    if (off + RB_DMUBF_SLOT_BYTES > RB_DMUBF_RING_BYTES)
        return 1u;
    pack(ring + off, w);
    return 0u;
}

static uint32_t f_write0(void *ctx, uint32_t off, uint32_t v) {
    (void)ctx;
    if (off + 4u > RB_DMUBF_RING_BYTES)
        return 1u;
    if ((int64_t)off == fault_nowrite_off)
        return 0u;          /* reports success, stores nothing: readback catches it */
    ring[off] = (uint8_t)v;
    ring[off + 1] = (uint8_t)(v >> 8);
    ring[off + 2] = (uint8_t)(v >> 16);
    ring[off + 3] = (uint8_t)(v >> 24);
    return 0u;
}

static rb_dmubf_io_t io_fake(void) {
    rb_dmubf_io_t io;
    io.ctx = NULL;
    io.read_slot = f_read;
    io.write_dw0 = f_write0;
    return io;
}

static void ring_put(uint32_t off, const uint8_t *b) {
    memcpy(ring + off, b, 64);
}

static void ring_reset(void) {
    memset(ring, 0, sizeof(ring));
    fault_read_off = -1;
    fault_nowrite_off = -1;
}

static uint32_t hdr_word(uint32_t off) {
    uint32_t w[RB_DMUBF_SLOT_DW];
    pack(ring + off, w);
    return w[0];
}

static rb_dmubf_t *st_new(uint32_t mask, uint32_t base) {
    static rb_dmubf_t st;
    rb_dmubf_init(&st, mask);
    rb_dmubf_set_base(&st, base, 1u);
    return &st;
}

/* ---- classification --------------------------------------------------- */
static uint32_t cls_of(const uint8_t *b, uint32_t chain, uint32_t mask, uint32_t *cls) {
    uint32_t w[RB_DMUBF_SLOT_DW];
    pack(b, w);
    return rb_dmubf_classify(w, chain, mask, cls);
}

static void test_classify(void) {
    uint8_t b[64];
    uint32_t cls, v;

    /* Positive vector: the captured command passes. */
    xmit_captured(b);
    v = cls_of(b, 0u, RB_DMUBF_MASK_DEFAULT, &cls);
    ck(v == RB_DMUBF_P_PASS && cls == RB_DMUBF_C_XMIT, "captured xmit passes");

    /* Transmitter: phyid must be 2. */
    xmit_captured(b); b[4] = 0; ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_XMIT_PHY, "phyid 0 refused");
    xmit_captured(b); b[4] = 1; ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_XMIT_PHY, "phyid 1 refused");
    xmit_captured(b); b[4] = 3; ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_XMIT_PHY, "phyid 3 refused");

    /* Transmitter: action allowlist. */
    {
        static const uint8_t ok[] = { 0, 1, 8, 9, 10, 11 };
        static const uint8_t bad[] = { 2, 3, 4, 5, 6, 7, 12, 13, 14, 32, 33, 40, 64, 255 };
        uint32_t i;
        for (i = 0; i < sizeof(ok); i++) {
            xmit_captured(b); b[5] = ok[i];
            ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS, "allowed action passes");
        }
        for (i = 0; i < sizeof(bad); i++) {
            xmit_captured(b); b[5] = bad[i];
            ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_XMIT_ACT, "refused action NULLed");
        }
    }

    /* Transmitter: connector object. eDP, LVDS and LVDS_eDP name the panel. */
    xmit_captured(b); b[14] = 0x14;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_XMIT_CONN, "eDP connector refused");
    xmit_captured(b); b[14] = 0x0e;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_XMIT_CONN, "LVDS connector refused");
    xmit_captured(b); b[14] = 0x16;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_XMIT_CONN, "LVDS_eDP connector refused");
    xmit_captured(b); b[14] = 0x13;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS, "DP connector (captured) passes");

    /* Encoder: digid 2 only. */
    clear_slot(b); b[0] = 0x80; b[1] = 0; b[3] = 0x0c; b[4] = 2;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS && cls == RB_DMUBF_C_ENC, "encoder digid 2 passes");
    b[4] = 0;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_ENC_DIG, "encoder digid 0 (panel) refused");
    b[4] = 3;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_ENC_DIG, "encoder digid 3 refused");

    /* Pixel clock: CRTC 1..3 only. */
    clear_slot(b); b[0] = 0x80; b[1] = 2; b[3] = 0x0c;
    b[12] = 0;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_CRTC, "pixel clock on CRTC 0 (panel) refused");
    b[12] = 1;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS && cls == RB_DMUBF_C_PCLK, "CRTC 1 passes");
    b[12] = 3;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS, "CRTC 3 passes");
    b[12] = 4;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_CRTC, "CRTC 4 refused");

    /* AUX: instance 1..4, type legacy only. */
    clear_slot(b); b[0] = 70; b[3] = 0x10; b[4] = 0;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_AUX_INST, "AUX instance 0 (panel) refused");
    b[4] = 2;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS && cls == RB_DMUBF_C_AUX, "AUX instance 2 passes");
    b[4] = 5;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_AUX_INST, "AUX instance 5 refused");
    b[4] = 1; b[12] = 1;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_AUX_TYPE, "AUX DPIA type refused");
    b[12] = 0; b[13] = 0x01;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_AUX_TYPE, "AUX unknown type refused");

    /* Queries: VBIOS DP_ALT query and FEATURE_CAPS pass. */
    clear_slot(b); b[0] = 0x80; b[1] = 26; b[3] = 4;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS && cls == RB_DMUBF_C_QUERY, "query_dp_alt passes");
    clear_slot(b); b[0] = 6; b[3] = 14;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS && cls == RB_DMUBF_C_QUERY, "feature caps passes");

    /* Everything else is NULL and classed OTHER: LVTMA 15, power gating 3,
     * DOMAIN 28, PANEL_CNTL 74, PSR 64, ABM 66, REG_SEQ 1..4, unknown 99. */
    {
        static const uint8_t vb[] = { 3, 15, 28, 7 };
        static const uint8_t top[] = { 1, 2, 3, 4, 64, 66, 74, 99 };
        uint32_t i;
        for (i = 0; i < sizeof(vb); i++) {
            clear_slot(b); b[0] = 0x80; b[1] = vb[i]; b[3] = 0x10;
            v = cls_of(b, 0, 0x1f, &cls);
            ck(v == RB_DMUBF_N_TYPE && cls == RB_DMUBF_C_OTHER, "VBIOS sub-type NULLed as OTHER");
        }
        for (i = 0; i < sizeof(top); i++) {
            clear_slot(b); b[0] = top[i]; b[3] = 0x10;
            v = cls_of(b, 0, 0x1f, &cls);
            ck(v == RB_DMUBF_N_TYPE && cls == RB_DMUBF_C_OTHER, "top-level type NULLed as OTHER");
        }
    }

    /* A NULL header is a no-op and passes as NOOP. */
    clear_slot(b);
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_NOOP && cls == RB_DMUBF_C_NOOP, "NULL passes as NOOP");

    /* Chaining: a head with multi_cmd_pending is refused, a continuation is
     * refused, and a NULL carrying the bit is refused too. */
    xmit_captured(b); b[2] = 0x02;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_CHAIN, "multi_cmd head refused");
    xmit_captured(b);
    ck(cls_of(b, 1, 0x1f, &cls) == RB_DMUBF_N_CHAIN, "continuation (chain_open) refused");
    clear_slot(b); b[2] = 0x02;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_CHAIN, "NULL with multi bit refused");

    /* Payload length: 60 is the most a command can carry. */
    xmit_captured(b); b[3] = 0x3d;
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_N_LEN, "payload 61 refused");
    xmit_captured(b); b[3] = 0x3c | 0x40;   /* reserved bits above the length */
    ck(cls_of(b, 0, 0x1f, &cls) == RB_DMUBF_P_PASS, "reserved header bits ignored");

    /* The dial mask gates each maskable class; mask 0 NULLs every command
     * except NOOP, and never touches the NOOP class. */
    xmit_captured(b);
    ck(cls_of(b, 0, 0u, &cls) == RB_DMUBF_N_MASKED, "mask 0 masks the transmitter");
    ck(cls_of(b, 0, 1u << RB_DMUBF_C_XMIT, &cls) == RB_DMUBF_P_PASS, "transmitter bit alone passes");
    clear_slot(b); b[0] = 0x80; b[1] = 0; b[3] = 0x0c; b[4] = 2;
    ck(cls_of(b, 0, 1u << RB_DMUBF_C_XMIT, &cls) == RB_DMUBF_N_MASKED, "encoder masked when its bit is clear");
    clear_slot(b);
    ck(cls_of(b, 0, 0u, &cls) == RB_DMUBF_P_NOOP, "NOOP passes under mask 0");
}

/* ---- the walk ---------------------------------------------------------- */
static void test_walk(void) {
    uint8_t b[64];
    rb_dmubf_io_t io = io_fake();
    rb_dmubf_t *st;
    uint32_t out = 0xdeadu, code, i, seen = 0, acc = 0;

    /* W0: a second baseline is ignored; the first one stands. */
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0x80u);
    rb_dmubf_set_base(st, 999u, 0u);
    ck(st->passed_wp == 0x80u && st->base_src == 1u, "W0 second baseline ignored");

    /* W1: three clean transmitters pass through to the new pointer. */
    ring_reset();
    for (i = 0; i < 3; i++) { xmit_captured(b); ring_put(i * 64u, b); }
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 192u, &out);
    ck(code == RB_DMUBF_W_OK && out == 192u, "W1 clean walk reaches new pointer");
    ck(st->passed[RB_DMUBF_C_XMIT] == 3u && st->nulled[RB_DMUBF_C_XMIT] == 0u, "W1 three passed, none nulled");
    ck(st->passed_wp == 192u, "W1 baseline advanced");

    /* W2: a panel command in the middle is NULLed, read back, and the rest pass. */
    ring_reset();
    for (i = 0; i < 3; i++) { xmit_captured(b); ring_put(i * 64u, b); }
    clear_slot(b); b[0] = 0x80; b[1] = 15; b[3] = 0x10; b[4] = 0x55;
    ring_put(64u, b);
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 192u, &out);
    ck(code == RB_DMUBF_W_OK && out == 192u, "W2 walk past a NULLed slot reaches new pointer");
    ck(hdr_word(64u) == 0u, "W2 LVTMA slot header rewritten to NULL");
    ck(ring[64 + 4] == 0x55, "W2 NULL rewrite keeps the rest of the slot");
    ck(st->nulled[RB_DMUBF_C_OTHER] == 1u, "W2 one OTHER nulled");
    ck(st->passed[RB_DMUBF_C_XMIT] == 2u, "W2 two transmitters passed");

    /* W3: a read failure at slot 1 stops the walk before it. */
    ring_reset();
    for (i = 0; i < 3; i++) { xmit_captured(b); ring_put(i * 64u, b); }
    fault_read_off = 64;
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 192u, &out);
    ck(code == RB_DMUBF_W_READ, "W3 read failure reported as READ");
    ck(out == 64u && st->passed_wp == 64u, "W3 pointer held before the unreadable slot");
    ck(st->n == 2u && (st->rec[1][1] & 0xffu) == 0u && ((st->rec[1][1] >> 8) & 0xffu) == RB_DMUBF_A_READFAIL,
       "W3 record for the unreadable slot carries no verdict and READFAIL");

    /* W4: a header rewrite that does not stick is caught by the readback. */
    ring_reset();
    for (i = 0; i < 3; i++) { xmit_captured(b); ring_put(i * 64u, b); }
    clear_slot(b); b[0] = 0x80; b[1] = 3; b[3] = 0x04; ring_put(64u, b);
    fault_nowrite_off = 64;
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 192u, &out);
    ck(code == RB_DMUBF_W_WRITE, "W4 unverified rewrite reported as WRITE");
    ck(out == 64u && st->passed_wp == 64u, "W4 pointer held before the unverified slot");
    ck(st->stuck == 1u, "W4 stuck counted");
    ck(hdr_word(64u) != 0u, "W4 refused slot still holds its command (not passed)");

    /* W5: the ring wraps. From 0x1fc0 through slot 0 to 0x40. */
    ring_reset();
    xmit_captured(b); ring_put(0x1fc0u, b);
    xmit_captured(b); ring_put(0x0u, b);
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0x1fc0u);
    code = rb_dmubf_walk(st, &io, 0x40u, &out);
    ck(code == RB_DMUBF_W_OK && out == 0x40u, "W5 walk wraps the ring");
    ck(st->passed[RB_DMUBF_C_XMIT] == 2u, "W5 both wrapped slots classified");

    /* W6: an unaligned or out-of-ring pointer is held, never walked. */
    ring_reset();
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 0x21u, &out);
    ck(code == RB_DMUBF_W_BADPTR && out == 0u, "W6 unaligned new pointer held");
    code = rb_dmubf_walk(st, &io, 0x2000u, &out);
    ck(code == RB_DMUBF_W_BADPTR && out == 0u, "W6 pointer at ring size held");
    ck(st->walks == 0u, "W6 no slot was walked");

    /* W7: unchanged pointer. */
    st = st_new(RB_DMUBF_MASK_DEFAULT, 128u);
    code = rb_dmubf_walk(st, &io, 128u, &out);
    ck(code == RB_DMUBF_W_NOCHANGE && out == 128u, "W7 unchanged pointer is a no-op");

    /* W8: no baseline. The walk refuses and returns the held pointer. */
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    st->inited = 0u;
    code = rb_dmubf_walk(st, &io, 64u, &out);
    ck(code == RB_DMUBF_W_NOBASE && out == 0u, "W8 no baseline refused");

    /* W9: a chained head is NULLed and its continuation is forced NULL, even
     * though the continuation is a perfectly clean transmitter. */
    ring_reset();
    xmit_captured(b); b[2] = 0x02; ring_put(0u, b);
    xmit_captured(b); ring_put(64u, b);
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 128u, &out);
    ck(code == RB_DMUBF_W_OK && out == 128u, "W9 chained pair walked");
    ck(hdr_word(0u) == 0u, "W9 chained head NULLed (clears its multi bit)");
    ck(hdr_word(64u) == 0u, "W9 continuation forced NULL");
    ck(st->nulled[RB_DMUBF_C_XMIT] == 2u && st->passed[RB_DMUBF_C_XMIT] == 0u, "W9 both counted as nulled");

    /* W10: chaining carries across walks. Control first: with no multi bit the
     * second clean transmitter passes. */
    ring_reset();
    xmit_captured(b); ring_put(0u, b);
    xmit_captured(b); ring_put(64u, b);
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    (void)rb_dmubf_walk(st, &io, 128u, &out);
    ck(st->passed[RB_DMUBF_C_XMIT] == 2u, "W10 control: unchained pair both pass");

    ring_reset();
    xmit_captured(b); b[2] = 0x02; ring_put(0u, b);
    xmit_captured(b); ring_put(64u, b);
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 64u, &out);
    ck(code == RB_DMUBF_W_OK && out == 64u && st->chain_open == 1u, "W10 head walked alone, chain open");
    code = rb_dmubf_walk(st, &io, 128u, &out);
    ck(code == RB_DMUBF_W_OK && hdr_word(64u) == 0u, "W10 continuation in the next walk is forced NULL");

    /* W11: a read failure while a chain is open keeps the chain open. */
    ring_reset();
    xmit_captured(b); b[2] = 0x02; ring_put(0u, b);
    xmit_captured(b); ring_put(64u, b);
    fault_read_off = 64;
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 128u, &out);
    ck(code == RB_DMUBF_W_READ && out == 64u, "W11 stop at unreadable continuation");
    ck(st->chain_open == 1u, "W11 chain stays open across the stop");

    /* W12: every slot seen is passed, nulled or stuck. Run a mixed ring. */
    ring_reset();
    for (i = 0; i < 8; i++) {
        if (i % 3 == 0) { clear_slot(b); b[0] = 0x80; b[1] = 15; b[3] = 0x04; }
        else { xmit_captured(b); }
        ring_put(i * 64u, b);
    }
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 512u, &out);
    for (i = 0; i < RB_DMUBF_NCLS; i++) {
        seen += st->seen[i];
        acc += st->passed[i] + st->nulled[i];
    }
    ck(code == RB_DMUBF_W_OK && seen == 8u, "W12 eight slots classified");
    ck(seen == acc + st->stuck, "W12 seen == passed + nulled + stuck");
    ck(st->n == 8u, "W12 one record per processed slot");

    /* W13: the record cap. Past RB_DMUBF_REC_CAP, slots are counted as dropped. */
    ring_reset();
    xmit_captured(b); ring_put(0u, b);
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    st->n = RB_DMUBF_REC_CAP;
    code = rb_dmubf_walk(st, &io, 64u, &out);
    ck(code == RB_DMUBF_W_OK && st->n == RB_DMUBF_REC_CAP, "W13 record count held at the cap");
    ck(st->dropped == 1u, "W13 the overflow is counted, not stored");

    /* W15: a NOOP slot passes untouched and is counted as passed, not nulled. */
    ring_reset();
    xmit_captured(b); ring_put(0u, b);
    clear_slot(b); ring_put(64u, b);
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 128u, &out);
    ck(code == RB_DMUBF_W_OK && out == 128u, "W15 NOOP slot walked");
    ck(st->passed[RB_DMUBF_C_NOOP] == 1u && st->nulled[RB_DMUBF_C_NOOP] == 0u, "W15 NOOP counted as passed");
    ck(st->passed[RB_DMUBF_C_XMIT] == 1u, "W15 transmitter alongside a NOOP passes");

    /* W14: the packed blob agrees with the counters. */
    {
        uint32_t pk[RB_DMUBF_PACK_DW];
        rb_dmubf_pack(st, RB_DMUBF_W_OK, pk);
        ck(pk[RB_DMUBF_PK_N] == st->n, "W14 n packed");
        ck(pk[RB_DMUBF_PK_DROPPED] == st->dropped, "W14 dropped packed");
        ck(pk[RB_DMUBF_PK_CLS + 3u * RB_DMUBF_C_XMIT] == st->seen[RB_DMUBF_C_XMIT], "W14 class seen packed");
        ck(pk[RB_DMUBF_PK_CLS + 3u * RB_DMUBF_C_XMIT + 1u] == st->passed[RB_DMUBF_C_XMIT], "W14 class passed packed");
        ck(pk[RB_DMUBF_PK_CLS + 3u * RB_DMUBF_C_XMIT + 2u] == st->nulled[RB_DMUBF_C_XMIT], "W14 class nulled packed");
    }
}

/* ---- the dial ---------------------------------------------------------- */
static void test_dial(void) {
    uint32_t out = 0;
    ck(rb_dmubf_dial_allow(0, 0x1fu, &out) == RB_DMUBF_DIAL_OFF, "D1 dial refused when not armed");
    ck(rb_dmubf_dial_allow(1, 0x1fu, &out) == RB_DMUBF_DIAL_OK && out == 0x1fu, "D2 full mask accepted");
    ck(rb_dmubf_dial_allow(1, 0u, &out) == RB_DMUBF_DIAL_OK && out == 0u, "D3 empty mask accepted");
    ck(rb_dmubf_dial_allow(1, 0x20u, &out) == RB_DMUBF_DIAL_BAD_MASK, "D4 bit 5 refused");
    ck(rb_dmubf_dial_allow(1, 0x80000000u, &out) == RB_DMUBF_DIAL_BAD_MASK, "D5 high bit refused");
    ck(rb_dmubf_dial_allow(1, 0xffffffffu, &out) == RB_DMUBF_DIAL_BAD_MASK, "D6 all bits refused");
}

/* ---- the VRAM write helper, against a fake MM_INDEX chip --------------- */
struct vf {
    uint32_t idx, hi, data;
    uint32_t idx_reads;
    int flip;
    uint32_t mmio_len;
    uint32_t mem[4096];   /* dword-addressed, 16 KB window for the test */
};

static uint32_t vf_rreg(void *ctx, uint32_t off) {
    struct vf *f = (struct vf *)ctx;
    uint32_t dw = off / 4u;
    if (dw == RB_mmMM_INDEX) {
        f->idx_reads++;
        return (f->flip && f->idx_reads > 1u) ? (f->idx ^ 1u) : f->idx;
    }
    if (dw == RB_mmMM_INDEX_HI) return f->hi;
    if (dw == RB_mmMM_DATA) {
        uint64_t p = ((uint64_t)f->hi << 31) | (uint64_t)(f->idx & 0x7fffffffu);
        return (p >> 2) < 4096u ? f->mem[p >> 2] : 0u;
    }
    return 0u;
}

static void vf_wreg(void *ctx, uint32_t off, uint32_t v) {
    struct vf *f = (struct vf *)ctx;
    uint32_t dw = off / 4u;
    if (dw == RB_mmMM_INDEX)         f->idx = v;
    else if (dw == RB_mmMM_INDEX_HI) f->hi = v;
    else if (dw == RB_mmMM_DATA) {
        uint64_t p = ((uint64_t)f->hi << 31) | (uint64_t)(f->idx & 0x7fffffffu);
        if ((p >> 2) < 4096u) f->mem[p >> 2] = v;
    }
}

static struct rb_hw vf_hw(struct vf *f) {
    struct rb_hw hw;
    memset(&hw, 0, sizeof(hw));
    hw.ctx = f;
    hw.mmio_len = f->mmio_len;
    hw.rreg = vf_rreg;
    hw.wreg = vf_wreg;
    return hw;
}

static void test_vram_write(void) {
    struct vf f;
    struct rb_hw hw;
    uint32_t rc;
    memset(&f, 0, sizeof(f));
    f.mmio_len = 0x10000u;
    hw = vf_hw(&f);

    /* 3bnd-ec: the helper writes the filter's own ring only. A position below the ring
     * is refused, and an in-ring write is accepted (the model window is 16 KB, so the
     * landing is not checked here; the restore is). */
    rc = rb_dmubf_vram_write_dw(&hw, 0x0040ull, 0xabcdu);
    ck(rc == RB_DMUBF_WR_BADPOS, "V1 a position below the ring is refused, not written");
    rc = rb_dmubf_vram_write_dw(&hw, RB_DMUBF_RING_VRAM + 0x40ull, 0xabcdu);
    ck(rc == RB_DMUBF_WR_OK, "V1 aligned in-ring write accepted");
    ck(f.idx == 0u && f.hi == 0u, "V1 MM_INDEX pair restored");
    ck(rb_dmubf_vram_write_dw(&hw, RB_DMUBF_RING_VRAM + RB_DMUBF_RING_BYTES, 1u) == RB_DMUBF_WR_BADPOS,
       "V1b one dword past the ring end refused (3bnd-ec)");
    ck(rb_dmubf_vram_write_dw(&hw, RB_DMUBF_RING_VRAM - 4ull, 1u) == RB_DMUBF_WR_BADPOS,
       "V1c one dword below the ring refused (3bnd-ec)");
    ck(rb_dmubf_vram_write_dw(&hw, RB_DMUBF_RING_VRAM + RB_DMUBF_RING_BYTES - 4ull, 1u) == RB_DMUBF_WR_OK,
       "V1d last dword of the ring accepted (3bnd-ec)");

    ck(rb_dmubf_vram_write_dw(&hw, 0x0042ull, 1u) == RB_DMUBF_WR_BADPOS, "V2 unaligned position refused");
    ck(rb_dmubf_vram_write_dw(&hw, 0x100000000ull, 1u) == RB_DMUBF_WR_BADPOS, "V3 position above 4 GB refused");
    ck(rb_dmubf_vram_write_dw(NULL, 0x40ull, 1u) == RB_DMUBF_WR_NOHW, "V4 no hardware refused");

    f.mmio_len = 0x18u;   /* MM_DATA at dword 1 is byte 4, but INDEX_HI at dword 6 is byte 24: out of window */
    hw = vf_hw(&f);
    ck(rb_dmubf_vram_write_dw(&hw, RB_DMUBF_RING_VRAM + 0x40ull, 1u) == RB_DMUBF_WR_NOWIN, "V5 MM window too small refused");

    memset(&f, 0, sizeof(f));
    f.mmio_len = 0x10000u;
    f.flip = 1;
    hw = vf_hw(&f);
    rc = rb_dmubf_vram_write_dw(&hw, RB_DMUBF_RING_VRAM + 0x40ull, 0x55u);
    ck(rc == RB_DMUBF_WR_RESTORE, "V6 MM_INDEX that does not restore is reported");

    /* V7: a hardware handle with no read accessor is refused, not used. */
    hw = vf_hw(&f);
    hw.rreg = NULL;
    ck(rb_dmubf_vram_write_dw(&hw, 0x40ull, 1u) == RB_DMUBF_WR_NOHW, "V7 handle without rreg refused");
    hw = vf_hw(&f);
    hw.wreg = NULL;
    ck(rb_dmubf_vram_write_dw(&hw, 0x40ull, 1u) == RB_DMUBF_WR_NOHW, "V8 handle without wreg refused");
}

/* ---- 3bnd-w: the newest non-null commands (RBDMUBFLast) ----------------- */
static void test_last_ring(void) {
    uint8_t b[64];
    rb_dmubf_io_t io = io_fake();
    rb_dmubf_t *st;
    static uint32_t pk[RB_DMUBF_LAST_PACK_DW];
    uint32_t out = 0u, code, i, w, old, nw, k, want_off;

    /* L1: six slots: xmit, xmit, xmit, NULL, panel LVTMA (refused), xmit. The
     * NULL slot is not kept; the refused panel command is, as read. */
    ring_reset();
    for (i = 0; i < 3; i++) { xmit_captured(b); ring_put(i * 64u, b); }
    clear_slot(b);
    ring_put(3u * 64u, b);
    clear_slot(b); b[0] = 0x80; b[1] = 15; b[3] = 0x10; b[4] = 0x55;
    ring_put(4u * 64u, b);
    xmit_captured(b); ring_put(5u * 64u, b);
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    rb_dmubf_set_now(st, 777u);
    code = rb_dmubf_walk(st, &io, 6u * 64u, &out);
    ck(code == RB_DMUBF_W_OK && out == 6u * 64u, "L1 walk unchanged by the ring");
    ck(st->n == 6u, "L1 the first-256 log still holds every slot read");
    ck(st->passed[RB_DMUBF_C_XMIT] == 4u && st->nulled[RB_DMUBF_C_OTHER] == 1u,
       "L1 decisions unchanged: four xmit pass, one panel command nulled");
    ck(st->last_n == 5u && st->last_held == 5u && st->last_head == 5u,
       "L1 five non-null commands kept, NULL slot not counted");
    ck(st->last[0][0] == 0u && st->last[1][0] == 64u && st->last[2][0] == 128u &&
       st->last[3][0] == 256u && st->last[4][0] == 320u,
       "L1 offsets in arrival order, the NULL slot at 192 is skipped");
    ck((st->last[0][1] & 0xffu) == RB_DMUBF_P_PASS && ((st->last[0][1] >> 8) & 0xffu) == RB_DMUBF_A_PASS &&
       ((st->last[0][1] >> 16) & 0xffu) == RB_DMUBF_C_XMIT,
       "L1 verdict word of a passed transmitter: pass, action PASS, class XMIT");
    ck(((st->last[3][1] >> 8) & 0xffu) == RB_DMUBF_A_NULLED &&
       ((st->last[3][1] >> 16) & 0xffu) == RB_DMUBF_C_OTHER,
       "L1 the refused panel command is NULLED and classed OTHER");
    ck(st->last[3][3] == (0x80u | (15u << 8) | (0x10u << 24)) && st->last[3][4] == 0x55u,
       "L1 the refused command is kept AS READ, before the rewrite");
    ck(st->last[0][2] == 777u && st->last[4][2] == 777u, "L1 every entry is stamped with ms");
    ck(st->last[0][2] == st->now_ms, "L1 stamp is the walk's clock");
    rb_dmubf_pack_last(st, pk);
    ck(pk[0] == 5u && pk[1] == 5u && pk[2] == 5u && pk[3] == 777u,
       "L1 packed header: n, held, next, now");
    ck(pk[RB_DMUBF_LAST_HDR + 4u * RB_DMUBF_LAST_DW] == 320u,
       "L1 packed entry 4 offset");

    /* L2: 300 non-null commands over three walks. The ring keeps the newest
     * 256, the count is 300, and the ms stamp follows the walk. */
    ring_reset();
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    for (w = 0u; w < 3u; w++) {
        old = st->passed_wp;
        nw = (old + 100u * 64u) & (RB_DMUBF_RING_BYTES - 1u);
        for (k = 0u; k < 100u; k++) {
            xmit_captured(b);
            ring_put((old + k * 64u) & (RB_DMUBF_RING_BYTES - 1u), b);
        }
        rb_dmubf_set_now(st, 1000u + w);
        code = rb_dmubf_walk(st, &io, nw, &out);
        ck(code == RB_DMUBF_W_OK && out == nw, "L2 walk reaches the new pointer");
    }
    ck(st->last_n == 300u, "L2 non-null commands counted past the ring");
    ck(st->last_held == RB_DMUBF_LAST_CAP && st->last_head == 300u % RB_DMUBF_LAST_CAP,
       "L2 ring full, next slot 44");
    ck(st->n == RB_DMUBF_REC_CAP && st->dropped == 300u - RB_DMUBF_REC_CAP,
       "L2 the first-256 log is unchanged: first 256, rest dropped");
    /* Slot 43 holds absolute command 299 (the newest), at ring offset 299*64. */
    want_off = (299u * 64u) & (RB_DMUBF_RING_BYTES - 1u);
    ck(st->last[43][0] == want_off && st->last[43][2] == 1002u,
       "L2 newest entry: offset and ms of walk 3");
    /* Slot 44 holds absolute command 44 (the oldest kept, 300 - 256). */
    ck(st->last[44][0] == ((44u * 64u) & (RB_DMUBF_RING_BYTES - 1u)) && st->last[44][2] == 1000u,
       "L2 oldest kept entry: offset and ms of walk 1");
    rb_dmubf_pack_last(st, pk);
    ck(pk[0] == 300u && pk[1] == RB_DMUBF_LAST_CAP && pk[2] == 44u,
       "L2 packed header for a wrapped ring");

    /* L3: a NULL-only walk leaves the ring empty and the count at zero. */
    ring_reset();
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    rb_dmubf_set_now(st, 5u);
    code = rb_dmubf_walk(st, &io, 3u * 64u, &out);
    ck(code == RB_DMUBF_W_OK && st->n == 3u, "L3 NULL slots are walked and logged in the first log");
    ck(st->last_n == 0u && st->last_held == 0u, "L3 no non-null command, no ring entry");

    /* L4: a slot that cannot be read is not a command and is not kept. */
    ring_reset();
    xmit_captured(b); ring_put(0u, b);
    xmit_captured(b); ring_put(64u, b);
    fault_read_off = 64;
    st = st_new(RB_DMUBF_MASK_DEFAULT, 0u);
    code = rb_dmubf_walk(st, &io, 128u, &out);
    ck(code == RB_DMUBF_W_READ && out == 64u, "L4 unreadable slot stops the walk");
    ck(st->last_n == 1u && st->last[0][0] == 0u, "L4 the readable command is kept, the failed read is not");
    fault_read_off = -1;
}

/* 3bnd-fx: the DMCUB region move (src/common/rb_dmubrgn.h). */
static void test_region(void) {
    uint8_t fn[RB_DMUBRGN_SITE + RB_DMUBRGN_SITE_LEN];
    static const uint8_t site[RB_DMUBRGN_SITE_LEN] = {
        0xba, 0, 0, 0x40, 0, 0xb9, 0, 0, 0x10, 0, 0x4c, 0x89, 0xf7, 0xbe, 0x0e, 0, 0, 0 };
    const uint64_t base = 0xf400000000ull;
    uint64_t off, size;

    memset(fn, 0x90, sizeof(fn));
    memcpy(fn + RB_DMUBRGN_SITE, site, sizeof(site));
    ck(rb_dmubrgn_check(fn, sizeof(fn), 1) == RB_DMUBRGN_OK, "R1 the measured site accepted");
    ck(rb_dmubrgn_check(fn, sizeof(fn), 0) == RB_DMUBRGN_OFF, "R2 not armed");
    ck(rb_dmubrgn_check(NULL, 0, 1) == RB_DMUBRGN_NOSYM, "R3 no symbol");
    ck(rb_dmubrgn_check(fn, sizeof(fn) - 1u, 1) == RB_DMUBRGN_NOSYM, "R4 site past the kext end");
    fn[RB_DMUBRGN_SITE + 14] = 0x0d;   /* another selector */
    ck(rb_dmubrgn_check(fn, sizeof(fn), 1) == RB_DMUBRGN_BYTES, "R5 another selector refused");

    off = base; size = RB_DMUBRGN_NDRV1;
    ck(rb_dmubrgn_resv(RB_DMUBRGN_NDRV1_WIDE, 0, base, &off, &size) == 1 && off == base &&
       size == RB_DMUBRGN_NDRV1_WIDE, "R6 first reservation widened");
    ck(off + size >= base + RB_DMUBRGN_MOVED + RB_DMUBRGN_SIZE, "R7 it covers the moved region");
    off = base + RB_DMUBRGN_NDRV1; size = RB_DMUBRGN_NDRV2;
    ck(rb_dmubrgn_resv(RB_DMUBRGN_NDRV1_WIDE, 0, base, &off, &size) == 2 && off == base + RB_DMUBRGN_NDRV1_WIDE &&
       size == RB_DMUBRGN_NDRV2, "R8 second reservation starts above it");
    off = base; size = RB_DMUBRGN_NDRV1;
    ck(rb_dmubrgn_resv(0, 0, base, &off, &size) == 0 && size == RB_DMUBRGN_NDRV1, "R9 not armed");
    ck(rb_dmubrgn_resv(RB_DMUBRGN_NDRV1_WIDE, 0x1e, base, &off, &size) == 0 && size == RB_DMUBRGN_NDRV1,
       "R10 another originator untouched");
    off = base + 0x1000000ull; size = 0x7e9000ull;
    ck(rb_dmubrgn_resv(RB_DMUBRGN_NDRV1_WIDE, 0, base, &off, &size) == 0 && size == 0x7e9000ull, "R11 other sizes untouched");

    /* The ring the filter writes follows the region. */
    ck(RB_DMUBF_RING_VRAM == 0x4aae00ull, "R12 stock ring position");
    rb_dmubrgn_base = RB_DMUBRGN_MOVED;
    ck(RB_DMUBF_RING_VRAM == 0x9aae00ull && RB_DMUBWSUB_VRAM_POS == 0x9aae00ull, "R13 moved ring position");
    rb_dmubrgn_base = RB_DMUBRGN_STOCK;
    ck(RB_DMUBRGN_MOVED >= 0x7e9000u, "R14 the new position is above the 1080p console picture");
}

int dmubfilter_tests(void) {
    fails = 0;
    test_classify();
    test_walk();
    test_dial();
    test_vram_write();
    test_last_ring();
    test_region();
    printf("dmubfilter: %s (%d fail)\n", fails ? "FAILED" : "ok", fails);
    return fails ? 1 : 0;
}

#ifdef DMUBFILTER_STANDALONE
int main(void) { return dmubfilter_tests(); }
#endif
