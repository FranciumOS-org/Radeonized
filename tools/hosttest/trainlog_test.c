/* 3bnd-w: the DisplayPort training log (src/common/rb_trainlog.h).
 *
 * Every guard has a case that only passes when that guard is present (rule 48).
 * Break-it copies (one guard removed each, sed on a scratch copy of the header)
 * are run by hand and recorded in journal 3bnd-w.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "../../src/common/rb_trainlog.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL trainlog: %s\n", what); fails++; }
}

/* ---- a fake snapshot reader -------------------------------------------- */
static int snap_calls;
static int snap_fail;
static int fake_snap(void *ctx, uint32_t *out) {
    uint32_t i;
    (void)ctx;
    if (snap_fail)
        return 1;
    snap_calls++;
    for (i = 0u; i < RB_TRAIN_SNAP_N; i++)
        out[i] = 0x1000u + i + 0x100u * (uint32_t)snap_calls;
    return 0;
}

static rb_train_io_t io_on(void) {
    rb_train_io_t io;
    io.ctx = NULL;
    io.snap = fake_snap;
    return io;
}

static rb_train_io_t io_off(void) {
    rb_train_io_t io;
    io.ctx = NULL;
    io.snap = NULL;
    return io;
}

static rb_train_t *fresh(void) {
    static rb_train_t st;
    memset(&st, 0, sizeof st);
    snap_calls = 0;
    snap_fail = 0;
    return &st;
}

/* ---- the DAL's side of one transaction --------------------------------- */
static int acc(rb_train_t *st, const rb_train_io_t *io, uint32_t op, uint32_t dw,
               uint32_t val, uint32_t ms) {
    return rb_train_offer(st, io, op, dw, val, ms);
}

/* One request byte: the first is indexed with AUTOINCREMENT_DISABLE, the rest
 * are unindexed writes that auto-increment. */
static void req_byte(rb_train_t *st, const rb_train_io_t *io, uint32_t idx,
                     uint32_t b, int indexed) {
    uint32_t v = (b & 0xffu) << 8;
    if (indexed)
        v |= 0x80000000u | (idx << 16);
    (void)acc(st, io, RB_AUX2_OP_WRITE, RB_TRAIN_SW_DATA, v, 0u);
}

static int go(rb_train_t *st, const rb_train_io_t *io, uint32_t n, uint32_t ms) {
    return acc(st, io, RB_AUX2_OP_WRITE, RB_TRAIN_SW_CONTROL, (n << 16) | 1u, ms);
}

static void polls(rb_train_t *st, const rb_train_io_t *io, uint32_t n) {
    uint32_t i;
    for (i = 0u; i < n; i++)
        (void)acc(st, io, RB_AUX2_OP_READ, RB_TRAIN_SW_STATUS, 0x1u, 0u);
}

static void reply_setup(rb_train_t *st, const rb_train_io_t *io) {
    (void)acc(st, io, RB_AUX2_OP_WRITE, RB_TRAIN_SW_DATA, 0x1u, 0u);
}

/* Native DPCD read: header then GO; reply bytes are the code then the data. */
static int dpcd_read(rb_train_t *st, const rb_train_io_t *io, uint32_t addr,
                     uint32_t len, const uint8_t *reply, uint32_t nreply, uint32_t ms) {
    uint8_t h[4];
    uint32_t i;
    int pub = 0;
    h[0] = (uint8_t)(0x90u | ((addr >> 16) & 0x0fu));
    h[1] = (uint8_t)(addr >> 8);
    h[2] = (uint8_t)addr;
    h[3] = (uint8_t)(len - 1u);
    for (i = 0u; i < 4u; i++)
        req_byte(st, io, i, h[i], i == 0u);
    pub |= go(st, io, 4u, ms);
    polls(st, io, 3u);
    reply_setup(st, io);
    for (i = 0u; i < nreply; i++)
        pub |= acc(st, io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, (uint32_t)reply[i] << 8, ms);
    return pub;
}

