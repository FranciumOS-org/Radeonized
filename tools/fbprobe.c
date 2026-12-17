// fbprobe: list and (on request) user-probe AMDRadeonX6000_AmdRadeonFramebuffer
// services, to see which ones the display stack has created and whether a
// framebuffer has a DisplayConnect child after a probe.
//
//   fbprobe list           read-only listing of every matching service
//   fbprobe probe <unit>   IOServiceRequestProbe on ONE service whose IORegistry
//                          location is <unit> (e.g. 2 for ATY,Belknap@2), then
//                          sleep 3 s and print the listing again
//
// Anything else prints usage and does nothing. Nothing is probed by default:
// IOServiceRequestProbe triggers display detection, so it runs only when the
// user names a unit on the command line.
//
// Build: make fbprobe  (-> build/out/fbprobe; IOKit + CoreFoundation)

#include <IOKit/IOKitLib.h>
#include <CoreFoundation/CoreFoundation.h>
#include <mach/mach_error.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define FB_CLASS "AMDRadeonX6000_AmdRadeonFramebuffer"
#define FB_CONNECT_CLASS "IODisplayConnect"
// kIOFBUserRequestProbe (IOFramebufferShared.h; not in the public SDK).
#define FB_USER_REQUEST_PROBE 0x00000001u
#define PROBE_SETTLE_SECONDS 3

static void usage(FILE *f)
{
    fprintf(f,
        "usage: fbprobe list\n"
        "       fbprobe probe <unit>   (unit = IORegistry location, e.g. 2)\n");
}

// Returns 0 and an iterator over every FB_CLASS service, or -1 on failure.
static int fb_iterate(io_iterator_t *it)
{
    CFMutableDictionaryRef match = IOServiceMatching(FB_CLASS);
    if (match == NULL) {
        fprintf(stderr, "fbprobe: IOServiceMatching(%s) returned NULL\n", FB_CLASS);
        return -1;
    }
    // Consumes `match`.
    kern_return_t kr = IOServiceGetMatchingServices(kIOMainPortDefault, match, it);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "fbprobe: IOServiceGetMatchingServices: 0x%08x %s\n",
                (unsigned)kr, mach_error_string(kr));
        return -1;
    }
    return 0;
}

static void service_name(io_service_t svc, char *buf, size_t n)
{
    io_name_t name;
    if (IORegistryEntryGetName(svc, name) != KERN_SUCCESS) {
        snprintf(buf, n, "(unreadable)");
        return;
    }
    snprintf(buf, n, "%s", name);
}

static void service_location(io_service_t svc, char *buf, size_t n)
{
    io_name_t loc;
    kern_return_t kr = IORegistryEntryGetLocationInPlane(svc, kIOServicePlane, loc);
    if (kr != KERN_SUCCESS || loc[0] == '\0') {
        snprintf(buf, n, "(none)");
        return;
    }
    snprintf(buf, n, "%s", loc);
}

// Formats one property as text. Returns "absent" when the key is missing.
static const char *property_text(io_service_t svc, CFStringRef key, char *buf, size_t n)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(svc, key, kCFAllocatorDefault, 0);
    if (v == NULL) {
        return "absent";
    }
    CFTypeID tid = CFGetTypeID(v);
    if (tid == CFNumberGetTypeID()) {
        long long x = 0;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &x)) {
            snprintf(buf, n, "%lld (0x%llx)", x, (unsigned long long)x);
        } else {
            snprintf(buf, n, "(unreadable number)");
        }
    } else if (tid == CFStringGetTypeID()) {
        if (!CFStringGetCString((CFStringRef)v, buf, (CFIndex)n, kCFStringEncodingUTF8)) {
            snprintf(buf, n, "(unreadable string)");
        }
    } else if (tid == CFDataGetTypeID()) {
        CFIndex len = CFDataGetLength((CFDataRef)v);
        const UInt8 *p = CFDataGetBytePtr((CFDataRef)v);
        size_t off = (size_t)snprintf(buf, n, "data[%ld]", (long)len);
        for (CFIndex i = 0; i < len && i < 8 && off < n; i++) {
            off += (size_t)snprintf(buf + off, n - off, " %02x", p[i]);
        }
    } else {
        snprintf(buf, n, "(unsupported type %lu)", (unsigned long)tid);
    }
    CFRelease(v);
    return buf;
}

