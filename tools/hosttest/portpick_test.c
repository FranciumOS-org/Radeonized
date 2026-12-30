/* portpick_test.c - rb_portpick.h against a synthetic display object table,
 * every refusal provoked, then truncations and random bytes with the buffer
 * flush against an unmapped page so an overread faults (ASan is broken on this
 * toolchain). The real ROM is checked only when firmware/ has it.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>
#include "rb_portpick.h"

static int fails;
static void ok(int cond, const char *what)
{
    if (cond) { printf("ok   %s\n", what); }
    else      { printf("FAIL %s\n", what); fails++; }
}

#define ROMSZ  0x800u
#define HDR    0x60u
#define MDT    0x100u
#define DOI    0x200u

/* object ids: type<<12 | enum<<8 | id */
#define C_EDP   0x3114u
#define C_DP(n) (0x3013u | ((uint32_t)(n) << 8))
#define C_HDMI  0x310Cu
#define C_DVI   0x3103u
#define C_USBC  0x3117u
#define E_A     0x211Eu
#define E_B     0x221Eu
#define E_C     0x2120u
#define E_D     0x2220u
#define E_E     0x2121u
#define E_F     0x2221u

struct path {
    uint32_t conn, enc;
    int pin;        /* HPD pin_id, -1 = no record */
    int i2c;        /* i2c_id,     -1 = no record */
    uint32_t caps;  /* 0 = no encoder cap record  */
};

/* The shape this board has: panel, then DP on B..E, then a generic object. */
static const struct path board[] = {
    { C_EDP,   E_A, 1, 0x90, 0x00f },
    { C_DP(1), E_B, 2, 0x91, 0x03f },
    { C_DP(2), E_C, 3, 0x92, 0x213f },
    { C_DP(3), E_D, 4, 0x93, 0x13f },
    { C_DP(4), E_E, 5, 0x94, 0x13f },
    { 0x7103u, 0,  -1,   -1, 0 },
};
#define NBOARD 6u

static void w16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void build(uint8_t *b, const struct path *p, uint32_t n)
{
    uint32_t i, r = 8u + n * 16u;       /* records, relative to DOI */

    memset(b, 0, ROMSZ);
    b[0] = 0x55; b[1] = 0xAA; b[2] = 3;
    w16(b + 0x48, HDR);
    memcpy(b + HDR + 4, "ATOM", 4);
    w16(b + HDR + 0x20, MDT);
    w16(b + MDT, 4 + 35 * 2);
    w16(b + MDT + 4 + 22 * 2, DOI);
    b[DOI + 2] = 1; b[DOI + 3] = 4; b[DOI + 6] = (uint8_t)n;

    for (i = 0; i < n; i++) {
        uint8_t *e = b + DOI + 8 + i * 16;
        w16(e, p[i].conn);
        w16(e + 4, p[i].enc);
        w16(e + 2, r);
        if (p[i].i2c >= 0) {
            b[DOI + r] = 1; b[DOI + r + 1] = 4;
            b[DOI + r + 2] = (uint8_t)p[i].i2c;
            r += 4;
        }
        if (p[i].pin >= 0) {
            b[DOI + r] = 2; b[DOI + r + 1] = 4;
            b[DOI + r + 2] = (uint8_t)p[i].pin;
            r += 4;
        }
        b[DOI + r++] = 0xFF;
        w16(e + 8, r);
        if (p[i].caps) {
            b[DOI + r] = 20; b[DOI + r + 1] = 6;
            w16(b + DOI + r + 2, p[i].caps);
            r += 6;
        }
        b[DOI + r++] = 0xFF;
    }
    w16(b + DOI, r);
}

static uint8_t rom[ROMSZ];
static const rb_portpick_t canary = { 0x5a5a5a5au, 0x5a5a5a5au, 0x5a5a5a5au,
                                      0x5a5a5a5au, 0x5a5a5a5au };

/* Run on `rom`; a refusal must leave *out alone. */
static uint32_t pick(uint32_t sense, uint32_t en, int forced, rb_portpick_t *o)
{
    uint32_t rc;
    *o = canary;
    rc = rb_portpick(rom, ROMSZ, sense, en, forced, o);
    if (rc != RB_PORTPICK_OK && memcmp(o, &canary, sizeof(canary)) != 0) {
        printf("FAIL refusal %u wrote to *out\n", rc);
        fails++;
    }
    return rc;
}

