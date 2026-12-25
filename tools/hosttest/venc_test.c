/* venc_test.c - rb_venc.h: the match, its refusals, and the rows against this
 * machine's files when they are the build the rows were taken from. */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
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
    return fails;
}
