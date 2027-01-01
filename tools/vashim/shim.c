// vashim: shadow AMDRadeonVADriver2 shim for a one-shot, per-process
// whitelist-bypass experiment. It forwards the two symbols AppleGVA dlsyms
// (AVD_CreateAVDAccelerator, AVD_DestroyAVDAccelerator) to the real VA2 image
// in the dyld shared cache and, at load time only, maps the identify()
// device-id load to a build-time selected device-id in this process's memory.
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

#ifndef VASHIM_FORCE_ID
#define VASHIM_FORCE_ID 0x73ffU
#endif
#ifndef VASHIM_CLASS_ID
#define VASHIM_CLASS_ID 10
#endif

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

static void build_ident_new(uint8_t out[7])
{
    uint32_t id = (uint32_t)VASHIM_FORCE_ID;
    // movl $id,%eax ; nop ; nop   -- skips the loaded device-id, forces the
    // build-time selected id, which identify() dispatches to VASHIM_CLASS_ID.
    out[0] = 0xb8;
    out[1] = (uint8_t)(id & 0xff);
    out[2] = (uint8_t)((id >> 8) & 0xff);
    out[3] = (uint8_t)((id >> 16) & 0xff);
    out[4] = (uint8_t)((id >> 24) & 0xff);
    out[5] = 0x90;
    out[6] = 0x90;
}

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

    uint8_t ident_new[7];
    build_ident_new(ident_new);

    char orig_hex[32], new_hex[32];
    hexbytes(orig_hex, kIdentOrig, sizeof(kIdentOrig));
    hexbytes(new_hex, ident_new, sizeof(ident_new));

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

    memcpy(site, ident_new, sizeof(ident_new));
    __builtin___clear_cache((char *)site, (char *)site + sizeof(ident_new));

    if (used == 1) {
        mach_vm_protect(mach_task_self(), (mach_vm_address_t)page,
                        (mach_vm_size_t)pagesz, FALSE, VM_PROT_READ | VM_PROT_EXECUTE);
    } else {
        mprotect((void *)page, (size_t)pagesz, PROT_READ | PROT_EXEC);
    }

    int ok = memcmp(site, ident_new, sizeof(ident_new)) == 0;
    os_log(g_log,
           "vashim: patched=%{public}d base=%{public}p site=%{public}p %{public}s -> %{public}s "
           "(forced device-id 0x%04x, class %d)",
           ok, (void *)base, (void *)site, orig_hex, new_hex,
           (unsigned)((uint32_t)VASHIM_FORCE_ID & 0xffffU), (int)VASHIM_CLASS_ID);
    fprintf(stderr,
            "vashim: patched=%d base=%p site=%p %s -> %s "
            "(forced device-id 0x%04x, class %d)\n",
            ok, (void *)base, (void *)site, orig_hex, new_hex,
            (unsigned)((uint32_t)VASHIM_FORCE_ID & 0xffffU), (int)VASHIM_CLASS_ID);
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