/* The board table with path `at` replaced. */
static uint32_t with(uint32_t at, struct path r, int forced)
{
    struct path p[NBOARD];
    rb_portpick_t o;
    memcpy(p, board, sizeof(p));
    p[at] = r;
    build(rom, p, NBOARD);
    return pick(0x5, 0x1f, forced, &o);
}

/* ---- fuzz: buffer ends exactly at a PROT_NONE page ---- */
static uint8_t *guard_end;

static uint32_t fuzz_one(const uint8_t *src, uint32_t len, uint32_t sense,
                         int forced, int *bad)
{
    uint8_t *b = guard_end - len;
    rb_portpick_t o = canary;
    uint32_t rc;

    memcpy(b, src, len);
    rc = rb_portpick(b, len, sense, 0x1f, forced, &o);
    if (rc == RB_PORTPICK_OK) {
        if (o.port < 1 || o.port > 4 || o.aux < 1 || o.aux > 4 ||
            o.hpd < 1 || o.hpd > 4 || o.usbc > 1 ||
            !(o.dp_mask & (1u << o.port)) || (o.dp_mask & ~0x1eu)) {
            (*bad)++;
        }
    } else if (rc > RB_PORTPICK_E_MANY_SINKS ||
               memcmp(&o, &canary, sizeof(o)) != 0) {
        (*bad)++;
    }
    return rc;
}

static uint32_t rnd_state = 0x1681u;
static uint32_t rnd(void)
{
    rnd_state ^= rnd_state << 13;
    rnd_state ^= rnd_state >> 17;
    rnd_state ^= rnd_state << 5;
    return rnd_state;
}

static void fuzz(void)
{
    static uint8_t src[ROMSZ];
    long page = sysconf(_SC_PAGESIZE);
    size_t span = (size_t)page * 2;
    uint8_t *m = mmap(NULL, span + (size_t)page, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANON, -1, 0);
    uint32_t len, full, i, k, accepted = 0;
    int bad = 0;

    if (m == MAP_FAILED || mprotect(m + span, (size_t)page, PROT_NONE) != 0) {
        ok(0, "guard page for the fuzz run");
        return;
    }
    guard_end = m + span;

    build(rom, board, NBOARD);
    full = DOI + rb_portpick_u16(rom + DOI);
    k = 0;
    for (len = 0; len < full; len++) {
        if (fuzz_one(rom, len, 0x5, -1, &bad) == RB_PORTPICK_OK) { k++; }
    }
    ok(k == 0 && bad == 0, "every truncation of the table refuses, in bounds");
    ok(fuzz_one(rom, full, 0x5, -1, &bad) == RB_PORTPICK_OK,
       "...and the exact table length is enough");

    /* Truncated, with the table's own size field shrunk to match, so the
     * record walks themselves meet the end of the buffer. */
    for (len = DOI + 8 + NBOARD * 16; len <= full; len++) {
        memcpy(src, rom, ROMSZ);
        w16(src + DOI, len - DOI);
        (void)fuzz_one(src, len, 0x5, -1, &bad);
    }
    ok(bad == 0, "truncated record chains stay in bounds");

    for (i = 0; i < 200000; i++) {
        uint32_t n = 1 + rnd() % 8;
        memcpy(src, rom, ROMSZ);
        while (n--) {
            uint32_t at = (rnd() & 7) == 0 ? rnd() % full
                                           : DOI + rnd() % (full - DOI);
            if ((rnd() & 15) == 0) { at = (rnd() & 1) ? HDR + 0x20 : MDT + 48; }
            src[at] = (uint8_t)((rnd() & 3) ? rnd() % 24 : rnd());
        }
        len = (rnd() & 1) ? full : rnd() % (ROMSZ + 1);
        if (fuzz_one(src, len, rnd() & 0x3f, (int)(rnd() % 8) - 2, &bad)
            == RB_PORTPICK_OK) { accepted++; }
    }
    ok(bad == 0, "mutated tables: in bounds, sane output, out kept on refusal");
    ok(accepted > 1000, "...and the mutations do reach the accept path");

    for (i = 0; i < 100000; i++) {
        uint32_t j;
        len = rnd() % (ROMSZ + 1);
        for (j = 0; j < ROMSZ; j++) { src[j] = (uint8_t)rnd(); }
        if (i & 1) {        /* valid ROM head, random chain behind it */
            src[0] = 0x55; src[1] = 0xAA;
            w16(src + 0x48, HDR);
            memcpy(src + HDR + 4, "ATOM", 4);
            if (i & 2) {
                w16(src + HDR + 0x20, MDT);
                w16(src + MDT + 4 + 22 * 2, (i & 4) ? DOI : rnd() % ROMSZ);
                src[DOI + 2] = 1; src[DOI + 3] = 4; src[DOI + 6] &= 7;
                w16(src + DOI, rnd() % ROMSZ);
            }
        }
        (void)fuzz_one(src, len, rnd(), (int)(rnd() % 8) - 2, &bad);
    }
    ok(bad == 0, "random bytes: in bounds, out kept on refusal");
    munmap(m, span + (size_t)page);
}