/* Native DPCD write: header, payload, GO; the reply is the code byte only. */
static int dpcd_write(rb_train_t *st, const rb_train_io_t *io, uint32_t addr,
                      const uint8_t *pay, uint32_t n, uint32_t ms) {
    uint8_t h[4];
    uint32_t i, total = 4u + n;
    int pub = 0;
    h[0] = (uint8_t)(0x80u | ((addr >> 16) & 0x0fu));
    h[1] = (uint8_t)(addr >> 8);
    h[2] = (uint8_t)addr;
    h[3] = (uint8_t)(n - 1u);
    for (i = 0u; i < 4u; i++)
        req_byte(st, io, i, h[i], i == 0u);
    for (i = 0u; i < n; i++)
        req_byte(st, io, 4u + i, pay[i], 0);
    pub |= go(st, io, total, ms);
    reply_setup(st, io);
    pub |= acc(st, io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0u, ms);
    return pub;
}

/* ---- decoding helpers for the packed blob ------------------------------ */
static uint32_t ent_w(const uint32_t *w, uint32_t k, uint32_t off) {
    return w[RB_TRAIN_HDR_DW + RB_TRAIN_ENT_DW * k + off];
}

/* ---- cases ------------------------------------------------------------- */

/* T1: a DPCD read of 0x200, 8 bytes. One entry, every field as sent. */
static void case_read_entry(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_on();
    /* ACK code, then the DPCD 0x200..0x207 content as the journal records it. */
    static const uint8_t rep[9] = { 0x00, 0x41, 0x00, 0x01, 0x00, 0x80, 0x00, 0x0c, 0x00 };
    const rb_train_ent_t *e;
    int pub;

    pub = dpcd_read(st, &io, 0x200u, 8u, rep, 9u, 123u);
    ck(st->total == 1u && st->first_n == 1u && st->last_held == 1u, "T1 one entry for one read");
    ck(pub == 1, "T1 the first entry asks for a publish");
    e = &st->first[0];
    ck(e->seq == 1u && e->addr == 0x200u && e->rw == RB_AUX2_OP_READ, "T1 seq, address, rw");
    ck(e->len == 8u && e->ms == 123u, "T1 length and uptime ms");
    ck(e->code == 0u && e->raw0 == 0x00u, "T1 reply code is byte0 >> 4, raw kept");
    ck(e->nreply == 9u && e->ndata == 8u, "T1 reply is code + 8 data");
    ck(e->data[0] == 0x41u && e->data[2] == 0x01u && e->data[4] == 0x80u && e->data[6] == 0x0cu,
       "T1 data bytes in order, after the code");
    ck((e->flags & RB_TRAIN_F_SNAP) != 0u && (e->flags & RB_TRAIN_F_INCOMPLETE) == 0u,
       "T1 a 0x200 read carries a snapshot and is complete");
    ck(e->snap[0] == 0x1000u + 0x100u && e->snap[12] == 0x100cu + 0x100u,
       "T1 snapshot values come from the reader, in order");
    ck(snap_calls == 1, "T1 one snapshot for one snapped entry");
}

/* T2: a write to the training pattern register 0x102. Payload kept, snapshot. */
static void case_write_entry(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_on();
    static const uint8_t pay[1] = { 0x21 };
    int pub;

    pub = dpcd_write(st, &io, 0x102u, pay, 1u, 55u);
    ck(st->total == 1u, "T2 one write entry");
    ck(pub == 1, "T2 a write to 0x102 asks for a publish");
    ck(st->first[0].rw == RB_AUX2_OP_WRITE && st->first[0].addr == 0x102u, "T2 write, 0x102");
    ck(st->first[0].ndata == 1u && st->first[0].data[0] == 0x21u, "T2 payload kept");
    ck(st->first[0].code == 0u && st->first[0].nreply == 1u, "T2 write reply is the code only");
    ck((st->first[0].flags & RB_TRAIN_F_SNAP) != 0u, "T2 0x102 carries a snapshot");
    ck(snap_calls == 1, "T2 one snapshot");
}

