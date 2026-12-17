/* nwtscan.c - 3nwt-b: verify the nowait patterns against the on-disk kext.
 *
 * Calls the SAME header functions the kext calls (src/common/rb_nowait.h), over
 * the kext's __text file range, so a pattern that passes here is a pattern the
 * plugin would find on this build. For each site it prints:
 *   - the number of matches over the whole __text range, and the first vmaddr;
 *   - whether the patch window of the single match holds the stock bytes (P6);
 *   - the NEGATIVE CONTROL: the same scan with one identity byte of the pattern
 *     flipped (a byte the matcher must compare). That must give 0 matches, or the
 *     scan is not testing the pattern (rule 26).
 *
 * Build and run (macOS, the mapping from `otool -l`: __text addr 0xbf549b0,
 * file offset 2480, size 0x1ec6a8 for 25G342):
 *   cc -std=gnu11 -O2 -Wall -Wextra -Werror -I src/common tools/re/nwtscan.c -o build/re/nwtscan
 *   build/re/nwtscan build/re/AMDRadeonX6000Framebuffer 0xbf549b0 2480 0x1ec6a8
 * (3nwt-c: eight sites. The three leaf sites scan S5..S7.)
 * Exit status is the number of sites that did not verify.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "rb_nowait.h"

static const uint8_t pat_s1[] = { RB_NWT_S1_BYTES };
static const uint8_t pat_s2[] = { RB_NWT_S2_BYTES };
static const uint8_t pat_s3[] = { RB_NWT_S3_BYTES };
static const uint8_t pat_s4[] = { RB_NWT_S4_BYTES };
static const uint8_t pat_s5[] = { RB_NWT_S5_BYTES };   /* 3nwt-c leaf 0xc02b717 */
static const uint8_t pat_s6[] = { RB_NWT_S6_BYTES };   /* 3nwt-c leaf 0xc02b6be */
static const uint8_t pat_s7[] = { RB_NWT_S7_BYTES };   /* 3nwt-c leaf 0xbfdcea8 */

static const uint8_t *pat_for(uint32_t site, uint32_t *len) {
    switch (rb_nwt_pat(site)) {
    case RB_NWT_PAT_S1: *len = sizeof(pat_s1); return pat_s1;
    case RB_NWT_PAT_S2: *len = sizeof(pat_s2); return pat_s2;
    case RB_NWT_PAT_S3: *len = sizeof(pat_s3); return pat_s3;
    case RB_NWT_PAT_S4: *len = sizeof(pat_s4); return pat_s4;
    case RB_NWT_PAT_S5: *len = sizeof(pat_s5); return pat_s5;
    case RB_NWT_PAT_S6: *len = sizeof(pat_s6); return pat_s6;
    default:            *len = sizeof(pat_s7); return pat_s7;
    }
}

static const char *name_of(uint32_t site) {
    switch (site) {
    case RB_NWT_SITE_A:  return "A  generic wait, entry";
    case RB_NWT_SITE_B:  return "B  pure poll, entry";
    case RB_NWT_SITE_C:  return "C  count 0xc103edb -> 0xc02b717";
    case RB_NWT_SITE_D1: return "D1 count 0xbfdcc44 -> 0xbfdcea8";
    case RB_NWT_SITE_D2: return "D2 count 0xbfdcc44 -> 0xc02b6be";
    case RB_NWT_SITE_L717:  return "L717 leaf 0xc02b717 count -> xor";
    case RB_NWT_SITE_L6BE:  return "L6BE leaf 0xc02b6be count -> xor";
    default:                return "LDCEA leaf 0xbfdcea8 count -> xor";
    }
}

int main(int argc, char **argv) {
    FILE *fh;
    uint8_t *file;
    long fsize;
    uint64_t textVm, textOff, textSize;
    uint32_t site, failures = 0u;

    if (argc != 5) {
        fprintf(stderr, "usage: %s <kext-binary> <text-vmaddr> <text-fileoff> <text-size>\n", argv[0]);
        return 2;
    }
    textVm   = strtoull(argv[2], NULL, 0);
    textOff  = strtoull(argv[3], NULL, 0);
    textSize = strtoull(argv[4], NULL, 0);

    fh = fopen(argv[1], "rb");
    if (!fh) { perror("open"); return 2; }
    fseek(fh, 0, SEEK_END);
    fsize = ftell(fh);
    fseek(fh, 0, SEEK_SET);
    if (fsize <= 0 || (uint64_t)fsize < textOff + textSize) {
        fprintf(stderr, "binary too small for the __text range\n");
        fclose(fh);
        return 2;
    }
    file = (uint8_t *)malloc((size_t)fsize);
    if (!file || fread(file, 1, (size_t)fsize, fh) != (size_t)fsize) {
        fprintf(stderr, "read failed\n");
        fclose(fh);
        return 2;
    }
    fclose(fh);

    printf("__text vmaddr 0x%llx fileoff %llu size 0x%llx\n",
           (unsigned long long)textVm, (unsigned long long)textOff, (unsigned long long)textSize);

    for (site = 0u; site < RB_NWT_SITES; site++) {
        uint32_t len = 0u;
        const uint8_t *pat = pat_for(site, &len);
        const uint8_t *text = file + textOff;
        uint64_t firstOff = 0u, negOff = 0u;
        uint32_t matches, negMatches, stockOk, okLen;
        rb_nwt_def_t d = rb_nwt_def(site);
        uint8_t neg[RB_NWT_MAX_LEN];
        uint32_t ident = 0u, k;

        okLen = (len == rb_nwt_len(site)) ? 1u : 0u;
        matches = rb_nwt_scan(site, text, textSize, pat, len, &firstOff);
        stockOk = 0u;
        if (matches == 1u) {
            stockOk = rb_nwt_window_eq(site, text + firstOff, 0u);
        }

        /* Negative control: flip one identity byte (rb_nwt_care == 1), after the
         * first byte, which the matcher must compare. Expect zero matches. */
        memcpy(neg, pat, len);
        for (k = 1u; k < len; k++) {
            if (rb_nwt_care(site, k)) { ident = k; break; }
        }
        neg[ident] ^= 0xffu;
        negMatches = rb_nwt_scan(site, text, textSize, neg, len, &negOff);

        printf("site %s  pattern %u bytes  matches %u  first 0x%llx  window stock %u  "
               "negctl byte %u -> matches %u\n",
               name_of(site), len, matches,
               (unsigned long long)(textVm + firstOff), stockOk, ident, negMatches);
        if (matches == 1u) {
            printf("       patch window +%u..+%u  stock", d.poff, d.poff + d.plen - 1u);
            for (k = 0u; k < d.plen; k++) { printf(" %02x", d.stock[k]); }
            printf("  -> now");
            for (k = 0u; k < d.plen; k++) { printf(" %02x", d.now[k]); }
            printf("  at vmaddr 0x%llx\n",
                   (unsigned long long)(textVm + firstOff + d.poff));
        }
        if (!okLen || matches != 1u || !stockOk || negMatches != 0u) {
            printf("       NOT VERIFIED (len %u, matches %u, stock %u, negctl %u)\n",
                   okLen, matches, stockOk, negMatches);
            failures++;
        }
    }
    free(file);
    printf("%s\n", failures == 0u ? "nwtscan: all sites verified" : "nwtscan: FAILED");
    return (int)failures;
}
