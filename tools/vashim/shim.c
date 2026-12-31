// vashim: shadow AMDRadeonVADriver2 shim for a one-shot, per-process
// whitelist-bypass experiment. It forwards the two symbols AppleGVA dlsyms
// (AVD_CreateAVDAccelerator, AVD_DestroyAVDAccelerator) to the real VA2 image
// in the dyld shared cache and, at load time only, maps the identify()
// device-id load to 0x73ff (class 10) in this process's memory.
//
// No disk file is modified. If anything fails the real symbols are still
// forwarded unpatched.

#include <dlfcn.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <os/log.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define VASHIM_REAL_VA2 \
    "/System/Library/Extensions/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2"

// Image offsets derived from this machine's macOS 26.7.2 cache image
// (VA2 __TEXT base 0x7ffb10b00000):
//   AVD_CreateAVDAccelerator  +0x9e0
//   identify                  +0xd98
//   movzwl <global id>,%eax   +0xdf2  (identify+0x5a)
#define VASHIM_CREATE_OFF 0x9e0UL
#define VASHIM_PATCH_OFF  0xdf2UL

static const uint8_t kIdentOrig[7] = {0x0f, 0xb7, 0x05, 0xcb, 0xab, 0xea, 0x32};
// movl $0x73ff,%eax ; nop ; nop   -- skips the loaded device-id, forces
// 0x73ff, which identify() dispatches to class 10 (0x73e0-0x73ff family).
static const uint8_t kIdentNew[7] = {0xb8, 0xff, 0x73, 0x00, 0x00, 0x90, 0x90};

typedef int (*create_fn)(void *, void *, void *);
typedef void (*destroy_fn)(void *);

static create_fn g_create;
static destroy_fn g_destroy;
static os_log_t g_log;

static void hexbytes(char *dst, const uint8_t *p, size_t n)
{
    static const char h[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        dst[i * 2] = h[p[i] >> 4];
        dst[i * 2 + 1] = h[p[i] & 15];
    }
    dst[n * 2] = 0;
}

static void patch_identify(create_fn real_create)
{
    if (!real_create) {
        os_log(g_log, "vashim: no real AVD_CreateAVDAccelerator, patch skipped");
        fprintf(stderr, "vashim: no real AVD_CreateAVDAccelerator, patch skipped\n");
        return;
    }

    uintptr_t base = (uintptr_t)real_create - VASHIM_CREATE_OFF;
    uint8_t *site = (uint8_t *)(base + VASHIM_PATCH_OFF);

    char orig_hex[32], new_hex[32];
    hexbytes(orig_hex, kIdentOrig, sizeof(kIdentOrig));
    hexbytes(new_hex, kIdentNew, sizeof(kIdentNew));

    if (memcmp(site, kIdentOrig, sizeof(kIdentOrig)) != 0) {
        char got_hex[32];
        hexbytes(got_hex, site, sizeof(kIdentOrig));
        os_log(g_log,
               "vashim: patch REFUSED site=%{public}p got=%{public}s expected=%{public}s "
               "(forwarding unpatched)",
               site, got_hex, orig_hex);
        fprintf(stderr,
                "vashim: patch REFUSED site=%p got=%s expected=%s (forwarding unpatched)\n",
                site, got_hex, orig_hex);
        return;
    }

    long pagesz = sysconf(_SC_PAGESIZE);
    uintptr_t page = (uintptr_t)site & ~(uintptr_t)(pagesz - 1);
    kern_return_t kr = mach_vm_protect(mach_task_self(), (mach_vm_address_t)page,
                                       (mach_vm_size_t)pagesz, FALSE,
                                       VM_PROT_READ | VM_PROT_WRITE | VM_PROT_EXECUTE);
    int used = 0;
    if (kr == KERN_SUCCESS) {
        used = 1;
    } else if (mprotect((void *)page, (size_t)pagesz,
                        PROT_READ | PROT_WRITE | PROT_EXEC) == 0) {
        used = 2;
    }
    if (!used) {
        os_log(g_log,
               "vashim: patch FAILED cannot make page writable site=%{public}p kr=%{public}d "
               "(forwarding unpatched)",
               site, (int)kr);
        fprintf(stderr,
                "vashim: patch FAILED cannot make page writable site=%p kr=%d "
                "(forwarding unpatched)\n",
                site, (int)kr);
        return;
    }

    memcpy(site, kIdentNew, sizeof(kIdentNew));
    __builtin___clear_cache((char *)site, (char *)site + sizeof(kIdentNew));

    if (used == 1) {
        mach_vm_protect(mach_task_self(), (mach_vm_address_t)page,
                        (mach_vm_size_t)pagesz, FALSE, VM_PROT_READ | VM_PROT_EXECUTE);
    } else {
        mprotect((void *)page, (size_t)pagesz, PROT_READ | PROT_EXEC);
    }

    int ok = memcmp(site, kIdentNew, sizeof(kIdentNew)) == 0;
    os_log(g_log,
           "vashim: patched=%{public}d base=%{public}p site=%{public}p %{public}s -> %{public}s "
           "(forced device-id 0x73ff, class 10)",
           ok, (void *)base, (void *)site, orig_hex, new_hex);
    fprintf(stderr,
            "vashim: patched=%d base=%p site=%p %s -> %s "
            "(forced device-id 0x73ff, class 10)\n",
            ok, (void *)base, (void *)site, orig_hex, new_hex);
}

__attribute__((constructor))
static void vashim_init(void)
{
    g_log = os_log_create("com.rembrandtgpu.vashim", "shim");
    os_log(g_log, "vashim: loaded pid=%{public}d", (int)getpid());
    fprintf(stderr, "vashim: loaded pid=%d\n", (int)getpid());

    void *h = dlopen(VASHIM_REAL_VA2, RTLD_LAZY | RTLD_LOCAL);
    if (!h) {
        const char *e = dlerror();
        os_log(g_log, "vashim: dlopen real VA2 failed: %{public}s", e ? e : "?");
        fprintf(stderr, "vashim: dlopen real VA2 failed: %s\n", e ? e : "?");
        return;
    }

    void *s = dlsym(h, "AVD_CreateAVDAccelerator");
    if (!s) {
        os_log(g_log, "vashim: dlsym AVD_CreateAVDAccelerator failed");
        fprintf(stderr, "vashim: dlsym AVD_CreateAVDAccelerator failed\n");
        return;
    }
    memcpy(&g_create, &s, sizeof(g_create));

    s = dlsym(h, "AVD_DestroyAVDAccelerator");
    if (s)
        memcpy(&g_destroy, &s, sizeof(g_destroy));

    os_log(g_log,
           "vashim: real VA2 handle=%{public}p create=%{public}p destroy=%{public}p",
           h, (void *)g_create, (void *)g_destroy);

    patch_identify(g_create);
}

__attribute__((visibility("default")))
int AVD_CreateAVDAccelerator(void *out, void *config, void *info)
{
    if (!g_create) {
        os_log(g_log, "vashim: AVD_CreateAVDAccelerator called with no real symbol");
        fprintf(stderr, "vashim: AVD_CreateAVDAccelerator called with no real symbol\n");
        return 5;
    }
    os_log(g_log, "vashim: forwarding AVD_CreateAVDAccelerator");
    return g_create(out, config, info);
}

__attribute__((visibility("default")))
void AVD_DestroyAVDAccelerator(void *acc)
{
    if (g_destroy)
        g_destroy(acc);
}