/* T3: the filter. Only the listed native DPCD addresses are logged. */
static void case_filter(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    static const uint8_t one[1] = { 0x01 };
    static const uint8_t r8[9] = { 0 };

    /* Logged, each once. */
    (void)dpcd_write(st, &io, 0x600u, one, 1u, 1u);      /* SET_POWER */
    (void)dpcd_write(st, &io, 0xF0000u, one, 1u, 1u);    /* LTTPR range start */
    (void)dpcd_write(st, &io, 0x111u, one, 1u, 1u);      /* last of 0x100..0x111 */
    (void)dpcd_read(st, &io, 0x2201u, 1u, r8, 2u, 1u);
    (void)dpcd_read(st, &io, 0x200Eu, 1u, r8, 2u, 1u);
    ck(st->total == 5u, "T3 the five listed addresses are logged");
    /* Not logged: one step outside each range, and other actions. */
    (void)dpcd_write(st, &io, 0x0FFu, one, 1u, 1u);
    (void)dpcd_write(st, &io, 0x112u, one, 1u, 1u);
    (void)dpcd_write(st, &io, 0xF0100u, one, 1u, 1u);
    (void)dpcd_write(st, &io, 0x601u, one, 1u, 1u);
    (void)dpcd_read(st, &io, 0x208u, 1u, r8, 2u, 1u);
    (void)dpcd_read(st, &io, 0x2202u, 1u, r8, 2u, 1u);
    (void)dpcd_read(st, &io, 0x200Fu, 1u, r8, 2u, 1u);
    (void)dpcd_read(st, &io, 0x1FFu, 1u, r8, 2u, 1u);
    ck(st->total == 5u, "T3 neighbours of the ranges are not logged");
    /* An I2C-over-AUX read at 0x200 is not a native DPCD read. */
    {
        uint32_t k;
        req_byte(st, &io, 0u, 0x10u, 1);           /* I2C READ */
        req_byte(st, &io, 1u, 0x00u, 0);
        req_byte(st, &io, 2u, 0x50u, 0);
        req_byte(st, &io, 3u, 0x00u, 0);
        (void)go(st, &io, 4u, 1u);
        reply_setup(st, &io);
        for (k = 0u; k < 2u; k++)
            (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0u, 1u);
    }
    ck(st->total == 5u && st->stray == 0u, "T3 an I2C-over-AUX transaction is not logged");
    ck(st->events > 0u, "T3 accesses are counted");
}

/* T4: identical reply bytes are all kept (no value-based dedupe). */
static void case_identical_bytes(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    static const uint8_t rep[5] = { 0x00, 0x00, 0x00, 0x00, 0x00 };
    (void)dpcd_read(st, &io, 0x202u, 4u, rep, 5u, 9u);
    ck(st->total == 1u && st->first[0].nreply == 5u, "T4 five identical reply bytes, one entry");
    ck(st->first[0].ndata == 4u, "T4 all four data bytes kept although equal");
    ck(st->first[0].code == 0u, "T4 code 0 is a real code, not a missing one");
    ck(st->first[0].code != RB_TRAIN_CODE_NONE, "T4 code is not the none marker");
}

/* T5: the index. A bit31 write sets the index, and the next unindexed writes
 * auto-increment from there. A missing byte is a bad request, not an entry. */
static void case_index(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();

    /* Index 5, then 6 and 7: a request of 8 bytes with 0..4 unwritten. */
    req_byte(st, &io, 5u, 0x90u, 1);
    req_byte(st, &io, 0u, 0x90u, 0);   /* not indexed: goes to 6, not 0 */
    req_byte(st, &io, 0u, 0x02u, 0);   /* to 7 */
    (void)go(st, &io, 8u, 1u);
    ck(st->badreq == 1u && st->total == 0u, "T5 a request with unwritten bytes is refused");

    /* A full request written in order, index reset to 0 by the GO. */
    (void)dpcd_read(st, &io, 0x200u, 1u, (const uint8_t *)"\x00\x01", 2u, 2u);
    ck(st->total == 1u && st->first[0].addr == 0x200u, "T5 a full request after a bad one");
    ck(st->badreq == 1u, "T5 the good request is not counted as bad");
    /* An indexed byte really is placed by its index: index 0 then index 3. */
    {
        rb_train_t *s2 = fresh();
        req_byte(s2, &io, 0u, 0x90u, 1);
        req_byte(s2, &io, 3u, 0x00u, 1);     /* index 3 written directly */
        req_byte(s2, &io, 0u, 0x02u, 0);     /* goes to 4 */
        req_byte(s2, &io, 0u, 0x00u, 0);     /* goes to 5 */
        ck(s2->req_set == 0x39u, "T5 bit31 selects the slot: bits 0, 3, 4, 5 set");
    }
}

