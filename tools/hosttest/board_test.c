/* board_test.c - 3bnd-ed: the board identity, the board table, the gate that both
 * kexts run, the value default, and the sentinel health predicate.
 *
 * The gate is one pure function (rb_board_effective) so that the plugin and the
 * framebuffer cannot answer differently (rule 38) and so that a break in it fails
 * here rather than on the machine. The break-it check for this file is recorded
 * in journal 3bnd-ed: each guard was broken in turn and the FAIL lines were seen. */
#include <stdio.h>
#include <string.h>

#include "rb_defaults.h"
#include "rb_health.h"

#define CHECK(cond, what) do { \
    printf((cond) ? "ok   %s\n" : "FAIL %s\n", (what)); \
    failures += !(cond); \
} while (0)

int board_tests(void);

/* 1 if `a` and `b` are the same, or one is a prefix of the other (rule 30's
 * collision, in either direction). */
static int related(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b), n = la < lb ? la : lb;
    return strncmp(a, b, n) == 0;
}

int board_tests(void)
{
    int failures = 0;
    unsigned i, j, b;
    char off[64];

    printf("\n-- board defaults (3bnd-ed) --\n");

    /* identity: exactly the four words, nothing else */
    CHECK(rb_board_match(0x1002, 0x1681, 0x1043, 0x14c3),
          "the FA507NU's iGPU (1002:1681, subsystem 1043:14c3) matches");
    CHECK(!rb_board_match(0x1022, 0x1681, 0x1043, 0x14c3), "a different vendor is refused");
    CHECK(!rb_board_match(0x1002, 0x1638, 0x1043, 0x14c3), "a different GPU device is refused");
    CHECK(!rb_board_match(0x1002, 0x1681, 0x1022, 0x14c3), "a different subsystem vendor is refused");
    CHECK(!rb_board_match(0x1002, 0x1681, 0x1043, 0x14c2), "the adjacent subsystem id is refused");
    CHECK(!rb_board_match(0, 0, 0, 0), "all-zero identity is refused");
    {
        int bad = 0;
        for (b = 0; b < 32; b++) {
            if (rb_board_match(RB_BOARD_VENDOR, RB_BOARD_DEVICE, RB_BOARD_SUBVENDOR,
                               RB_BOARD_SUBDEVICE ^ (1u << b))) {
                bad++;
            }
        }
        CHECK(bad == 0, "every single-bit change of the subsystem id is refused");
    }

    /* the table: the working set, minus the diagnostics, pinned by count */
    CHECK(RB_BOARD_ON_COUNT == 34,
          "the board table holds 34 tokens");
    CHECK(!rb_board_default_on("-rbgpuhevc"),
          "3bnd-gz: the HEVC advertisement is opt-in - no VCN backs it");
    CHECK(rb_board_default_on("-rbgpuagdcext") && rb_board_default_on("-rbgpuextflip") &&
          !rb_board_default_on("-rbgpufollow"),
          "3bnd-fi: agdcext and extflip are board defaults; follower stays opt-in");
    CHECK(!rb_board_default_on("-rbgpudalpoke") && !rb_board_default_on("-rbgputxlog") &&
          !rb_board_default_on("-rbgpuphyregs"),
          "the diagnostics -rbgpudalpoke, -rbgputxlog, -rbgpuphyregs stay opt-in");
    CHECK(rb_board_default_on("-rbgpu1080") && rb_board_default_on("-rbgpudalhbr2") &&
          !rb_board_default_on("-rbgpudalpass") &&
          !rb_board_default_on("-rbgpufbsleep") && !rb_board_default_on("-rbgpudalbind") &&
          !rb_board_default_on("-rbgpudalsolo"),
          "-rbgpu1080 and -rbgpudalhbr2 on; -rbgpudalpass, -rbgpufbsleep, -rbgpudalbind, -rbgpudalsolo stay off");
    CHECK(!rb_board_default_on("-rbgpuretirevbl"),
          "a universal default is not a board default (no double listing)");
    {
        int overlap = 0;
        for (i = 0; i < RB_BOARD_ON_COUNT; i++) {
            if (rb_default_on(rb_board_on_tokens[i])) {
                overlap++;
            }
        }
        CHECK(overlap == 0, "no board token is also in the universal table");
    }
    CHECK(rb_board_default_on("-rbgpudmubfw") && rb_board_needs_dmcub("-rbgpudmubfw") &&
          !rb_board_needs_dmcub("-rbgpudal"),
          "only -rbgpudmubfw needs the DMCUB image");

    /* every board token derives a negative, and that negative collides with
     * nothing: not a table token, not the master, not a prefix either way */
    {
        int collide = 0;
        for (i = 0; i < RB_BOARD_ON_COUNT; i++) {
            const char *t = rb_board_on_tokens[i];
            if (!rb_off_token(t, off, sizeof(off)) || !strcmp(off, t)) {
                collide++;
                continue;
            }
            for (j = 0; j < RB_BOARD_ON_COUNT; j++) {
                if (related(off, rb_board_on_tokens[j])) {
                    collide++;
                }
            }
            for (j = 0; j < RB_DEFAULT_ON_COUNT; j++) {
                if (related(off, rb_default_on_tokens[j])) {
                    collide++;
                }
            }
            if (!strcmp(off, RB_BOARD_MASTER_OFF)) {
                collide++;
            }
            if (related(off, RB_BOARD_MASTER_OFF)) {
                collide++;
            }
        }
        CHECK(collide == 0, "every board token's negative collides with nothing");
    }
    CHECK(!related(RB_BOARD_MASTER_OFF, "-rbgpudal") && !related(RB_BOARD_MASTER_OFF, "-rbgpunodal") &&
          !related(RB_BOARD_MASTER_OFF, "-rbgpufb"),
          "the master disarm -rbgpunoboard is unrelated to every other rbgpu token family");
    {
        int clash = 0;
        for (i = 0; i < RB_BOARD_ON_COUNT; i++) {
            if (related(RB_BOARD_MASTER_OFF, rb_board_on_tokens[i])) {
                clash++;
            }
        }
        for (i = 0; i < RB_DEFAULT_ON_COUNT; i++) {
            if (related(RB_BOARD_MASTER_OFF, rb_default_on_tokens[i])) {
                clash++;
            }
        }
        CHECK(clash == 0, "-rbgpunoboard is not equal to or a prefix of any table token");
    }

    /* the derived negatives the per-feature disarms use */
    CHECK(rb_off_token("-rbgpudalfb", off, sizeof(off)) && !strcmp(off, "-rbgpunodalfb"),
          "-rbgpudalfb is disarmed by -rbgpunodalfb");
    CHECK(rb_off_token("-rbgpudal", off, sizeof(off)) && !strcmp(off, "-rbgpunodal"),
          "-rbgpudal is disarmed by -rbgpunodal");
    CHECK(rb_off_token("-rbgpuagdcext", off, sizeof(off)) && !strcmp(off, "-rbgpunoagdcext"),
          "-rbgpuagdcext is disarmed by -rbgpunoagdcext");
    CHECK(rb_off_token("-rbgpuextflip", off, sizeof(off)) && !strcmp(off, "-rbgpunoextflip"),
          "-rbgpuextflip is disarmed by -rbgpunoextflip");

    /* applies: the four ways the board default is refused, and the one way it is not */
    CHECK(rb_board_applies("-rbgpudal", 1, 0, 0, 1) == 1,
          "applies: this board, not stock, no master disarm");
    CHECK(rb_board_applies("-rbgpudal", 0, 0, 0, 1) == 0,
          "does not apply on any other board");
    CHECK(rb_board_applies("-rbgpudal", 1, 1, 0, 1) == 0,
          "does not apply when stock (-rbgpustock, -rbgpuoff, latch, unmeasured OS)");
    CHECK(rb_board_applies("-rbgpudal", 1, 0, 1, 1) == 0,
          "does not apply under the master disarm -rbgpunoboard");
    CHECK(rb_board_applies("-rbgpudmubfw", 1, 0, 0, 0) == 0,
          "-rbgpudmubfw does not apply without the DMCUB image (release, NOFW)");
    CHECK(rb_board_applies("-rbgpudmubfw", 1, 0, 0, 1) == 1,
          "-rbgpudmubfw applies when the image is built in");
    CHECK(rb_board_applies("-rbgpuretirevbl", 1, 0, 0, 1) == 0,
          "a universal token is never a board default");
    CHECK(rb_board_applies("-rbgpudalpoke", 1, 0, 0, 1) == 0,
          "a diagnostic is never a board default");
    CHECK(rb_board_applies(NULL, 1, 0, 0, 1) == 0, "NULL token applies to nothing");

    /* the composition both kexts run: (board, stock, master, dmcub, present, negative) */
    CHECK(rb_board_effective("-rbgpudal", 1, 0, 0, 1, 0, 0) == 1,
          "board, nothing in boot-args: ON");
    CHECK(rb_board_effective("-rbgpudal", 1, 0, 0, 1, 1, 0) == 1,
          "board, explicit positive still in boot-args: ON (harmless)");
    CHECK(rb_board_effective("-rbgpudal", 1, 0, 0, 1, 0, 1) == 0,
          "board, the per-feature negative in boot-args: OFF");
    CHECK(rb_board_effective("-rbgpudal", 1, 0, 0, 1, 1, 1) == 0,
          "board, both present: the negative wins");
    CHECK(rb_board_effective("-rbgpudal", 0, 0, 0, 1, 0, 0) == 0,
          "elsewhere, nothing in boot-args: OFF (unchanged)");
    CHECK(rb_board_effective("-rbgpudal", 0, 0, 0, 1, 1, 0) == 1,
          "elsewhere, named in boot-args: ON (opt-in unchanged)");
    CHECK(rb_board_effective("-rbgpudal", 0, 0, 0, 1, 0, 1) == 0,
          "elsewhere, negative named: OFF (unchanged)");
    CHECK(rb_board_effective("-rbgpudal", 1, 1, 0, 1, 0, 0) == 0,
          "stock: OFF");
    CHECK(rb_board_effective("-rbgpudal", 1, 1, 0, 1, 1, 0) == 1,
          "stock with the token named: ON as before (explicit only)");
    CHECK(rb_board_effective("-rbgpudal", 1, 0, 1, 1, 0, 0) == 0,
          "master disarm -rbgpunoboard: OFF");
    CHECK(rb_board_effective("-rbgpudal", 1, 0, 1, 1, 1, 0) == 1,
          "master disarm with the token named: ON (explicit still works)");
    CHECK(rb_board_effective("-rbgpudmubfw", 1, 0, 0, 0, 0, 0) == 0,
          "release build without DMCUB: -rbgpudmubfw OFF, no sentinel hold");
    CHECK(rb_board_effective("-rbgpudmubfw", 1, 0, 0, 0, 1, 0) == 1,
          "release build without DMCUB, named: ON, as before (the explicit path is unchanged)");

    /* the value default */
    CHECK(rb_board_value_default("rbgpudalenc", 1, 0, 0) != NULL &&
          !strcmp(rb_board_value_default("rbgpudalenc", 1, 0, 0), "dword"),
          "rbgpudalenc defaults to dword on this board");
    CHECK(rb_board_value_default("rbgpudalenc", 0, 0, 0) == NULL,
          "no encoding default on any other board");
    CHECK(rb_board_value_default("rbgpudalenc", 1, 1, 0) == NULL,
          "no encoding default under stock");
    CHECK(rb_board_value_default("rbgpudalenc", 1, 0, 1) == NULL,
          "no encoding default under -rbgpunoboard");
    CHECK(rb_board_value_default("rbgpudalremap", 1, 0, 0) == NULL,
          "no value default for any other name");

    /* the health predicate: the criterion in rb_health.h, picked and justified */
    CHECK(RB_HEALTH_AFTER_MS == 180000u && RB_HEALTH_POLL_MS == 30000u &&
          RB_HEALTH_MIN_FRAMES == 300u,
          "health constants: 180 s alive, 30 s poll, 300 frames (10 Hz floor)");
    CHECK(rb_health_pass(179999u, 1300u, 1000u, 1) == 0,
          "health: nothing passes before 180 s after the attach");
    CHECK(rb_health_pass(180000u, 1300u, 1000u, 1) == 1,
          "health: 300 frames in a poll passes at 180 s");
    CHECK(rb_health_shutdown_ok(1, 1000u, 1300u) == 1 &&
          rb_health_shutdown_ok(1, 0xfff0u, 300u) == 1,
          "restart: 300 frames since the baseline counts, across the 16-bit wrap");
    CHECK(rb_health_shutdown_ok(1, 1000u, 1299u) == 0 &&
          rb_health_shutdown_ok(1, 1000u, 1000u) == 0,
          "restart: a panel that did not scan does not count");
    CHECK(rb_health_shutdown_ok(0, 1000u, 9000u) == 0,
          "restart: no accelerator, no clear");
    CHECK(rb_health_shutdown_ok(1, RB_HEALTH_UNREAD, 9000u) == 0 &&
          rb_health_shutdown_ok(1, 1000u, RB_HEALTH_UNREAD) == 0,
          "restart: an unreadable counter does not count");
    CHECK(rb_health_pass(180000u, 1299u, 1000u, 1) == 0,
          "health: 299 frames does not pass (the floor is exact)");
    CHECK(rb_health_pass(240000u, 1000u, 1000u, 1) == 0,
          "health: a stalled frame counter never passes");
    CHECK(rb_health_pass(240000u, 0x10u, 0xfffffff0u, 1) == 0,
          "health: a stalled counter read across a wrap does not pass");
    CHECK(rb_health_pass(240000u, 0x12cu, 0xffffff00u, 1) == 1,
          "health: a real advance across a 16-bit wrap is counted");
    CHECK(rb_health_pass(240000u, 2000u, 1000u, 0) == 0,
          "health: no previous sample, no pass");
    CHECK(rb_health_pass(240000u, RB_HEALTH_UNREAD, 1000u, 1) == 0,
          "health: an unreadable counter does not pass");
    CHECK(rb_health_pass(240000u, 2000u, RB_HEALTH_UNREAD, 1) == 0,
          "health: an unreadable previous sample does not pass");

    return failures;
}
