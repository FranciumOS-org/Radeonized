/* venc_test.c - rb_venc.h: the match, its refusals, and the rows against this
 * machine's files when they are the build the rows were taken from. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include "rb_venc.h"

static int fails;
static void ok(int cond, const char *what)
{
    if (cond) { printf("ok   %s\n", what); }
    else      { printf("FAIL %s\n", what); fails++; }
}

static void on_disk(int i, const char *path)
{
    const struct rb_venc_row *r = &rb_venc_rows[i];
    uint8_t got[RB_VENC_MAXLEN];
    int fd = open(path, O_RDONLY);
    if (fd < 0 || pread(fd, got, r->len, (off_t)(r->page + r->in_page)) != (ssize_t)r->len) {
        printf("skip venc row %d: %s not readable\n", i, path);
    } else if (memcmp(got, r->find, r->len) != 0) {
        printf("skip venc row %d: another build of %s\n", i, path);
    } else {
        printf("ok   venc row %d matches %s\n", i, path);
    }
    if (fd >= 0) { close(fd); }
}

/* Apple's VCN config table: 264-byte entries, id u32, name[256], default u32.
 * The id the plugin overrides must be the one named EnableVCNSecureLoad. */
static void vcn_setting_name(void)
{
    static const char first[] = "EnableVCNDPG";
    FILE *f = fopen("build/re/AMDRadeonX6800HWLibs", "rb");
    unsigned char *d = NULL;
    long n = 0, i;
    if (f && !fseek(f, 0, SEEK_END) && (n = ftell(f)) > 0 && !fseek(f, 0, SEEK_SET))
        d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) {
        printf("skip vcn setting name: build/re/AMDRadeonX6800HWLibs not extracted\n");
    } else {
        const long at = (long)RB_VCN_CFG_SECURE_LOAD * 264;
        for (i = 4; i + at + 264 < n; i++)
            if (!memcmp(d + i, first, sizeof(first)) && d[i - 4] == 0 && d[i - 3] == 0)
                break;
        ok(i + at + 264 < n && !strcmp((const char *)d + i + at, "EnableVCNSecureLoad"),
           "vcn setting 7 is EnableVCNSecureLoad in Apple's table");
    }
    free(d);
    if (f) { fclose(f); }
}

int venc_tests(void)
{
    static uint8_t page[4096];
    fails = 0;
    for (int i = 0; i < RB_VENC_ROWS; i++) {
        const struct rb_venc_row *r = &rb_venc_rows[i];
        ok(r->len <= RB_VENC_MAXLEN && r->at < r->len &&
           r->in_page + r->len <= sizeof(page) && !(r->page & 0xfff),
           "venc row stays inside one page");
        ok(r->find[r->at] != r->to, "venc row changes its byte");

        memset(page, 0xcc, sizeof(page));
        memcpy(page + r->in_page, r->find, r->len);
        ok(rb_venc_match(r->page, page) == i, "venc matches its page");
        ok(rb_venc_match(r->page + 0x1000, page) == -1, "venc refuses another offset");
        page[r->in_page + r->len - 1] ^= 1;
        ok(rb_venc_match(r->page, page) == -1, "venc refuses a differing last byte");
        page[r->in_page + r->len - 1] ^= 1;
        page[r->in_page + r->at] = r->to;
        ok(rb_venc_match(r->page, page) == -1, "venc leaves a patched page alone");
    }
    ok(rb_venc_match(rb_venc_rows[0].page, 0) == -1, "venc refuses a null page");

    on_disk(0, "/System/Library/Video/Plug-Ins/AppleGVAHEVCEncoder.bundle/Contents/MacOS/AppleGVAHEVCEncoder");
    on_disk(1, "/System/Volumes/Preboot/Cryptexes/OS/System/Library/dyld/dyld_shared_cache_x86_64h.03");
    ok(rb_vcn_config(RB_VCN_CFG_SECURE_LOAD, 1) == 0, "vcn secure load reads as off");
    ok(rb_vcn_config(0, 1) == 1 && rb_vcn_config(3, 7) == 7 && rb_vcn_config(8, 1) == 1,
       "vcn other settings pass through");
    vcn_setting_name();
    return fails;
}
