// Local, unprivileged test for a vashim bundle: dlopen the shim, check its
// exported symbols, and read the in-process identify() load bytes to prove
// the constructor patch landed only in this process's memory.
//
// Usage: vashim_test <shim path> [expected-forced-id-hex]

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define REAL_VA2 \
    "/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2"
#define SHIM_BUNDLE "build/vashim/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2"

int main(int argc, char **argv)
{
    const char *shim_path = argc > 1 ? argv[1] : SHIM_BUNDLE;
    uint32_t forced_id = 0x73ffU;
    if (argc > 2)
        forced_id = (uint32_t)strtoul(argv[2], NULL, 16);

    void *shim = dlopen(shim_path, RTLD_NOW | RTLD_LOCAL);
    if (!shim) {
        printf("dlopen shim FAILED: %s\n", dlerror());
        return 1;
    }
    printf("shim handle=%p path=%s\n", shim, shim_path);

    void *c = dlsym(shim, "AVD_CreateAVDAccelerator");
    void *d = dlsym(shim, "AVD_DestroyAVDAccelerator");
    printf("shim create=%p destroy=%p\n", c, d);
    if (!c || !d)
        return 2;

    void *real = dlopen(REAL_VA2, RTLD_LAZY | RTLD_LOCAL);
    if (!real) {
        printf("dlopen real FAILED: %s\n", dlerror());
        return 3;
    }
    void *rc = dlsym(real, "AVD_CreateAVDAccelerator");
    printf("real create=%p (same-as-shim=%d)\n", rc, rc == c);

    uintptr_t base = (uintptr_t)rc - 0x9e0UL;
    unsigned char *site = (unsigned char *)(base + 0xdf2UL);
    printf("real base=%p identify+0x5a bytes:", (void *)base);
    for (int i = 0; i < 7; i++)
        printf(" %02x", site[i]);
    printf("\n");

    unsigned char want[7] = {0xb8, 0, 0, 0, 0, 0x90, 0x90};
    want[1] = (unsigned char)(forced_id & 0xff);
    want[2] = (unsigned char)((forced_id >> 8) & 0xff);
    want[3] = (unsigned char)((forced_id >> 16) & 0xff);
    want[4] = (unsigned char)((forced_id >> 24) & 0xff);
    printf("expected id=0x%04x bytes:", (unsigned)(forced_id & 0xffff));
    for (int i = 0; i < 7; i++)
        printf(" %02x", want[i]);
    printf("\n");

    int patched = memcmp(site, want, 7) == 0;
    printf("patched=%d\n", patched);
    return patched ? 0 : 4;
}
