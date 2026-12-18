/* 3bnd-aa: -rbgpudaltps3, the TPS4 bit hidden from the DAL (src/common/rb_tps3.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * The replay drives the state machine with the wire order the DAL uses: request
 * bytes (indexed SW_DATA writes), GO (SW_CONTROL), reply setup, reply reads with
 * the code byte first, then the one extra read the DAL makes after a reply.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_tps3.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL tps3: %s\n", what); fails++; }
}

static void sw_data_write(rb_tps3_t *st, uint32_t idx_first, uint32_t byte, int first) {
    uint32_t v = (byte & 0xffu) << 8;
    if (first)
        v |= 0x80000000u | (idx_first << 16);   /* AUTOINCREMENT_DISABLE, index */
    rb_tps3_write(st, RB_TPS3_SW_DATA, RB_AUX2_OP_WRITE, v);
}

static void go(rb_tps3_t *st, uint32_t count) {
    rb_tps3_write(st, RB_TPS3_SW_CONTROL, RB_AUX2_OP_WRITE, 1u | (count << 16));
}

static void setup(rb_tps3_t *st) {
    rb_tps3_write(st, RB_TPS3_SW_DATA, RB_AUX2_OP_WRITE, 1u);
}

static uint32_t reply_read(rb_tps3_t *st, uint32_t byte) {
    return rb_tps3_read(st, RB_TPS3_SW_DATA, RB_AUX2_OP_READ, (byte & 0xffu) << 8);
}

/* A native read of `len` bytes at `addr`. The DAL sends a header of 4 bytes, GO,
 * reply setup, then the code and the data, then the extra read. `wire` gets the
 * bytes the DAL received (code first). Returns the number of reply bytes read. */
static uint32_t native_read(rb_tps3_t *st, uint32_t addr, uint32_t len,
                            const uint8_t *data, uint8_t code, uint32_t *got,
                            int with_extra) {
    uint32_t i, n = 0;
    uint8_t hdr[4];
    hdr[0] = (uint8_t)(0x90u | ((addr >> 16) & 0xfu));
    hdr[1] = (uint8_t)((addr >> 8) & 0xffu);
    hdr[2] = (uint8_t)(addr & 0xffu);
    hdr[3] = (uint8_t)(len - 1u);
    for (i = 0u; i < 4u; i++)
        sw_data_write(st, 0u, hdr[i], i == 0u);
    go(st, 4u);
    setup(st);
    got[n++] = reply_read(st, code);
    if ((code >> 4) == 0u) {
        for (i = 0u; i < len; i++)
            got[n++] = reply_read(st, data[i]);
        if (with_extra)
            (void)reply_read(st, data[len - 1u]);       /* the DAL's extra read */
    }
    return n;
}