/* T6: a reply read with no reply setup is counted as stray, not logged. */
static void case_stray(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    uint8_t h[4] = { 0x90, 0x02, 0x00, 0x00 };
    uint32_t i;
    for (i = 0u; i < 4u; i++)
        req_byte(st, &io, i, h[i], i == 0u);
    (void)go(st, &io, 4u, 1u);
    (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0x0100u, 1u);
    (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0x0200u, 1u);
    ck(st->stray == 2u, "T6 two reply reads with no setup are stray");
    ck(st->total == 0u && st->pend.nreply == 0u, "T6 nothing is logged from them");
}

/* T7: a new GO while a transaction is open closes it as incomplete. */
static void case_superseded(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    static const uint8_t two[2] = { 0x00, 0x05 };
    uint8_t h[4] = { 0x90, 0x02, 0x02, 0x01 };
    uint32_t i;
    for (i = 0u; i < 4u; i++)
        req_byte(st, &io, i, h[i], i == 0u);
    (void)go(st, &io, 4u, 10u);
    reply_setup(st, &io);
    (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, (uint32_t)two[0] << 8, 10u);
    /* Reply cut short: one byte of two, then a new read. */
    (void)dpcd_read(st, &io, 0x200u, 1u, two, 2u, 20u);
    ck(st->total == 2u, "T7 both transactions are entries");
    ck((st->first[0].flags & RB_TRAIN_F_INCOMPLETE) != 0u, "T7 the cut one is INCOMPLETE");
    ck(st->first[0].code == 0u && st->first[0].nreply == 1u, "T7 the code it did get is kept");
    ck((st->first[1].flags & RB_TRAIN_F_INCOMPLETE) == 0u, "T7 the next one is complete");
}

/* T8: a write whose payload length disagrees with its header. */
static void case_lenmis(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    static const uint8_t pay[3] = { 1, 2, 3 };
    /* Header says one byte, three are sent. */
    uint8_t h[4] = { 0x80, 0x01, 0x02, 0x00 };
    uint32_t i;
    for (i = 0u; i < 4u; i++)
        req_byte(st, &io, i, h[i], i == 0u);
    for (i = 0u; i < 3u; i++)
        req_byte(st, &io, 4u + i, pay[i], 0);
    (void)go(st, &io, 7u, 1u);
    reply_setup(st, &io);
    (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0u, 1u);
    ck(st->total == 1u, "T8 the write is still an entry");
    ck((st->first[0].flags & RB_TRAIN_F_LENMIS) != 0u, "T8 length mismatch is flagged");
    ck(st->first[0].ndata == 3u, "T8 the bytes actually sent are kept");
}

/* T9: a read longer than the 16 kept bytes. */
static void case_trunc(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    uint8_t rep[21];
    uint32_t i;
    for (i = 0u; i < 21u; i++)
        rep[i] = (uint8_t)(i + 1u);
    (void)dpcd_read(st, &io, 0x200u, 20u, rep, 21u, 3u);
    ck(st->total == 1u, "T9 one entry");
    ck((st->first[0].flags & RB_TRAIN_F_TRUNC) != 0u, "T9 truncation is flagged");
    ck(st->first[0].ndata == 16u && st->first[0].nreply == 21u, "T9 16 kept of 21 seen");
    ck(st->first[0].data[15] == 17u && st->first[0].data[0] == 2u,
       "T9 the first 16 data bytes after the code are the ones kept");
    ck((st->first[0].flags & RB_TRAIN_F_INCOMPLETE) == 0u, "T9 the reply is complete");
}

/* T10: the snapshot is taken for the snapped addresses only, and a reader that
 * fails leaves NOSNAP rather than a zero that looks like a reading. */
