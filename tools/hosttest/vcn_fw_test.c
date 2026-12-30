/* SPDX-License-Identifier: MIT */
/* vcn-p1: rb_vcn_fw.h against synthetic containers and the real upstream file. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#include "rb_vcn_fw.h"

int vcn_fw_tests(void);

#ifndef RB_FWHDR_DIR
#define RB_FWHDR_DIR "third_party/amd-fw"
#endif

static int fails;
#define CHECK(cond, msg) do { \
    if (cond) { printf("ok   vcn_fw: %s\n", (msg)); } \
    else { printf("FAIL vcn_fw: %s\n", (msg)); fails++; } \
} while (0)

static void put32(uint8_t *p, uint32_t off, uint32_t v)
{
    p[off] = (uint8_t)v;
    p[off + 1] = (uint8_t)(v >> 8);
    p[off + 2] = (uint8_t)(v >> 16);
    p[off + 3] = (uint8_t)(v >> 24);
}

/* A minimal well-formed container with a 0xb0-byte PSP image. */
static uint8_t *make_valid(uint32_t *out_len)
{
    uint32_t total = 0x100 + 0xb0;
    uint8_t *b = calloc(1, total);
    if (!b) return NULL;
    put32(b, 0x00, total);
    put32(b, 0x04, 0x20);
    put32(b, 0x14, 0xb0);
    put32(b, 0x18, 0x100);
    memcpy(b + 0x100 + 0x10, "$PS1", 4);
    memcpy(b + 0x100 + 0xa0, "AMD@", 4);
    *out_len = total;
    return b;
}

int vcn_fw_tests(void)
{
    fails = 0;
    printf("\n-- vcn firmware container (vcn-p1) --\n");

    uint32_t len = 0, off = 0, size = 0;
    uint8_t *b = make_valid(&len);
    CHECK(b != NULL, "synthetic container allocated");
    if (b) {
        off = 0xdead;
        size = 0xbeef;
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_OK,
              "valid container accepted");
        CHECK(off == 0x100 && size == 0xb0,
              "valid container yields offset 0x100 / size 0xb0");
        off = 0xdead;
        size = 0xbeef;
        CHECK(rb_vcn_fw_parse(NULL, len, &off, &size) == RB_VCN_FW_E_NULL,
              "null buffer refused");
        CHECK(rb_vcn_fw_parse(b, len, NULL, &size) == RB_VCN_FW_E_NO_OUT &&
              rb_vcn_fw_parse(b, len, &off, NULL) == RB_VCN_FW_E_NO_OUT,
              "missing output pointer refused");
        CHECK(rb_vcn_fw_parse(b, 0x1f, &off, &size) == RB_VCN_FW_E_SHORT,
              "container shorter than the common header refused");
        CHECK(off == 0xdead && size == 0xbeef,
              "outputs untouched after refusals");

        put32(b, 0x04, 0x10);
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_HDRSIZE,
              "header_size below common header refused");
        put32(b, 0x04, len + 1);
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_HDRSIZE,
              "header_size past end of file refused");
        put32(b, 0x04, 0x20);

        put32(b, 0x14, 0);
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_ZEROSIZE,
              "zero ucode_size refused");
        put32(b, 0x14, 0xb0);

        put32(b, 0x18, 0x10);
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_OFF_IN_HDR,
              "payload offset inside header refused");
        put32(b, 0x18, len);
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_OVERRUN,
              "offset + size past end of file refused");
        put32(b, 0x18, 0xffffff00u);
        put32(b, 0x14, 0x200u);
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_OVERFLOW,
              "wrapping offset + size refused");
        put32(b, 0x18, 0x100);
        put32(b, 0x14, 0xb0);

        b[0x100 + 0x10] = 'X';
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_PS1,
              "missing $PS1 magic refused");
        b[0x100 + 0x10] = '$';
        b[0x100 + 0xa0] = 'X';
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_AMD,
              "missing AMD@ magic refused");
        b[0x100 + 0xa0] = 'A';

        put32(b, 0x14, 0x60);
        CHECK(rb_vcn_fw_parse(b, len, &off, &size) == RB_VCN_FW_E_SHORT,
              "image too short for AMD@ marker refused");
        put32(b, 0x14, 0xb0);

        CHECK(rb_vcn_fw_image_check(NULL, 0xb0) == RB_VCN_FW_E_NULL,
              "image_check null refused");
        CHECK(rb_vcn_fw_image_check(b + 0x100, 0) == RB_VCN_FW_E_ZEROSIZE,
              "image_check zero length refused");
        CHECK(rb_vcn_fw_image_check(b + 0x100, 0xb0) == RB_VCN_FW_OK,
              "image_check accepts the valid slice");
        free(b);
    }

    /* The real upstream container, when present.  Absence is a NOTE, not a
     * FAIL: the synthetic cases above are the guards; the file is not in git. */
    {
        char path[512];
        snprintf(path, sizeof(path), "%s/yellow_carp_vcn.bin", RB_FWHDR_DIR);
        FILE *f = fopen(path, "rb");
        if (!f) {
            printf("NOTE vcn_fw: %s absent (synthetic cases only)\n", path);
        } else {
            fseek(f, 0, SEEK_END);
            long n = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (n <= 0) {
                printf("FAIL vcn_fw: %s unreadable size\n", path);
                fails++;
            } else {
                uint8_t *raw = malloc((size_t)n);
                if (!raw || fread(raw, 1, (size_t)n, f) != (size_t)n) {
                    printf("FAIL vcn_fw: %s short read\n", path);
                    fails++;
                } else {
                    uint32_t o = 0, s = 0;
                    int rc = rb_vcn_fw_parse(raw, (uint32_t)n, &o, &s);
                    CHECK(rc == RB_VCN_FW_OK, "real yellow_carp_vcn.bin accepted");
                    CHECK(o == 0x100u && s == 0x8c550u,
                          "real yellow_carp_vcn.bin payload at 0x100, size 0x8c550");
                }
                free(raw);
            }
            fclose(f);
        }
    }

    return fails;
}