static void real_rom(void)
{
    static uint8_t b[256 * 1024];
    rb_portpick_t o = canary;
    FILE *f = fopen(RB_ATOMBIOS_ROM, "rb");
    uint32_t n, r1, r5, r7;

    if (!f) {
        printf("ok   (no %s in this tree - real-ROM check skipped)\n",
               RB_ATOMBIOS_ROM);
        return;
    }
    n = (uint32_t)fread(b, 1, sizeof(b), f);
    fclose(f);

    r1 = rb_portpick(b, n, 0x1, 0x1f, -1, &o);
    r7 = rb_portpick(b, n, 0xd, 0x1f, -1, &o);
    r5 = rb_portpick(b, n, 0x5, 0x1f, -1, &o);
    printf("     real ROM: sense 0x1 -> %u, 0x5 -> %u (port %u aux %u hpd %u "
           "usbc %u dp 0x%x), 0xd -> %u\n",
           r1, r5, o.port, o.aux, o.hpd, o.usbc, o.dp_mask, r7);
    ok(r1 == RB_PORTPICK_E_NO_SINK, "real ROM, panel only: no sink");
    /* WUJIE 14: this ROM lists HDMI on PHY B and DP on PHY C/D only (dp_mask
     * 0xc), so the two-sink case needs HPD sense bits 2 and 3 (0xd), not 0x7. */
    ok(r5 == RB_PORTPICK_OK && o.port == 2 && o.aux == 2 && o.hpd == 2 &&
       o.usbc == 1 && o.dp_mask == 0xc, "real ROM, sense 0x5: port 2 (PHY C)");
    ok(r7 == RB_PORTPICK_E_MANY_SINKS, "real ROM, two sinks: refused");
}