/* R1: a caps read of 0x000..0x00f covers 0x003. Bit 7 of byte 3 goes; the others stay. */
static void case_caps_read(void) {
    static const uint8_t caps[16] = { 0x12, 0x14, 0xc2, 0x81, 0x1d, 0x01, 0x00, 0x00,
                                      0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    rb_tps3_t st; uint32_t got[17]; uint32_t i;
    memset(&st, 0, sizeof st);
    native_read(&st, 0x000u, 16u, caps, 0x00u, got, 1);
    ck(got[0] == 0x0000u, "R1 the reply code is ACK and untouched");
    ck(got[1] == 0x1200u && got[2] == 0x1400u && got[3] == 0xc200u,
       "R1 bytes 0..2 (0x000..0x002) are untouched, TPS3 bit 6 of 0x002 kept");
    ck(got[4] == 0x0100u, "R1 byte 0x003 has bit 7 cleared (0x81 -> 0x01)");
    for (i = 5u; i <= 16u; i++)
        ck(got[i] == ((uint32_t)caps[i - 1u] << 8), "R1 bytes 0x004.. are untouched");
    ck(st.applied == 1u && st.changed == 1u && st.last_addr == 0x3u,
       "R1 applied and changed counted once, at 0x003");
    ck(st.before == 0x81u && st.after == 0x01u, "R1 before and after the byte");
    ck(st.reads == 1u && st.done_n == 1u, "R1 one native read seen and completed");
}

/* R2: the extended copy 0x2200 len 16 covers 0x2203. Only that byte changes. */
static void case_ext_read(void) {
    static const uint8_t ext[16] = { 0x12, 0x14, 0xc2, 0xc1, 0x1d, 0x01, 0x00, 0x00,
                                     0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    rb_tps3_t st; uint32_t got[17]; uint32_t i;
    memset(&st, 0, sizeof st);
    native_read(&st, 0x2200u, 16u, ext, 0x00u, got, 1);
    ck(got[4] == 0x4100u, "R2 extended 0x2203 0xc1 -> 0x41");
    for (i = 1u; i <= 16u; i++)
        if (i != 4u)
            ck(got[i] == ((uint32_t)ext[i - 1u] << 8), "R2 the other extended bytes are untouched");
    ck(st.last_addr == 0x2203u, "R2 last address is 0x2203");
}

/* R3: a read that starts at 0x002 covers 0x003 at its second byte. */
static void case_offset_read(void) {
    static const uint8_t two[2] = { 0xc2, 0x81 };
    rb_tps3_t st; uint32_t got[3];
    memset(&st, 0, sizeof st);
    native_read(&st, 0x002u, 2u, two, 0x00u, got, 1);
    ck(got[1] == 0xc200u, "R3 a read starting at 0x002 leaves byte 0 alone");
    ck(got[2] == 0x0100u, "R3 the byte at 0x003 is the second data byte and is cleared");
}

/* R4: reads that do not cover 0x003 or 0x2203 are never changed. */
static void case_other_reads(void) {
    static const uint8_t lane[4] = { 0x01, 0x81, 0x00, 0x00 };
    rb_tps3_t st; uint32_t got[5];
    memset(&st, 0, sizeof st);
    native_read(&st, 0x004u, 4u, lane, 0x00u, got, 1);
    ck(got[1] == 0x0100u && got[2] == 0x8100u && got[3] == 0x0000u,
       "R4 a read at 0x004 leaves 0x005 (0x81) alone");
    ck(st.applied == 0u, "R4 no byte applied for 0x004..0x007");
    native_read(&st, 0x0100u, 1u, lane, 0x00u, got, 1);
    ck(got[1] == 0x0100u, "R4 0x100 is untouched");
    memset(&st, 0, sizeof st);
    native_read(&st, 0x2201u, 4u, lane, 0x00u, got, 1);
    ck(got[1] == 0x0100u && got[2] == 0x8100u,
       "R4 0x2201 and 0x2202 are untouched by a read that covers 0x2203");
    ck(got[3] == 0x0000u && st.applied == 1u && st.changed == 0u,
       "R4 0x2203 is the one target: applied, and bit 7 was already clear");
}

/* R5: the extra read after a reply that covered 0x003 is not changed. A read of
 * 0x000 len 3 has 0x003 as its extra byte, and that byte is not in the reply. */
static void case_extra_untouched(void) {
    static const uint8_t caps3[3] = { 0x12, 0x14, 0xc2 };
    rb_tps3_t st; uint32_t got[4];
    uint32_t extra;
    memset(&st, 0, sizeof st);
    native_read(&st, 0x000u, 3u, caps3, 0x00u, got, 0);
    ck(st.done_n == 1u && st.txn == 0u, "R5 the reply completes on its last data byte");
    extra = reply_read(&st, 0x81u);                 /* the extra read, at address 0x003 */
    ck(extra == 0x8100u, "R5 the extra read is returned untouched");
    ck(st.applied == 0u, "R5 the extra read does not count as an applied byte");
}

/* R6: NACK and DEFER replies are untouched; the retry that ACKs is changed. */
static void case_nack_defer_retry(void) {
    static const uint8_t caps[4] = { 0x12, 0x14, 0xc2, 0x81 };
    rb_tps3_t st; uint32_t got[6];
    memset(&st, 0, sizeof st);
    native_read(&st, 0x000u, 4u, caps, 0x10u, got, 0);       /* NACK */
    ck(got[0] == 0x1000u && st.applied == 0u, "R6 a NACK reply is untouched");
    native_read(&st, 0x000u, 4u, caps, 0x20u, got, 0);       /* DEFER */
    ck(got[0] == 0x2000u && st.applied == 0u, "R6 a DEFER reply is untouched");
    native_read(&st, 0x000u, 4u, caps, 0x00u, got, 1);       /* retry, ACK */
    ck(got[4] == 0x0100u && st.applied == 1u, "R6 the ACK retry is changed");
    ck(st.reads == 3u && st.done_n == 3u, "R6 each attempt is its own read");
}

/* R14: a NACK on a read of 0x003 is final: a data-looking read after it is
 * the DAL's own byte, not a reply, and is untouched. */
static void case_nack_final(void) {
    rb_tps3_t st; uint32_t i, got;
    uint8_t h[4] = { 0x90u, 0x00u, 0x00u, 0x03u };
    memset(&st, 0, sizeof st);
    for (i = 0u; i < 4u; i++)
        sw_data_write(&st, 0u, h[i], i == 0u);
    go(&st, 4u);
    setup(&st);
    (void)reply_read(&st, 0x10u);                    /* NACK */
    got = reply_read(&st, 0x81u);
    ck(got == 0x8100u && st.applied == 0u && st.txn == 0u,
       "R14 after a NACK nothing is a reply byte");
}

/* R15: a read the DAL abandons mid-reply, then a transaction that is not a
 * native read: the abandoned read must not reach the new reply. */
static void case_abandoned(void) {
    rb_tps3_t st; uint32_t i, got;
    uint8_t h[4] = { 0x90u, 0x00u, 0x03u, 0x00u };
    uint8_t hi[4] = { 0x10u, 0x00u, 0x03u, 0x00u };  /* I2C read of 0x003 */
    memset(&st, 0, sizeof st);
    for (i = 0u; i < 4u; i++)
        sw_data_write(&st, 0u, h[i], i == 0u);
    go(&st, 4u);
    setup(&st);
    (void)reply_read(&st, 0x00u);                     /* code only, then abandoned */
    for (i = 0u; i < 4u; i++)
        sw_data_write(&st, 0u, hi[i], i == 0u);
    go(&st, 4u);
    setup(&st);
    (void)reply_read(&st, 0x00u);
    got = reply_read(&st, 0x81u);
    ck(got == 0x8100u && st.applied == 0u,
       "R15 an abandoned native read does not change the next, non-native reply");
}

/* R7: a DAL that already sees bit 7 clear: applied counts, changed does not. */
static void case_already_clear(void) {
    static const uint8_t caps[4] = { 0x12, 0x14, 0xc2, 0x01 };
    rb_tps3_t st; uint32_t got[5];
    memset(&st, 0, sizeof st);
    native_read(&st, 0x000u, 4u, caps, 0x00u, got, 1);
    ck(got[4] == 0x0100u, "R7 a clear bit 7 stays clear");
    ck(st.applied == 1u && st.changed == 0u, "R7 applied counts it, changed does not");
}

/* R8: I2C-over-AUX, native writes and stray reads are never changed. */
static void case_not_native_read(void) {
    rb_tps3_t st; uint32_t got;
    uint32_t i;
    uint8_t hdr_i2c[4] = { 0x10u, 0x00u, 0x03u, 0x00u };   /* I2C read of 0x003, not 0x9 */
    uint8_t hdr_w[4]   = { 0x80u, 0x00u, 0x03u, 0x00u };   /* native WRITE to 0x003 */
    memset(&st, 0, sizeof st);
    for (i = 0u; i < 4u; i++)
        sw_data_write(&st, 0u, hdr_i2c[i], i == 0u);
    go(&st, 4u);
    setup(&st);
    got = reply_read(&st, 0x00u);
    got = reply_read(&st, 0x81u);
    ck(got == 0x8100u && st.applied == 0u, "R8 an I2C-over-AUX read is untouched");
    memset(&st, 0, sizeof st);
    for (i = 0u; i < 4u; i++)
        sw_data_write(&st, 0u, hdr_w[i], i == 0u);
    go(&st, 4u);
    setup(&st);
    got = reply_read(&st, 0x00u);
    ck(st.reads == 0u && st.applied == 0u, "R8 a native write is not a read: nothing applied");
    /* A stray read before reply setup is not a reply byte. */
    memset(&st, 0, sizeof st);
    {
        static const uint8_t caps[4] = { 0x12, 0x14, 0xc2, 0x81 };
        uint8_t h[4] = { 0x90u, 0x00u, 0x00u, 0x03u };
        uint32_t k;
        for (k = 0u; k < 4u; k++)
            sw_data_write(&st, 0u, h[k], k == 0u);
        go(&st, 4u);
        got = reply_read(&st, 0x81u);                     /* before setup: stray */
        ck(got == 0x8100u && st.applied == 0u && st.txn == 1u,
           "R8 a read before reply setup is a stray, not the reply code");
        setup(&st);
        (void)reply_read(&st, 0x00u);
        (void)caps;
        for (k = 0u; k < 4u; k++)
            (void)reply_read(&st, caps[k]);
        ck(st.applied == 1u, "R8 after setup the reply is read and the target changed");
    }
}

/* R9: an incomplete request (a byte not written) is not a native read. */
static void case_incomplete_request(void) {
    rb_tps3_t st; uint32_t got;
    memset(&st, 0, sizeof st);
    sw_data_write(&st, 0u, 0x90u, 1);
    sw_data_write(&st, 0u, 0x00u, 0);
    sw_data_write(&st, 0u, 0x00u, 0);
    /* index 3 never written: the GO covers 4 bytes, one missing */
    go(&st, 4u);
    setup(&st);
    got = reply_read(&st, 0x00u);
    got = reply_read(&st, 0x12u);
    ck(st.reads == 0u && st.txn == 0u, "R9 a request with a missing byte is not a read");
    (void)got;
}

/* R10: the change is bit 7 only, in the byte and in the dword. */
static void case_bit_only(void) {
    rb_tps3_t st; uint32_t out;
    memset(&st, 0, sizeof st);
    {
        uint8_t h[4] = { 0x90u, 0x00u, 0x03u, 0x00u };   /* one byte at 0x003 */
        uint32_t k;
        for (k = 0u; k < 4u; k++)
            sw_data_write(&st, 0u, h[k], k == 0u);
        go(&st, 4u);
        setup(&st);
        (void)reply_read(&st, 0x00u);
        out = rb_tps3_read(&st, RB_TPS3_SW_DATA, RB_AUX2_OP_READ, 0xdeadff00u);
        ck(out == 0xdead7f00u, "R10 bit 15 of the dword is the only bit that moves");
    }
}

/* R11: every write is only read, never changed; a write does not change state. */
static void case_writes_passthrough(void) {
    rb_tps3_t st; uint32_t out;
    memset(&st, 0, sizeof st);
    {
        uint8_t h[4] = { 0x90u, 0x00u, 0x03u, 0x00u };   /* one byte, at 0x003 */
        uint32_t k;
        for (k = 0u; k < 4u; k++)
            sw_data_write(&st, 0u, h[k], k == 0u);
        go(&st, 4u);
        setup(&st);
        (void)reply_read(&st, 0x00u);
        out = rb_tps3_read(&st, RB_TPS3_SW_DATA, RB_AUX2_OP_WRITE, 0x8100u);
        ck(out == 0x8100u && st.applied == 0u,
           "R11 a write-op value is returned as is, even mid-reply on 0x003");
    }
}

/* R12: only the AUX2 SW_DATA dword matters. Another dword is never changed. */
static void case_other_dword(void) {
    rb_tps3_t st; uint32_t out;
    memset(&st, 0, sizeof st);
    {
        uint8_t h[4] = { 0x90u, 0x00u, 0x00u, 0x03u };
        uint32_t k;
        for (k = 0u; k < 4u; k++)
            sw_data_write(&st, 0u, h[k], k == 0u);
        go(&st, 4u);
        setup(&st);
        (void)reply_read(&st, 0x00u);
        out = rb_tps3_read(&st, 0x5448u, RB_AUX2_OP_READ, 0x8100u);
        ck(out == 0x8100u, "R12 another AUX dword is never changed");
        ck(st.pos == 1u, "R12 another dword does not advance the reply");
    }
}

/* R13: the target set is exactly the two named addresses. */
static void case_target_set(void) {
    uint32_t a;
    ck(rb_tps3_is_target(0x00003u), "R13 0x003 is a target");
    ck(rb_tps3_is_target(0x02203u), "R13 0x2203 is a target");
    ck(!rb_tps3_is_target(0x00002u) && !rb_tps3_is_target(0x00004u), "R13 0x002 and 0x004 are not");
    ck(!rb_tps3_is_target(0x02202u) && !rb_tps3_is_target(0x02204u), "R13 0x2202 and 0x2204 are not");
    ck(!rb_tps3_is_target(0x10003u) && !rb_tps3_is_target(0x00013u), "R13 the same low bits elsewhere are not");
    for (a = 0u; a < 0x3000u; a++) {
        if (rb_tps3_is_target(a) != (a == 0x00003u || a == 0x02203u))
            ck(0, "R13 the target set is exactly 0x003 and 0x2203");
    }
}

int tps3_tests(void) {
    int before = fails;
    case_caps_read();
    case_ext_read();
    case_offset_read();
    case_other_reads();
    case_extra_untouched();
    case_nack_defer_retry();
    case_already_clear();
    case_not_native_read();
    case_incomplete_request();
    case_bit_only();
    case_writes_passthrough();
    case_nack_final();
    case_abandoned();
    case_other_dword();
    case_target_set();
    printf("tps3: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef TPS3_TEST_MAIN
int main(void) {
    int n = tps3_tests();
    return n != 0;
}
#endif