// 1 if the service has an IODisplayConnect child in the IOService plane,
// 0 if not, -1 if the children could not be read.
static int has_display_connect_child(io_service_t svc)
{
    io_iterator_t kids = IO_OBJECT_NULL;
    if (IORegistryEntryGetChildIterator(svc, kIOServicePlane, &kids) != KERN_SUCCESS) {
        return -1;
    }
    int found = 0;
    io_object_t child;
    while ((child = IOIteratorNext(kids)) != IO_OBJECT_NULL) {
        if (IOObjectConformsTo(child, FB_CONNECT_CLASS)) {
            found = 1;
        }
        IOObjectRelease(child);
    }
    IOObjectRelease(kids);
    return found;
}

static void describe(io_service_t svc, unsigned idx, int with_connect)
{
    char name[160], loc[160], dt[160], pn[160];
    service_name(svc, name, sizeof name);
    service_location(svc, loc, sizeof loc);
    property_text(svc, CFSTR("display-type"), dt, sizeof dt);
    property_text(svc, CFSTR("port-number"), pn, sizeof pn);
    printf("[%u] name=%s location=%s display-type=%s port-number=%s",
           idx, name, loc, dt, pn);
    if (with_connect) {
        int c = has_display_connect_child(svc);
        printf(" IODisplayConnect-child=%s",
               c > 0 ? "yes" : c == 0 ? "no" : "unreadable");
    }
    printf("\n");
    fflush(stdout);
}

// Prints every matching service. Returns the count, or -1 on iteration error.
static int print_listing(int with_connect)
{
    io_iterator_t it = IO_OBJECT_NULL;
    if (fb_iterate(&it) != 0) {
        return -1;
    }
    int count = 0;
    io_service_t svc;
    while ((svc = IOIteratorNext(it)) != IO_OBJECT_NULL) {
        describe(svc, (unsigned)count, with_connect);
        count++;
        IOObjectRelease(svc);
    }
    IOObjectRelease(it);
    return count;
}

static int cmd_list(void)
{
    int n = print_listing(0);
    if (n < 0) {
        return 1;
    }
    if (n == 0) {
        fprintf(stderr, "fbprobe: no services of class %s\n", FB_CLASS);
        return 1;
    }
    return 0;
}

static int cmd_probe(const char *unit)
{
    io_iterator_t it = IO_OBJECT_NULL;
    if (fb_iterate(&it) != 0) {
        return 1;
    }

    // Find the service(s) whose location equals the unit. Refuse ambiguity.
    io_service_t target = IO_OBJECT_NULL;
    int total = 0, matches = 0;
    unsigned matchIdx = 0;
    io_service_t svc;
    while ((svc = IOIteratorNext(it)) != IO_OBJECT_NULL) {
        char loc[160];
        service_location(svc, loc, sizeof loc);
        if (strcmp(loc, unit) == 0) {
            matches++;
            matchIdx = (unsigned)total;
            if (target == IO_OBJECT_NULL) {
                target = svc;     // keep the reference; released below
                svc = IO_OBJECT_NULL;
            }
        }
        if (svc != IO_OBJECT_NULL) {
            IOObjectRelease(svc);
        }
        total++;
    }

    if (total == 0) {
        fprintf(stderr, "fbprobe: no services of class %s\n", FB_CLASS);
        IOObjectRelease(it);
        return 1;
    }
    if (matches == 0) {
        fprintf(stderr, "fbprobe: unit \"%s\" not found among %d service(s)\n", unit, total);
        IOObjectRelease(it);
        return 1;
    }
    if (matches > 1) {
        fprintf(stderr, "fbprobe: unit \"%s\" matches %d services; refusing to probe an ambiguous unit\n",
                unit, matches);
        IOObjectRelease(target);
        IOObjectRelease(it);
        return 1;
    }

    printf("target: [%u] location=%s\n", matchIdx, unit);
    fflush(stdout);
    kern_return_t kr = IOServiceRequestProbe(target, FB_USER_REQUEST_PROBE);
    printf("IOServiceRequestProbe(type 0x%08x) -> kern_return_t 0x%08x (%s)\n",
           (unsigned)FB_USER_REQUEST_PROBE, (unsigned)kr, mach_error_string(kr));
    fflush(stdout);
    IOObjectRelease(target);

    // The iterator is still open, so the target reference stays valid until here.
    sleep(PROBE_SETTLE_SECONDS);
    IOObjectRelease(it);

    printf("listing after probe:\n");
    fflush(stdout);
    int n = print_listing(1);
    if (n < 0) {
        return 1;
    }
    return kr == KERN_SUCCESS ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "list") == 0) {
        return cmd_list();
    }
    if (argc == 3 && strcmp(argv[1], "probe") == 0) {
        return cmd_probe(argv[2]);
    }
    usage(stderr);
    return 2;
}
