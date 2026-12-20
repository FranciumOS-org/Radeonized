/* 3bnd-dz: the hardening predicates (src/common/rb_authz.h).
 *
 * Guards, each with a case that only passes when that guard is present (rule 48):
 *   A1 every RB-prefixed key is a dial; nothing else is
 *   A2 the kernel band is in, its edges and the 32-bit sentinels are out
 *   A3 a kernel address in a log line is replaced, with and without "0x"
 *   A4 a short or non-kernel hex value is left alone
 *   A5 the scrub never grows the string and handles a line that is all address
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "../../src/common/rb_authz.h"

static int fails;
static void ck(int cond, const char *what) {
    if (!cond) { printf("FAIL authz: %s\n", what); fails++; }
}

static void case_keys(void) {
    ck(rb_dial_key_owned("RBGPUTickUs") == 1, "A1 RBGPUTickUs is a dial");
    ck(rb_dial_key_owned("RBFBDmubSel") == 1, "A1 RBFBDmubSel is a dial");
    ck(rb_dial_key_owned("IOBacklightBrightness") == 0, "A1 a framework key is not ours");
    ck(rb_dial_key_owned("R") == 0, "A1 one character is not a dial");
    ck(rb_dial_key_owned("") == 0, "A1 empty is not a dial");
    ck(rb_dial_key_owned(NULL) == 0, "A1 NULL is not a dial");
}

static void case_band(void) {
    ck(rb_kptr_num(0xffffff8012345678ull) == 1, "A2 kernel heap address is in the band");
    ck(rb_kptr_num(0xffffff7f9a000000ull) == 1, "A2 kext text address is in the band");
    ck(rb_kptr_num(0xfffffffffff00000ull) == 0, "A2 top of the 64-bit range is out (sentinel)");
    ck(rb_kptr_num(0xffffffffull) == 0, "A2 a 32-bit sentinel is out");
    ck(rb_kptr_num(0xf4000000ull) == 0, "A2 an MC carve-out address is out");
    ck(rb_kptr_num(0) == 0, "A2 zero is out");
}

static void case_scrub(void) {
    char s[160];
    strcpy(s, "accel=0xffffff8012345678 lock=ffffff801234abcd");
    unsigned h = rb_kptr_text_scrub(s);
    ck(strcmp(s, "accel=<kptr> lock=<kptr>") == 0, "A3 both forms replaced");
    ck(h == 2u, "A3 two hits counted");
}

static void case_keep(void) {
    char s[160];
    strcpy(s, "mask 0xffffff00 val 0x1234 ffff short 0xfffffff");
    unsigned h = rb_kptr_text_scrub(s);
    ck(strcmp(s, "mask 0xffffff00 val 0x1234 ffff short 0xfffffff") == 0, "A4 small values kept");
    ck(h == 0u, "A4 no hits");
}

static void case_bounds(void) {
    char s[64];
    strcpy(s, "0xffffff8012345678");
    rb_kptr_text_scrub(s);
    ck(strlen(s) <= strlen("0xffffff8012345678"), "A5 never longer than the input");
    ck(strcmp(s, "<kptr>") == 0, "A5 a bare address line becomes the tag");
    strcpy(s, "");
    rb_kptr_text_scrub(s);
    ck(s[0] == '\0', "A5 empty string stays empty");
}

int authz_tests(void) {
    case_keys();
    case_band();
    case_scrub();
    case_keep();
    case_bounds();
    if (fails == 0) printf("authz_test: all passed\n");
    return fails;
}