static void case_snap(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_on();
    static const uint8_t one[1] = { 0x01 };
    static const uint8_t r4[4] = { 0 };

    (void)dpcd_write(st, &io, 0x100u, one, 1u, 1u);    /* not snapped */
    ck(snap_calls == 0, "T10 a write to 0x100 takes no snapshot");
    (void)dpcd_read(st, &io, 0x201u, 1u, r4, 2u, 1u);  /* not snapped */
    ck(snap_calls == 0, "T10 a read of 0x201 takes no snapshot");
    (void)dpcd_read(st, &io, 0x202u, 1u, r4, 2u, 1u);  /* snapped */
    ck(snap_calls == 1, "T10 a read of 0x202 takes one snapshot");
    (void)dpcd_write(st, &io, 0x103u, one, 1u, 1u);    /* snapped */
    ck(snap_calls == 2, "T10 a write to 0x103 takes one snapshot");

    snap_fail = 1;
    (void)dpcd_read(st, &io, 0x200u, 1u, r4, 2u, 2u);
    ck(st->first_n >= 1u, "T10 the failed-snapshot entry was made");
    if (st->first_n >= 1u) {
        ck((st->first[st->first_n - 1u].flags & RB_TRAIN_F_NOSNAP) != 0u,
           "T10 a failed snapshot is NOSNAP");
        ck((st->first[st->first_n - 1u].flags & RB_TRAIN_F_SNAP) == 0u,
           "T10 a failed snapshot is not SNAP");
    }
    snap_fail = 0;

    st = fresh();
    rb_train_io_t none = io_off();
    (void)dpcd_read(st, &none, 0x200u, 1u, r4, 2u, 2u);
    ck(st->first_n >= 1u && (st->first[0].flags & RB_TRAIN_F_NOSNAP) != 0u,
       "T10 wanted but no reader: NOSNAP, not silent");
}

/* T11: the publish cadence. The first entry, every eighth, and training writes. */
static void case_cadence(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    static const uint8_t r4[4] = { 0 };
    static const uint8_t one[1] = { 0x01 };
    uint32_t i;
    int pub[9];
    for (i = 0u; i < 8u; i++)
        pub[i] = dpcd_read(st, &io, 0x201u, 1u, r4, 2u, i);
    ck(pub[0] == 1, "T11 entry 1 publishes");
    ck(pub[1] == 0 && pub[6] == 0, "T11 entries 2..7 do not publish");
    ck(pub[7] == 1, "T11 entry 8 publishes");
    pub[8] = dpcd_write(st, &io, 0x102u, one, 1u, 9u);
    ck(pub[8] == 1, "T11 a training write publishes whatever its number");
    {
        static const uint8_t nack[1] = { 0x10 };
        int pn = dpcd_read(st, &io, 0x202u, 1u, nack, 1u, 10u);
        ck(pn == 1, "T11 a NACK publishes at once, whatever its number");
    }
}

/* T12: the ring keeps the newest 768, `first` keeps the first 128, `total`
 * counts all, and the slot order is what the packer and the decoder expect. */
static void case_ring_wrap(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    static const uint8_t r2[2] = { 0 };
    uint32_t i, n = RB_TRAIN_LAST_CAP + 12u;
    for (i = 0u; i < n; i++)
        (void)dpcd_read(st, &io, 0x201u, 1u, r2, 2u, i);
    ck(st->total == n, "T12 total counts every entry");
    ck(st->last_held == RB_TRAIN_LAST_CAP, "T12 ring is full");
    ck(st->last_head == 12u, "T12 next slot is 12");
    ck(st->first_n == RB_TRAIN_FIRST_CAP && st->first_over == n - RB_TRAIN_FIRST_CAP,
       "T12 first holds 128, the rest are counted as over");
    ck(st->first[0].seq == 1u && st->first[127].seq == 128u, "T12 first is the first 128");
    ck(rb_train_ring_start(st->last_held, st->last_head) == 12u, "T12 oldest is slot 12");
    ck(st->last[12].seq == 13u, "T12 slot 12 holds the oldest kept entry (seq 13)");
    ck(st->last[11].seq == n, "T12 slot 11 holds the newest (seq 780)");
}