int portpick_tests(void)
{
    rb_portpick_t o;
    struct path p[NBOARD + 1];
    uint32_t rc;

    printf("\n-- external port picker --\n");

    build(rom, board, NBOARD);
    rc = pick(0x5, 0x1f, -1, &o);
    ok(rc == RB_PORTPICK_OK && o.port == 2 && o.aux == 2 && o.hpd == 2 &&
       o.usbc == 1 && o.dp_mask == 0x1e,
       "panel + sink on PHY C picks port 2, USB-C, DP mask B..E");
    rc = pick(0x2, 0x1f, -1, &o);
    ok(rc == RB_PORTPICK_OK && o.port == 1 && o.usbc == 0,
       "sink on PHY B picks port 1, not USB-C");
    rc = pick(0x10, 0x1f, -1, &o);
    ok(rc == RB_PORTPICK_OK && o.port == 4, "sink on PHY E picks port 4");
    ok(pick(0x1, 0x1f, -1, &o) == RB_PORTPICK_E_NO_SINK,
       "only the panel sensed: E_NO_SINK");
    ok(pick(0x5, 0x1b, -1, &o) == RB_PORTPICK_E_NO_SINK,
       "sensed but HPD not enabled: E_NO_SINK");
    ok(pick(0x1, 0x1f, -1, &o) == RB_PORTPICK_E_NO_SINK &&
       pick(0x0, 0x1f, -1, &o) == RB_PORTPICK_E_NO_SINK,
       "nothing sensed: E_NO_SINK");
    ok(pick(0x7, 0x1f, -1, &o) == RB_PORTPICK_E_MANY_SINKS,
       "two sinks: E_MANY_SINKS");
    rc = pick(0x7, 0x1b, -1, &o);
    ok(rc == RB_PORTPICK_OK && o.port == 1,
       "a sensed but disabled HPD does not count against the other");

    rc = pick(0x0, 0x0, 3, &o);
    ok(rc == RB_PORTPICK_OK && o.port == 3 && o.aux == 3 && o.hpd == 3,
       "forced port 3 needs no sense");
    ok(pick(0x5, 0x1f, 0, &o) == RB_PORTPICK_E_FORCED, "forced PHY A refused");
    ok(pick(0x5, 0x1f, 5, &o) == RB_PORTPICK_E_FORCED, "forced 5 refused");
    ok(pick(0x5, 0x1f, 33, &o) == RB_PORTPICK_E_FORCED, "forced 33 refused");
    ok(pick(0x5, 0x1f, -2, &o) == RB_PORTPICK_E_FORCED, "forced -2 refused");
    ok(pick(0x5, 0x1f, -30, &o) == RB_PORTPICK_E_FORCED,
       "forced -30 refused (would shift onto port 2)");

    /* HDMI, DVI, USBC-id and unknown connectors are never picked. */
    {
        const uint32_t other[4] = { C_HDMI, C_DVI, C_USBC, 0x3199u };
        uint32_t i;
        int good = 1;
        for (i = 0; i < 4; i++) {
            struct path r = { other[i], E_C, 3, 0x92, 0 };
            good &= with(2, r, -1) == RB_PORTPICK_E_NO_SINK;
            good &= with(2, r, 2) == RB_PORTPICK_E_FORCED;
        }
        ok(good, "HDMI/DVI/USBC-id/unknown: not picked, not forceable");
    }
    {
        struct path r = { C_DP(2), E_F, 3, 0x92, 0 };
        ok(with(2, r, -1) == RB_PORTPICK_E_NO_SINK, "DP on PHY F: no candidate");
        r.enc = E_A;
        ok(with(2, r, -1) == RB_PORTPICK_E_NO_SINK, "DP on PHY A: no candidate");
        r.enc = 0x3120u;    /* PHY C's id, but not an encoder object */
        ok(with(2, r, -1) == RB_PORTPICK_E_NO_SINK,
           "a non-encoder object is no PHY");
    }

    /* Only connector-type objects count, whatever their low byte says. */
    {
        struct path r = { 0x7114u, E_A, 1, 0x90, 0 };
        ok(with(5, r, -1) == RB_PORTPICK_OK, "a non-connector is no second eDP");
        r = board[2]; r.conn = 0x2213u;
        ok(with(2, r, -1) == RB_PORTPICK_E_NO_SINK,
           "a non-connector is no DP candidate");
    }

    /* eDP rules, with auto and forced alike */
    {
        struct path r = { C_DP(1), E_B, 2, 0x91, 0 };
        ok(with(0, board[5], -1) == RB_PORTPICK_E_EDP_COUNT, "no eDP refused");
        r = board[0];
        ok(with(5, r, -1) == RB_PORTPICK_E_EDP_COUNT, "two eDP refused");
        ok(with(5, r, 2) == RB_PORTPICK_E_EDP_COUNT,
           "...forcing does not override it");
        r.enc = E_B;
        ok(with(0, r, -1) == RB_PORTPICK_E_EDP_WIRING, "eDP on PHY B refused");
        r = board[0]; r.pin = 2;
        ok(with(0, r, -1) == RB_PORTPICK_E_EDP_WIRING, "eDP on HPD1 refused");
        r = board[0]; r.i2c = 0x91;
        ok(with(0, r, -1) == RB_PORTPICK_E_EDP_WIRING, "eDP on AUX1 refused");
    }

    /* DP wiring */
    {
        struct path r = board[2];
        r.pin = 1;
        ok(with(2, r, -1) == RB_PORTPICK_E_DP_WIRING, "DP on the panel's HPD");
        r.pin = 0;
        ok(with(2, r, -1) == RB_PORTPICK_E_DP_WIRING, "DP with pin_id 0");
        r.pin = 6;
        ok(with(2, r, -1) == RB_PORTPICK_E_DP_WIRING, "DP on HPD instance 5");
        r = board[2]; r.i2c = 0x90;
        ok(with(2, r, -1) == RB_PORTPICK_E_DP_WIRING, "DP on the panel's AUX");
        r.i2c = 0x95;
        ok(with(2, r, -1) == RB_PORTPICK_E_DP_WIRING, "DP on AUX instance 5");
        r = board[2]; r.enc = E_B;
        ok(with(2, r, -1) == RB_PORTPICK_E_DP_WIRING, "two DP on one PHY");
        r = board[2]; r.pin = 2;
        ok(with(2, r, -1) == RB_PORTPICK_E_DP_WIRING, "two DP on one HPD");
        r = board[2]; r.i2c = 0x91;
        ok(with(2, r, -1) == RB_PORTPICK_E_DP_WIRING, "two DP on one AUX");
    }

    /* records */
    {
        struct path r = board[2];
        r.pin = -1;
        ok(with(2, r, -1) == RB_PORTPICK_E_RECORD, "DP without an HPD record");
        r = board[2]; r.i2c = -1;
        ok(with(2, r, -1) == RB_PORTPICK_E_RECORD, "DP without an I2C record");
        r = board[0]; r.pin = -1;
        ok(with(0, r, -1) == RB_PORTPICK_E_RECORD, "eDP without an HPD record");

        build(rom, board, NBOARD);
        w16(rom + DOI + 8 + 2, 0);              /* eDP: no record chain */
        ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_RECORD,
           "record offset 0 is no records, not the table header");
        /* A table header that parses as records: with offset 0 followed, the
         * PHY C path would read AUX 1 / HPD 2 out of it and be accepted. */
        {
            const struct path three[3] = { board[0], board[4], board[2] };
            build(rom, three, 3);
            w16(rom + DOI, 0x0401);             /* size: I2C record, len 4  */
            w16(rom + DOI + 4, 0x0402);         /* devices: HPD, len 4      */
            w16(rom + DOI + 8 + 2 * 16 + 2, 0);
            ok(pick(0x4, 0x1f, -1, &o) == RB_PORTPICK_E_RECORD,
               "...even where the header would parse as records");
        }
        /* A 1-byte record ahead of good ones: stepping over it would work. */
        {
            /* type 9, size 1; that size byte is also the next type (I2C) */
            const uint8_t chain[] = { 9, 1, 4, 0x90, 0, 2, 4, 1, 0, 0xFF };
            uint32_t end;
            build(rom, board, NBOARD);
            end = rb_portpick_u16(rom + DOI);
            memcpy(rom + DOI + end, chain, sizeof(chain));
            w16(rom + DOI + 8 + 2, end);
            w16(rom + DOI, end + (uint32_t)sizeof(chain));
            ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_RECORD,
               "a 1-byte record is refused");
        }
        build(rom, board, NBOARD);
        rom[DOI + rb_portpick_u16(rom + DOI + 8 + 2) + 4 + 1] = 3;  /* HPD */
        ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_RECORD,
           "an HPD record too short for pin_id is refused");
        build(rom, board, NBOARD);
        w16(rom + DOI + 8 + 16 + 8, 0xfff0);    /* PHY B encoder chain */
        ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_RECORD,
           "an encoder chain outside the buffer is refused");
    }

    /* two connectors after the eDP only: order must not matter */
    memcpy(p, board, sizeof(board));
    p[0] = board[2];
    p[2] = board[0];
    build(rom, p, NBOARD);
    rc = pick(0x5, 0x1f, -1, &o);
    ok(rc == RB_PORTPICK_OK && o.port == 2, "path order does not matter");

    /* the chain down to the table */
    build(rom, board, NBOARD);
    o = canary;
    ok(rb_portpick(NULL, ROMSZ, 5, 5, -1, &o) == RB_PORTPICK_E_ARG &&
       rb_portpick(rom, ROMSZ, 5, 5, -1, NULL) == RB_PORTPICK_E_ARG,
       "NULL bios or out: E_ARG");
    rom[0] = 0;
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_BIOS, "no 55 AA: E_BIOS");
    build(rom, board, NBOARD);
    memcpy(rom + HDR + 4, "MOTA", 4);
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_BIOS, "MOTA: E_BIOS");
    build(rom, board, NBOARD);
    w16(rom + HDR + 0x20, 0);
    w16(rom + 4 + 22 * 2, DOI);     /* what offset 0 would be read as */
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_TABLE, "no master data table");
    build(rom, board, NBOARD);
    w16(rom + MDT, 48);
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_TABLE,
       "master data table too short to list the object table");
    build(rom, board, NBOARD);
    w16(rom + MDT + 4 + 22 * 2, 0);
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_TABLE, "no object table");
    build(rom, board, NBOARD);
    w16(rom + DOI, 8 + NBOARD * 16 - 1);
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_TABLE,
       "table smaller than its path count");
    build(rom, board, NBOARD);
    w16(rom + DOI, ROMSZ);
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_TABLE,
       "table larger than the buffer");
    build(rom, board, NBOARD);
    rom[DOI + 3] = 5;
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_REV, "v1.5 table: E_REV");
    build(rom, board, NBOARD);
    rom[DOI + 2] = 2;
    ok(pick(0x5, 0x1f, -1, &o) == RB_PORTPICK_E_REV, "v2.4 table: E_REV");

    fuzz();
    real_rom();
    return fails;
}
