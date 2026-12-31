#include <stdio.h>
#include <string.h>

#include "rb_vahw.h"

int vahw_tests(void);

static int fails;
#define CHECK(cond, msg) do { \
    if (cond) { printf("ok   vahw: %s\n", (msg)); } \
    else { printf("FAIL vahw: %s\n", (msg)); fails++; } \
} while (0)

int vahw_tests(void)
{
    fails = 0;
    printf("\n-- video property gate (vcn-p2c) --\n");

    CHECK(rb_vahw_path(0, 0, 0, 0) == RB_VAHW_E_TOKEN,
          "default: token absent refuses with E_TOKEN");
    CHECK(rb_vahw_armed(0, 0, 0) == 0, "default: not armed");
    CHECK(rb_vahw_path(1, 0, 0, 1) == RB_VAHW_E_VCNFW,
          "token without -rbgpuvcnfw refuses with E_VCNFW");
    CHECK(rb_vahw_armed(1, 0, 0) == 0,
          "token without -rbgpuvcnfw is not armed");
    CHECK(rb_vahw_path(1, 1, 1, 1) == RB_VAHW_E_STOCK,
          "stock refuses with E_STOCK");
    CHECK(rb_vahw_armed(1, 1, 1) == 0, "stock is not armed");
    CHECK(rb_vahw_path(1, 1, 0, 0) == RB_VAHW_E_NO_ACCEL,
          "missing accelerator refuses with E_NO_ACCEL");
    CHECK(rb_vahw_path(1, 1, 0, 1) == RB_VAHW_OK,
          "token + vcnfw + accelerator succeeds");
    CHECK(rb_vahw_armed(1, 1, 0) == 1, "token + vcnfw armed");

    CHECK(strcmp(RB_VAHW_BUNDLE_NAME, "AMDRadeonVADriver2") == 0,
          "bundle name matches official Navi21");
    CHECK(strcmp(RB_VAHW_CODEC_NAME, "AMDVCN2") == 0,
          "codec name matches official Navi21");
    CHECK(RB_VAHW_HEVC_LEVEL == 153u,
          "HEVC level matches official Navi21");

    CHECK(strncmp("-rbgpuvahw", "-rbgpuvcnfw", strlen("-rbgpuvahw")) != 0 &&
          strncmp("-rbgpuvcnfw", "-rbgpuvahw", strlen("-rbgpuvcnfw")) != 0,
          "token does not prefix -rbgpuvcnfw");
    return fails;
}