/* T13: the packed blobs. The header and an entry read back as sent. */
static void case_pack(void) {
    static uint32_t wl[RB_TRAIN_LAST_DW];
    static uint32_t wf[RB_TRAIN_FIRST_DW];
    rb_train_t *st = fresh();
    rb_train_io_t io = io_on();
    static const uint8_t pay[2] = { 0xAB, 0xCD };
    uint32_t i;

    (void)dpcd_write(st, &io, 0x102u, pay, 2u, 0x1234u);
    rb_train_pack_last(st, wl);
    rb_train_pack_first(st, wf);
    ck(wl[0] == 1u && wl[1] == 1u && wl[2] == 1u, "T13 last header: total, held, next");
    ck(wl[6] == RB_TRAIN_LAST_CAP && wl[7] == RB_TRAIN_VER, "T13 last header: cap, version");
    ck(wf[0] == 1u && wf[1] == 1u && wf[6] == RB_TRAIN_FIRST_CAP, "T13 first header");
    ck(ent_w(wl, 0, 0) == 1u && ent_w(wl, 0, 1) == 0x102u, "T13 entry seq and address");
    ck((ent_w(wl, 0, 2) & 0xffu) == RB_AUX2_OP_WRITE && ((ent_w(wl, 0, 2) >> 8) & 0xffu) == 2u,
       "T13 rw and length word");
    ck(((ent_w(wl, 0, 2) >> 16) & 0xffu) == st->last[0].flags, "T13 flags word");
    ck(ent_w(wl, 0, 3) == 0x1234u, "T13 uptime ms");
    ck((ent_w(wl, 0, 4) & 0xffu) == 0u && ((ent_w(wl, 0, 4) >> 24) & 0xffu) == 2u,
       "T13 code and ndata");
    ck((ent_w(wl, 0, 5) & 0xffffu) == 0xCDABu, "T13 payload bytes packed little-endian");
    for (i = 0u; i < RB_TRAIN_SNAP_N; i++)
        if (ent_w(wl, 0, 9u + i) != 0x1000u + i + 0x100u)
            break;
    ck(i == RB_TRAIN_SNAP_N, "T13 snapshot words follow the data");
    ck(RB_TRAIN_ENT_DW == 9u + RB_TRAIN_SNAP_N &&
       RB_TRAIN_LAST_DW == RB_TRAIN_HDR_DW + 768u * RB_TRAIN_ENT_DW,
       "T13 layout sizes follow the snapshot count (v3)");
    ck(RB_TRAIN_VER == 3u, "T13 version is 3 (18 snapshot dwords)");
}

/* T15: a DEFER reply. The code is the high nibble of byte 0; the raw byte is
 * kept beside it, and a DEFER read with no data still completes on its code. */
static void case_defer(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    static const uint8_t rep[1] = { 0x20 };
    static const uint8_t r1[1] = { 0x10 };         /* NACK: the code alone */
    static const uint8_t ra[2] = { 0x00, 0x07 };   /* ACK with one data byte */
    (void)dpcd_read(st, &io, 0x202u, 1u, rep, 1u, 4u);
    ck(st->total == 1u, "T15 a DEFER read completes on its code");
    ck(st->first[0].code == 2u && st->first[0].raw0 == 0x20u, "T15 DEFER is code 2, raw 0x20");
    ck(st->first[0].ndata == 0u && (st->first[0].flags & RB_TRAIN_F_INCOMPLETE) == 0u,
       "T15 no data kept for a bare code");
    /* NACK: the code alone. The byte after it is not part of this reply. */
    (void)dpcd_read(st, &io, 0x202u, 1u, r1, 1u, 5u);
    ck(st->total == 2u && st->first[1].code == 1u && st->first[1].ndata == 0u,
       "T15 NACK is code 1 and completes with no data");
    ck((st->first[1].flags & RB_TRAIN_F_INCOMPLETE) == 0u, "T15 NACK is complete, not cut short");
    /* ACK with data: complete only after the data. */
    (void)dpcd_read(st, &io, 0x202u, 1u, ra, 2u, 6u);
    ck(st->first[2].code == 0u && st->first[2].ndata == 1u, "T15 ACK waits for its data");
    ck(st->first[2].data[0] == 0x07u, "T15 ACK data kept");
}

/* T16: a read one byte past its reply is recorded on the entry it follows
 * (F_EXTRA and the byte), counted, and is not a stray. */
static void case_extra(void) {
    rb_train_t *st = fresh();
    rb_train_io_t io = io_off();
    static const uint8_t rep[2] = { 0x00, 0x41 };
    (void)dpcd_read(st, &io, 0x200u, 1u, rep, 2u, 1u);
    ck(st->total == 1u && (st->first[0].flags & RB_TRAIN_F_EXTRA) == 0u,
       "T16 an entry with no extra read has no EXTRA flag");
    (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0x4100u, 1u);
    ck((st->first[0].flags & RB_TRAIN_F_EXTRA) != 0u && st->first[0].extra == 0x41u,
       "T16 the extra byte is on the entry it followed (first log)");
    ck((st->last[0].flags & RB_TRAIN_F_EXTRA) != 0u && st->last[0].extra == 0x41u,
       "T16 the extra byte is on the entry it followed (ring)");
    ck(st->extra_n == 1u && st->stray == 0u, "T16 counted once, not a stray");
    (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0x7700u, 1u);
    ck(st->extra_n == 2u && st->first[0].extra == 0x41u,
       "T16 a second extra is counted, the first byte stays");
    /* A new GO forgets it: a read now is not an extra on the old entry. */
    {
        uint8_t h[4] = { 0x90, 0x02, 0x02, 0x00 };
        uint32_t i;
        for (i = 0u; i < 4u; i++)
            req_byte(st, &io, i, h[i], i == 0u);
        (void)go(st, &io, 4u, 2u);
        (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0x0500u, 2u);
    }
    ck(st->extra_n == 2u && st->stray == 1u, "T16 after a new GO a read is a stray, not an extra");

    /* A read after a finished entry, but before the next request starts, is
     * still that reply's extra only until a request byte is written. */
    (void)dpcd_read(st, &io, 0x202u, 1u, rep, 2u, 3u);
    req_byte(st, &io, 0u, 0x90u, 1);
    (void)acc(st, &io, RB_AUX2_OP_READ, RB_TRAIN_SW_DATA, 0x3300u, 3u);
    ck(st->extra_n == 2u, "T16 a read after a request byte is not an extra of the last entry");
}

/* T14: the snapshot table is the 13 registers, all in the DP2/DIG2 block at
 * BASE_IDX 2 (0x34c0), and none is an undefined offset. */
static void case_table(void) {
    static const uint32_t off[RB_TRAIN_SNAP_N] = {
        0x2318u, 0x2317u, 0x231eu, 0x2308u, 0x231du, 0x230fu, 0x2313u,
        0x230cu, 0x228bu, 0x22b0u, 0x22b1u, 0x2319u, 0x230bu,
        0x2291u, 0x228eu, 0x228fu, 0x2af6u, 0x20b1u,   /* 3bnd-y */
    };
    uint32_t i;
    for (i = 0u; i < RB_TRAIN_SNAP_N; i++)
        ck(rb_train_snap_dw(i) == 0x34c0u + off[i], "T14 snapshot dword is base + offset");
    ck(rb_train_snap_dw(RB_TRAIN_SNAP_N) == 0u, "T14 out of range is zero");
}

int trainlog_tests(void) {
    int before = fails;
    case_read_entry();
    case_write_entry();
    case_filter();
    case_identical_bytes();
    case_index();
    case_stray();
    case_superseded();
    case_lenmis();
    case_trunc();
    case_snap();
    case_cadence();
    case_ring_wrap();
    case_pack();
    case_table();
    case_defer();
    case_extra();
    printf("trainlog: %s (%d failures)\n", fails == before ? "ok" : "FAILED", fails - before);
    return fails - before;
}

#ifdef TRAINLOG_TEST_MAIN
int main(void) {
    int n = trainlog_tests();
    return n ? 1 : 0;
}
#endif
