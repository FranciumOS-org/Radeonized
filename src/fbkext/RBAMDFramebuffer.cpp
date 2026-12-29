/* SPDX-License-Identifier: MIT */
/* RBAMDFramebuffer: see RBAMDFramebuffer.hpp. */
#include "RBAMDFramebuffer.hpp"
#include "RBCallGate.h"   /* 3bnd-dz: thread-call gate (public KPI only) */
#include "rb_backlight.h"
#include "RBAMDBacklightParams.hpp"   /* 3bnd-ek: refresh() after a 'brig' write */
#include "rb_hubp.h"
#include <architecture/i386/pio.h>   /* 3bnd-ee: inl/outl for the config scan */
#include "rb_defaults.h"
#include "rb_boardid.h"   /* 3bnd-ee: the board verdict both kexts share */
#include "rb_hidpi.h"   /* #9: the HiRes-flag policy */
#include "rb_dmubrgn.h"  /* 3bnd-hn: the permanent reservation floor */
#include "rb_vblsrc.h"  /* #8: the frame clock's initial period */
#include "rb_dpdto.h" /* 3bnd-dq: DTO PHASE, the pixel clock, for the native rate */
#include "rb_panel.h"   /* 2.0.1: EDID physical panel size */
#include "rb_timing.h"  /* B1: getTimingInfoForDisplayMode policy */

static_assert(sizeof(IOTimingInformation) == RB_TIMING_INFO_SIZE,
              "B1 layout: IOTimingInformation must be 0xa8");
static_assert(sizeof(IODetailedTimingInformationV2) == RB_V2_SIZE,
              "B1 layout: IODetailedTimingInformationV2 must be 0xa0");

/* B2: both description layouts and the scalar region are build facts. */
static_assert(offsetof(IODetailedTimingInformationV2, horizontalScaledInset) ==
                  RB_V2_HSCALED_INSET,
              "B2: horizontalScaledInset is not at 0x0c");
static_assert(offsetof(IODetailedTimingInformationV2, verticalScaledInset) ==
                  RB_V2_VSCALED_INSET,
              "B2: verticalScaledInset is not at 0x10");
static_assert(offsetof(IODetailedTimingInformationV2, scalerFlags) ==
                  RB_V2_SCALER_FLAGS,
              "B2: scalerFlags is not at 0x14");
static_assert(offsetof(IODetailedTimingInformationV2, horizontalScaled) ==
                  RB_V2_HSCALED,
              "B2: horizontalScaled is not at 0x18");
static_assert(offsetof(IODetailedTimingInformationV2, verticalScaled) ==
                  RB_V2_VSCALED,
              "B2: verticalScaled is not at 0x1c");
static_assert(sizeof(IODisplayModeInformation) == 0x24,
              "B2: IODisplayModeInformation must be 0x24");
static_assert(sizeof(IOFBDisplayModeDescription) == RB_B2_DESC_FULL_SIZE,
              "B2: IOFBDisplayModeDescription must be 0xcc");
static_assert(offsetof(IOFBDisplayModeDescription, info) == 0,
              "B2: IOFBDisplayModeDescription.info is not at 0x00");
static_assert(offsetof(IOFBDisplayModeDescription, timingInfo) == 0x24,
              "B2: IOFBDisplayModeDescription.timingInfo is not at 0x24");
static_assert(offsetof(IOFBDisplayModeDescription,
                       timingInfo.detailedInfo.v2) == RB_B2_DESC_V2_OFFSET,
              "B2: the V2 body is not at 0x2c in IOFBDisplayModeDescription");
static_assert(sizeof(IODisplayScalerInformation) == 0x30,
              "B2: IODisplayScalerInformation must be 48 bytes");
static_assert(offsetof(IODisplayScalerInformation, scalerFeatures) == 0x10,
              "B2: scalerFeatures is not at 0x10");
static_assert(offsetof(IODisplayScalerInformation, maxHorizontalPixels) ==
                  0x14,
              "B2: maxHorizontalPixels is not at 0x14");
static_assert(offsetof(IODisplayScalerInformation, maxVerticalPixels) == 0x18,
              "B2: maxVerticalPixels is not at 0x18");
#include "rb_aux.h"     /* #13: RB_AUX_COUNT */
#include "rb_osver.h"
#include <libkern/version.h>

#include <IOKit/IOLib.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSString.h>
#include <kern/thread_call.h>
#include <pexpert/pexpert.h>
#include <mach/mach_time.h>

#define LOG(fmt, ...) IOLog("RBAMDFramebuffer: " fmt "\n", ##__VA_ARGS__)

OSDefineMetaClassAndStructors(RBAMDFramebuffer, IOFramebuffer)

namespace {

/* Every one of these was read off this machine, not chosen.
 *
 * `.Display_boot`'s live IOFBConfig carries a single mode, ID 100, with
 * DM = 80070000 38040000 3fd58f00 00000000, i.e. nominalWidth 0x780 = 1920,
 * nominalHeight 0x438 = 1080, refreshRate 0x008fd53f in 16.16 fixed = 143.83 Hz,
 * maxDepthIndex 0; and DF = 0x400003. The plugin's BAR5 OTG sampler measured
 * the same panel independently at 143.908 Hz by latching both endpoints on an
 * OTG0_FRAME_COUNT edge (2rn/2rm), which is the control on the 16.16 value.
 *
 * IOFBMemorySize reads 8294400 = 1920 * 1080 * 4, so the rows are NOT padded
 * and bytesPerRow is exactly 7680. The GOP framebuffer is BAR0 offset 0 (2pr).
 */
/* 2y6: the mode ids moved to CLASS constants in the header
 * (kModeIDFast = 100, kModeID60 = 101) because RBAMDFramebufferModes.cpp
 * needs them and this namespace is anonymous - the same trap 2y5 hit with
 * argOn. Nothing here redefines them. */
/* 3fb (issue #4): kWidth / kHeight / kBytesPerRow / kApertureBytes are GONE.
 * They were 1920, 1080, 7680 and 8294400 - this board's panel, the last read
 * live out of IOFBMemorySize - and they were the SOURCE of the mode on every
 * machine that ran this kext, which is the whole of the reported defect.
 * Every consumer now reads geoW/geoH/geoRow/geoAper, derived from the chip in
 * blSetup() by rb_fbmode.h.
 *
 * The four numbers are not lost and are not left here as dead code: they are
 * the hosttest's CONTROL. fbmode_test.c feeds this board's live register
 * words to the derivation and asserts it rebuilds exactly 1920, 1080, 7680
 * and 8294400, so if the derivation ever stops reproducing what was measured
 * here the build fails. Keeping them as `const` as well cost the -Werror trap
 * its ninth appearance in this project (-Wunused-const-variable), which is
 * rule 6's point: "redundant" and "inert" differ, and a measurement's home is
 * the test that pins it, not an unreferenced definition. */

/* 2w9: the VRAM byte offset published as `ATY,fb_offset`. Non-zero because the
 * accelerator's gate rejects 0 (see the long note in start()). 16 MB is the
 * first offset that is both non-zero and clear of BAR0's first 16 MB, which
 * this project's own probe rules already treat as the boot framebuffer's. */
const UInt32 kAtyOffsetDefaultMB    = 16;

/* 2sr: THE BOOT-ARG IS THE REAL DISARM. The NVRAM one-shot is not.
 *
 * `rbgpu-fb` survived a reboot after being removed and read back as absent
 * (2sq), and the kernel says why that is possible:
 * `IODTNVRAMVariables::removeProperty` tail-jumps to
 * `IODTNVRAM::removePropertyWithGUIDAndName`, which calls **no** sync - the
 * removal is in memory until something else commits it. Only
 * `setPropertyWithGUIDAndName` calls `IODTNVRAM::syncInternal`, and it is the
 * single referrer of `IONVRAM-FORCESYNCNOW-PROPERTY` in the whole kernel. So
 * the read-back we perform proves the in-memory state and nothing about flash.
 *
 * docs/RULES.md rule 9 already states the answer, learned on other features and
 * not applied to this one: *the feature needs the arg AND the key, so without
 * the arg a stuck key is inert.* So arming requires BOTH, and the boot-arg -
 * removed with `tools/efi.sh bootarg remove -rbgpuownfb`, which edits a file and
 * is durable in a way an NVRAM one-shot demonstrably is not - is what makes a
 * stuck key harmless.
 *
 * The one-shot is kept for what it is good at: making a single armed boot
 * single, so a repeat needs a deliberate `nvram` command. It is no longer load
 * bearing for safety.
 *
 * Also mirrors RembrandtGPUPeer::armed()'s bounded retry for the /options race
 * (2in); shorter here because probe() runs after IODT matching has begun. */
/* 2xw: THE PANEL IS OURS BY DEFAULT, AND THE KEYS CHANGED DIRECTION.
 *
 * Until 2xw this needed `-rbgpuownfb` in boot-args AND `nvram rbgpu-fb=1`,
 * re-armed before every boot, because a framebuffer that takes the panel and
 * then fails leaves a screen that cannot be used to undo it - 2wj's boot 196
 * had to be disarmed from Windows. The configuration has been stable since
 * boot 215, so the default is now to take the panel, and the two keys that
 * used to arm it are read the other way round:
 *
 *   `-rbgpuoff` / `-rbgpustock` in boot-args  -> decline, always. RULE 38 is
 *       why this is not optional: the panel taken with no accelerator
 *       underneath freezes on the last frame drawn, so the boot-arg that
 *       disarms the accelerator must disarm this too, in the same boot.
 *   `nvram rbgpu-fb=0`                        -> decline. The user's durable
 *       disarm; we never write this key any more.
 *   `rbgpu-safe` still set                    -> decline. The plugin's boot
 *       sentinel (2xw) sets it before arming and clears it once a boot has
 *       survived a minute, so a boot that froze or panicked leaves it set and
 *       this one comes up stock. The plugin clears it, not us - one writer
 *       per key, so a stuck key can only ever mean "be careful".
 *
 * Everything on the refuse path says which of those it was (rule 14), because
 * "declined on purpose" and "never ran" look identical from the registry.
 *
 * Keeps 2in's bounded retry for the /options race. A difference worth stating:
 * if /options cannot be read at all, we now take the panel, where the one-shot
 * form declined - default-on means an unreadable NVRAM cannot hide a disarm,
 * and the boot-arg is the disarm that still works in that case. */
uint32_t armRefuseWhy = 0;   /* 0 armed, 2 -rbgpuoff/-rbgpustock, 3 rbgpu-fb=0,
                              * 4 /options unreachable (armed anyway),
                              * 5 -rbgpunoownfb, 6 the sentinel latch,
                              * 7 rbgpu-arm=0 (rule 38), 9 the peer ran first
                              * and said stock, 10 the peer ran first and said
                              * armed, 11 the 3fb geometry derivation refused
                              * so there is no mode to publish (issue #4) */

/* 2xz: the framebuffer's half of the OS gate. The plugin asks the identical
 * question in rbgpu_os_measured(), off the identical kernel global, because
 * rule 38 is only satisfied when both halves answer it the same way - and
 * this half can probe before the plugin has run at all, so it cannot ask the
 * plugin.
 *
 * What it gates here is narrower than in the plugin and that is deliberate.
 * This kext has no offsets into any Apple driver object: it is an
 * IOFramebuffer subclass, every register it touches is the APU's own and
 * carries a Linux header citation, and the one Apple structure it reads is
 * IODetailedTimingInformationV2 through the public header. So nothing here
 * NEEDS RB_OSD_KEXTOFF. It still honours it, for one reason: rule 38's own
 * case. The panel taken with no accelerator underneath freezes on the last
 * frame drawn, and on an OS where the plugin comes up stock there IS no
 * accelerator underneath. Declining the panel together is the whole point. */
static bool osMeasured(void)
{
    static int cached = -1;

    if (cached < 0) {
        char buf[16];
        const int major = version_major;
        const bool ok   = rb_os_derived(major, RB_OSD_KEXTOFF) != 0;

        cached = (ok || PE_parse_boot_argn("-rbgpuosforce", buf, sizeof(buf)))
                 ? 1 : 0;
        if (!ok) {
            LOG("2xz: Darwin %d (%s) - nothing in this tree was measured here; "
                "%s", major, rb_os_name(major),
                cached ? "-rbgpuosforce is in boot-args, so arming anyway"
                       : "declining the panel so it is not taken with no "
                         "accelerator underneath (rule 38)");
        }
    }
    return cached != 0;
}

/* 3bnd-ed / 3bnd-ee: THIS BOARD. The same decision as the plugin's
 * rbgpu_board_ok() (RembrandtGPUPeer.cpp), made by the same rb_board_decide()
 * in src/common/rb_boardid.h over the same two sources, registry first and the
 * bounded PCI config scan only when the registry holds no 1002:1681 (rule 38).
 * SMBIOS is spoofed by OpenCore and is not used. A consult with no 1002:1681
 * seen returns "no board" for that consult and is NOT cached (B7). */
static bool rbBoardWord(IORegistryEntry *e, const char *name, uint32_t *out)
{
    OSData *d = OSDynamicCast(OSData, e->getProperty(name));
    if (!d || d->getLength() < 4) {
        return false;
    }
    const uint8_t *p = static_cast<const uint8_t *>(d->getBytesNoCopy());
    *out = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
    return true;
}

static rb_board_scan_t rbBoardRegistryScan(void)
{
    rb_board_scan_t s = { 0, 0 };
    OSDictionary *match = IOService::serviceMatching("IOPCIDevice");
    if (!match) {
        return s;
    }
    OSIterator *it = IOService::getMatchingServices(match);   /* consumes match */
    if (!it) {
        return s;
    }
    while (IORegistryEntry *e = OSDynamicCast(IORegistryEntry, it->getNextObject())) {
        uint32_t v = 0, d = 0, sv = 0, sd = 0;
        if (rbBoardWord(e, "vendor-id", &v) && rbBoardWord(e, "device-id", &d) &&
            rbBoardWord(e, "subsystem-vendor-id", &sv) &&
            rbBoardWord(e, "subsystem-id", &sd)) {
            rb_board_scan_feed(&s, v, d, sv, sd);
        }
    }
    it->release();
    return s;
}

static uint32_t rbBoardCfgRead(void *ctx, uint32_t addr)
{
    (void)ctx;
#if defined(__x86_64__)
    outl(0xCF8, addr);
    if (inl(0xCF8) != addr) {
        return RB_BOARDID_ABSENT;
    }
    return inl(0xCFC);
#else
    (void)addr;
    return RB_BOARDID_ABSENT;
#endif
}

static uint64_t rbBoardConsults = 0;
static int rbBoardCached = -1;      /* -1 = undecided; never set while no GPU seen */

static bool rbBoardResolve(const char *tok)
{
    if (rbBoardCached >= 0) {
        return rbBoardCached != 0;
    }
    rbBoardConsults++;
    rb_board_scan_t reg = rbBoardRegistryScan();
    rb_board_scan_t cfg = { 0, 0 };
    if (!reg.seen) {
        cfg = rb_board_scan_cfg(rbBoardCfgRead, NULL);
    }
    const rb_board_verdict_t v = rb_board_decide(reg, cfg);
    if (v.cacheable) {
        rbBoardCached = v.ok;
    }
    if (v.cacheable || rbBoardConsults == 1) {
        LOG("3bnd-ee: board %s the FA507NU match (1002:1681, subsystem 1043:14c3; %u GPU node(s); how=%u %s; consult %llu, first token %s, %s)",
            v.ok ? "MATCHES" : "does not match", v.gpus, v.how,
            v.how == RB_BOARD_HOW_REGISTRY ? "registry" :
            v.how == RB_BOARD_HOW_CFG ? "config-space" : "none seen",
            (unsigned long long)rbBoardConsults, tok ? tok : "(none)",
            v.cacheable ? "cached" : "NOT cached: no 1002:1681 seen yet");
    }
    return v.ok != 0;
}

bool argOn(const char *tok)
{
    char buf[16], off[64];

    if (!rb_default_on(tok) && rb_board_default_on(tok)) {
        /* 3bnd-ed: the board table. Off only by its negative, and only when the
         * board default applies; otherwise the token keeps its old meaning. */
        const int stock = (PE_parse_boot_argn("-rbgpustock", buf, sizeof(buf)) ||
                           PE_parse_boot_argn("-rbgpuoff", buf, sizeof(buf)) ||
                           !osMeasured()) ? 1 : 0;
        const int master = PE_parse_boot_argn(RB_BOARD_MASTER_OFF, buf, sizeof(buf)) ? 1 : 0;
        const bool derived = rb_off_token(tok, off, sizeof(off)) != 0;
        return rb_board_effective(
                   tok, rbBoardResolve(tok) ||
                        !PE_parse_boot_argn(RB_BOARD_EXTDISP_OFF, buf, sizeof(buf)) ? 1 : 0, stock, master,
                   1 /* have_dmcub: no framebuffer-side board token needs the image */,
                   PE_parse_boot_argn(tok, buf, sizeof(buf)) ? 1 : 0,
                   (derived && PE_parse_boot_argn(off, buf, sizeof(buf))) ? 1 : 0) != 0;
    }
    if (!rb_default_on(tok)) {
        return PE_parse_boot_argn(tok, buf, sizeof(buf)) != 0;
    }
    if (PE_parse_boot_argn("-rbgpustock", buf, sizeof(buf)) ||
        PE_parse_boot_argn("-rbgpuoff", buf, sizeof(buf)) ||
        !osMeasured()) {
        return false;
    }
    if (!rb_off_token(tok, off, sizeof(off))) {
        return true;
    }
    return PE_parse_boot_argn(off, buf, sizeof(buf)) == 0;
}

bool keyReadsZero(IORegistryEntry *options, const char *var, bool *present);

/* 2xx: does a "0" in this key mean the user disarmed us, or is it the value
 * one of our own pre-2xw builds wrote when it spent a one-shot by overwrite?
 * `rb_key_disarms` in rb_defaults.h holds the rule, and the plugin asks it
 * the same question with the same inputs - rule 38 is only satisfied if both
 * halves answer identically, and the framebuffer may well probe BEFORE the
 * plugin's migration has run. */
bool keyDisarms(IORegistryEntry *options, const char *var)
{
    bool zero = keyReadsZero(options, var, nullptr);
    bool gen  = options->getProperty(RB_GEN_KEY) != nullptr;

    if (zero && !gen && !rb_key_disarms(var, 1, 0)) {
        LOG("%s reads \"0\" but " RB_GEN_KEY " is absent, so that is a spent "
            "pre-2xw one-shot and not a disarm (2xx); ignoring it.", var);
    }
    return rb_key_disarms(var, zero ? 1 : 0, gen ? 1 : 0) != 0;
}

bool keyReadsZero(IORegistryEntry *options, const char *var, bool *present)
{
    OSObject *val = options->getProperty(var);
    if (present) {
        *present = val != nullptr;
    }
    if (!val) {
        return false;
    }
    /* `nvram var=1` stores an OSData, so check the first byte rather than
     * expecting a string - the 2cs lesson, unchanged. */
    if (auto data = OSDynamicCast(OSData, val)) {
        return data->getLength() >= 1 &&
               *static_cast<const char *>(data->getBytesNoCopy()) == '0';
    }
    if (auto str = OSDynamicCast(OSString, val)) {
        return str->isEqualTo("0");
    }
    return false;
}

bool armedOnce(void)
{
    char flag[16];

    if (PE_parse_boot_argn("-rbgpuoff", flag, sizeof(flag)) ||
        PE_parse_boot_argn("-rbgpustock", flag, sizeof(flag))) {
        LOG("-rbgpuoff or -rbgpustock is in boot-args, so the accelerator is "
            "not armed either; declining the panel (rule 38 - the panel taken "
            "with no accelerator underneath freezes). IONDRVFramebuffer keeps "
            "it.");
        armRefuseWhy = 2;
        return false;
    }

    if (!argOn("-rbgpuownfb")) {
        LOG("-rbgpunoownfb is in boot-args; declining the panel, so "
            "IONDRVFramebuffer keeps it and the desktop composites in "
            "software (2wl measured that configuration as usable).");
        armRefuseWhy = 5;
        return false;
    }

    IORegistryEntry *options = nullptr;
    unsigned tries = 0;
    for (; tries < 5; tries++) {
        options = IORegistryEntry::fromPath("/options", gIODTPlane);
        if (options) {
            break;
        }
        IOSleep(100);
    }
    if (!options) {
        LOG("/options not found after %u tries; taking the panel anyway (2xw: "
            "armed by default, and an unreadable NVRAM cannot hold a disarm - "
            "`-rbgpuoff` in boot-args is the disarm that always works)", tries);
        armRefuseWhy = 4;
        return true;
    }

    /* RULE 38, as a check instead of a comment. The framebuffer writes HUBP
     * from `setAttribute('amtr')` and from nowhere else, so with the panel
     * taken and no accelerator underneath the screen freezes on whatever was
     * last drawn - guaranteed, not merely possible. It happened after boot
     * 197. The accelerator's own durable disarm is `nvram rbgpu-arm=0`, so
     * that key has to decline the panel too, in the same boot. */
    if (keyDisarms(options, "rbgpu-arm")) {
        LOG("rbgpu-arm reads \"0\", so the accelerator will not arm; declining "
            "the panel as well (rule 38 - the panel with no accelerator "
            "underneath freezes on the last frame).");
        armRefuseWhy = 7;
        options->release();
        return false;
    }
    if (keyDisarms(options, "rbgpu-fb")) {
        LOG("rbgpu-fb reads \"0\"; declining the panel. That is the durable "
            "disarm - re-arm with `sudo nvram -d rbgpu-fb`.");
        armRefuseWhy = 3;
        options->release();
        return false;
    }
    /* 2xw: if the peer has already run, its answer beats any key we could
     * read - see the long note at its setProperty("RBGPUStock"). This is the
     * only thing that makes the sentinel latch unambiguous for us: "1" means
     * "the previous boot did not survive" when we probe first, and "this boot
     * is still proving itself" when we probe second, and nothing in NVRAM
     * tells the two apart. */
    if (OSDictionary *match = IOService::serviceMatching("RembrandtGPUPeer")) {
        IOService *peer = IOService::copyMatchingService(match);
        match->release();
        if (peer) {
            OSBoolean *stock = OSDynamicCast(OSBoolean,
                                             peer->getProperty("RBGPUStock"));
            bool peerStock = stock != nullptr && stock->isTrue();
            peer->release();
            if (stock) {
                LOG("the peer has already run and says stock=%d; %s (rule 38 - "
                    "its answer decides, not the sentinel latch, which cannot "
                    "be told apart from this boot's own)",
                    peerStock ? 1 : 0,
                    peerStock ? "declining the panel" : "taking the panel");
                armRefuseWhy = peerStock ? 9 : 10;
                options->release();
                return !peerStock;
            }
        }
    }

    bool safePresent = false;
    bool safeZero = keyReadsZero(options, "rbgpu-safe", &safePresent);
    if (safePresent && !safeZero) {
        LOG("rbgpu-safe is still set, so the previous boot did not survive its "
            "first minute; declining the panel for this boot. The plugin "
            "clears the latch, so the next boot takes it again.");
        armRefuseWhy = 6;
        options->release();
        return false;
    }

    LOG("taking the panel (2xw: armed by default). Disarm for one boot with "
        "`sudo nvram rbgpu-fb=0`, or durably with `sudo tools/efi.sh bootarg "
        "add -rbgpuoff`.");
    armRefuseWhy = 0;
    options->release();
    return true;
}

} /* namespace */

/* 2y5: the one way out of this file's anonymous namespace. */
bool RBAMDFramebuffer::argEnabled(const char *tok)
{
    return argOn(tok);
}

/* Did we DISPLACE the boot framebuffer, or are we attached beside it?
 *
 * This is not a configuration flag, it is a fact about this instance, and it is
 * readable: only one driver wins a given (provider, IOMatchCategory) pair, so an
 * instance whose own IOMatchCategory is `IOFramebuffer` took that category from
 * IONDRVSupport's personality and therefore owns the panel and the console. Any
 * other category means IONDRVFramebuffer is still there and still the console.
 *
 * Two answers depend on it, and both were wrong before this existed:
 *
 *   isConsoleDevice()   - claiming the console while IONDRVFramebuffer holds it
 *                         invites IOFramebuffer to hand the kernel console to an
 *                         instance that is not driving it. On a framebuffer that
 *                         is the screen, that is a black screen with no SSH.
 *   getConnectionCount()- claiming a live connection beside the real framebuffer
 *                         conjures a second 1920x1080 display for WindowServer.
 *
 * In the beside configuration the truthful answers are "no" and "none", and the
 * whole point of that configuration is to exercise IOFramebuffer::start() while
 * the real framebuffer keeps the display. Answering otherwise would be claiming
 * hardware we are not driving - the shape of error rule 17 is about. */
bool RBAMDFramebuffer::ownsPanel(void)
{
    if (auto cat = OSDynamicCast(OSString, getProperty(gIOMatchCategoryKey))) {
        return cat->isEqualTo("IOFramebuffer");
    }
    /* No category property at all: assume we do NOT own the panel. The safe
     * direction for an unknown is the one that touches nothing. */
    return false;
}

IOService *RBAMDFramebuffer::probe(IOService *provider, SInt32 *score)
{
    if (!IOFramebuffer::probe(provider, score)) {
        return nullptr;
    }
    if (!OSDynamicCast(IOPCIDevice, provider)) {
        LOG("provider is not an IOPCIDevice; declining");
        return nullptr;
    }
    /* Refuse unless both gates are armed. The one-shot removal is checked
     * in memory; only the boot-arg is a durable disarm (2sq/2sr). */
    if (!armedOnce()) {
        return nullptr;
    }
    LOG("armed; claiming the IOFramebuffer match category on %s (score %d)",
        provider->getName(), score ? *score : 0);
    return this;
}

bool RBAMDFramebuffer::start(IOService *provider)
{
    rb_blhist_init(&blHist);   /* 3bnd-ef: before any publisher can run */
    pci = OSDynamicCast(IOPCIDevice, provider);
    if (!pci) {
        return false;
    }
    /* 3bnd-dz: the lock that serialises the dial body (setProperties). Allocated here, never
     * freed: a kext that unloads panics anyway, and a free could race a waiting dial. */
    dialLock = IOLockAlloc();
    dialDenied = 0;
    dbgPtr = argOn("-rbgpudbgptr");
    if (!dialLock) {
        return false;
    }
    bzero(interrupts, sizeof(interrupts));
    vblRunning = false;
    vblFires = 0;
    vblEnables = 0;
    vblNextDeadline = 0;
    vblResyncs = 0;

    /* 2wc: 'amtr'. Armed with -rbgpufbamtr; the flag is published
     * UNCONDITIONALLY a few lines below, because rule 15's cheapest
     * independent check that the new binary is the one running is a key the
     * new code publishes whatever the boot-args say. */
    amtrArmed = false;
    amtrSnapped = false;
    amtrGets = 0;
    amtrSets = 0;
    selfDisarmed = false;
    amtrPeak = 0;
    amtrBucket = 0;
    amtrNoFlip = 0;
    amtrPtr = 0;
    amtrRefused = 0;
    bzero(amtrSnap, sizeof(amtrSnap));
    /* 2A0: the frame-time budget starts ON. It is two mach_absolute_time()
     * reads and four adds per transaction at ~73 transactions a second, and
     * the control for that claim is `{"RBFBFtOn": 0}` inside the same boot
     * (rule 16 wants the suspect removable, not absent). */
    ftOn = true;
    ftPrevExit = 0;
    ftResets = 0;
    rb_ft_reset(&ftWork);
    rb_ft_reset(&ftGap);
    rb_ft_reset(&ftGet);
    rb_ft_reset(&ftVbl);
    ftPrevGetExit = 0;
    ftPrevGetHeld = false;
    rb_ft_reset(&ftRetry);
    rb_ft_reset(&ftPoll);
    ftHoldStart = 0;
    ftHoldAsks = 0;
    rb_ft_reset(&ftLatchWait);
    rb_ft_reset(&ftHoldRunAsks);
    rb_ft_reset(&ftPendWait);
    rb_ft_reset(&ftPendRunAsks);
    rb_ft_hist_reset(&ftPendHist);
    ftPendStart = 0;
    ftPendAsks = 0;
    amtrFlipSnapped = false;
    amtrFlipPtr = 0;
    amtrFlipRefused = 0;
    bzero(amtrFlipSnap, sizeof(amtrFlipSnap));
    amtrFlipPitch = 0;
    amtrFlipPitchExp = 0;
    amtrFlipPitchSets = 0;
    amtrFlipPitchBad = 0;
    amtrSetsAtApply = 0;
    amtrApplyMarked = false;
    {
        amtrArmed = argOn("-rbgpufbamtr");
    }

    /* 2wh: the HUBP write. Armed with -rbgpufbhubp, and it needs
     * -rbgpufbamtr too, because the address it writes arrives only through
     * setAttribute('amtr'). Rule 30: both names are whole tokens and neither
     * prefixes the other, so PE_parse_boot_argn cannot confuse them.
     * rbgpufbhubpmax=<N> bounds the writes for a deliberately conservative
     * first boot; 0 or absent means unlimited, which is what a live display
     * needs. */
    hubpArmed = false;
    hubpAll = false;
    /* 2x3: -rbgpufbpoll. Rule 30 checked against every existing token: it
     * neither prefixes nor is prefixed by -rbgpufbaty / -rbgpufbamtr /
     * -rbgpufbhubp / -rbgpufbretire / -rbgpufbflipall / -rbgpufbvbl /
     * -rbgpufbvram / -rbgpufbaccel / -rbgpufbmatch / -rbgpufbnocrumb. */
    pollArmed = false;
    pollReads = 0;
    pollChanges = 0;
    pollFirstSeen = 0;
    {
        pollArmed = argOn("-rbgpufbpoll");
    }

    /* #9: HiDPI. Rule 30 - the whole token list was extracted from the tree
     * and scanned: -rbgpufbhidpi neither prefixes nor is prefixed by any
     * existing token (the closest, -rbgpufbhubp, differs at the fifth
     * character). The control for that scan is that the same method does find
     * the real pairs already in the tree, -rbgpuagdc/-rbgpuagdccaps and
     * -rbgpudalfb/-rbgpudalfbreal, so a null here is a reading (rule 26). */
    hidpiArmed = false;
    hidpiModeAsks = 0;
    hidpiFlagsGiven = 0;
    {
        hidpiArmed = argOn("-rbgpufbhidpi");
    }

    /* #8: rule 30 - -rbgpufbnative's neighbours are -rbgpufbnocrumb and
     * -rbgpufbnotready, neither a prefix of it nor prefixed by it. */
    /* 3bnd-dq: default on. Until start() derives a rate, the safe 60 Hz
     * stands, so nothing ever advertises a number nobody measured. */
    nativeArmed = false;
    nativeMhz = 0;
    nativeDtoHz = 0;
    nativeRate1616 = kRefreshRateSafe1616;
    nativeWhy = RB_REFRESH_DISARMED;
    nativePeriodNs = 0;
    nativeSrc = RB_VBLSRC_CONST;
    {
        nativeArmed = argOn("-rbgpufbnative");
    }

    /* B1: opt-in, default off. No mode list, no register writes. */
    timingArmed = false;
    timingReady = false;
    timingWhy = 0;
    timingConvertWhy = 0;
    timingAsks = 0;
    timingValid = 0;
    bzero(timingV2, sizeof(timingV2));
    {
        timingArmed = argOn("-rbgpufbtiming");
    }

    /* B2: validateDetailedTiming() dry-run, opt-in and default off.
     *   -rbgpufbscaledtiming  observe/validate calls; never installs.
     *   -rbgpufbscaler         publish declaration-only IOFBScalerInfo
     *                          (downsample, max 5120x3200) so the OS may
     *                          reach the validate preflight.
     * Rule 30: both differ from -rbgpufbtiming at the first character after
     * "-rbgpufb" (s vs t), from each other after "-rbgpufbscale" (d vs r),
     * and from -rbgpufbsleep/-rbgpufbstrm after "-rbgpufbs". */
    scaledTimingArmed = false;
    scalerArmed = false;
    scalerPublished = false;
    scaledWriteArmed = false;
    b3Diag1440 = false;
    b3DeferArmed = false;
    scalerMaxW = RB_B2_SCALER_MAX_W;
    scalerMaxH = RB_B2_SCALER_MAX_H;
    validateCalls = 0;
    validateRefused = 0;
    validateDryRuns = 0;
    validateWhy = 0;
    validateLayout = 0;
    validateReqW = 0;
    validateReqH = 0;
    validateScaledW = 0;
    validateScaledH = 0;
    validateInsetH = 0;
    validateInsetV = 0;
    validateFlags = 0;
    {
        scaledTimingArmed = argOn("-rbgpufbscaledtiming");
        scalerArmed = argOn("-rbgpufbscaler");
        /* B3: explicit opt-in write arm, never default-on. Rule 30: it
         * differs from -rbgpufbscaledtiming at w/t and -rbgpufbscaler at
         * w/r, and prefixes/extends neither. Its derived negative is not
         * used because opt-in tokens have no default table entry. */
        scaledWriteArmed = argOn("-rbgpufbscaledwrite") &&
                           !argOn("-rbgpustock") && !argOn("-rbgpuoff");
        /* 3bnd-ig: diagnostic-only 1440x900 exposure, default off. Rule 30:
         * -rbgpufb1440diag begins with '-rbgpufb1', which no other token
         * shares; it neither prefixes nor is prefixed by any existing
         * -rbgpufb* name. It also requires the scaled write arm. */
        /* 3bnd-io: 1440x900 graduated from diagnostic to a normal B3 tier.
         * The write arm remains the gate; the old diag boot-arg no longer
         * needs to be present. */
        b3Diag1440 = scaledWriteArmed;
        /* 3bnd-iv: deferred write. 3bnd-ja promoted the token to default-on
         * (off: derived -rbgpunofb3defer, or -rbgpustock/-rbgpuoff via argOn).
         * Rule 30: it starts with '-rbgpufb3', a prefix no other -rbgpufb*
         * token has, and it neither prefixes nor is prefixed by any current
         * token. The B3 write arm itself stays opt-in. */
        b3DeferArmed = scaledWriteArmed && amtrArmed &&
                       argOn("-rbgpufb3defer");
    }

    /* #13 (3iss-d): rule 30 - -rbgpufbedid has no prefix neighbour in the
     * token table. Opt-in until measured on hardware; when disarmed, DDC
     * stays declined and the panel keeps the existing fallback behaviour. */
    ddcArmed = false;
    ddcReady = false;
    ddcSrc = RB_DDC_SRC_NONE;
    ddcWhy = RB_DDC_WHY_DISARMED;
    ddcBlockCount = 0;
    ddcDefers = 0;
    ddcInst = RB_AUX_COUNT;
    ddcPhysWcm = 0;
    ddcPhysHcm = 0;
    ddcConnectCalls = 0;
    ddcBlockCalls = 0;
    ddcLastBlock = 0;
    bzero(ddcEdid, sizeof(ddcEdid));
    {
        ddcArmed = argOn("-rbgpufbedid");
    }
    /* 2.0.1: rule 30 - -rbgpufbpanelsize has no prefix neighbour in the token
     * table. Default-on; the failure path is the pre-fix zero-size fallback. */
    panelSizeArmed = false;
    panelWmm = 0;
    panelHmm = 0;
    panelSizeWhy = 0;
    {
        panelSizeArmed = argOn("-rbgpufbpanelsize");
    }
    hubpMax = 0;
    hubpRejectAddr = 0;
    hubpRejectWhy = 0;
    {
        hubpArmed = argOn("-rbgpufbhubp")
                    && amtrArmed;
        /* 2wm: rule 30 - NOT -rbgpufbhubpall, because `-rbgpufbhubp` would
         * prefix it and a shell grep for the existing arg would then match
         * the new one. -rbgpufbflipall neither prefixes nor is prefixed by
         * any token already in use. */
        hubpAll = argOn("-rbgpufbflipall")
                  && hubpArmed;
        int maxn = 0;
        if (PE_parse_boot_argn("rbgpufbhubpmax", &maxn, sizeof(maxn)) &&
            maxn > 0 && maxn <= 1000000) {
            hubpMax = (uint64_t)maxn;
        }
        /* 2zk: rbgpufbpubms=<0..10000>, the hot-path publish throttle in
         * milliseconds. Default 500, which is already four times slower than
         * the 288-vblank periodic publish and so changes nothing anyone
         * reads. 0 restores the unthrottled pre-2zk behaviour and is the A
         * side of the comparison (rule 44). Rule 40: parsed as a binary int,
         * and a value outside the range leaves the default rather than being
         * clamped silently - RBFBPubMs publishes what took effect. */
        pubMs = 500;
        {
            int pms = -1;
            if (PE_parse_boot_argn("rbgpufbpubms", &pms, sizeof(pms)) &&
                pms >= 0 && pms <= 10000) {
                pubMs = (uint32_t)pms;
            }
        }
        pubIntervalAbs = 0;
        pubNextAbs = 0;
        pubHotCalls = 0;
        pubHotDone = 0;
        pubSetsOk = 0;
        pubSetsRefused = 0;
        pubSetsOther = 0;
        pubMsLast = -1;
        if (pubMs != 0) {
            nanoseconds_to_absolutetime((uint64_t)pubMs * 1000000ull,
                                        &pubIntervalAbs);
        }
        /* 2xm: -rbgpufbflippend defers a flip programmed over an armed,
         * unlatched one - the tearing mechanism boot 217 measured at 1.75 %
         * of flips. Rule 30: it neither prefixes nor is prefixed by
         * -rbgpufbflipall (they differ at the character after "flip"), and
         * PE_parse_boot_argn matches a whole token regardless. */
        hubpDeferPend = argOn("-rbgpufbflippend") && hubpArmed;
        /* 2xn: -rbgpufbnotready answers the 'amtr' GET the way Apple's own
         * AMDFramebuffer does - NotReady while a transaction is outstanding -
         * instead of claiming instant completion. Rule 30: NOT
         * `-rbgpufbamtrwait`, because `-rbgpufbamtr` would prefix it; nothing
         * in use prefixes `-rbgpufbnotready` or is prefixed by it
         * (`-rbgpufbnocrumb` shares only `-rbgpufbn`). */
        amtrNotReady = argOn("-rbgpufbnotready") && hubpArmed;
        /* 2xp: -rbgpufbotgany relaxes gate 1's OTG1-3 clause so 2or's cheap
         * HDMI test can be run WITHOUT freezing the laptop panel. Rule 30:
         * no token in use prefixes it or is prefixed by it. */
        hubpOtgAny = argOn("-rbgpufbotgany") && hubpArmed;
    }
    /* 3bnd-iv: the deferred path needs hubpProgram() to write the new
     * primary surface address in the same lock window. */
    b3DeferArmed = b3DeferArmed && hubpArmed;
    /* 2xs: -rbgpufbbacklight. Deliberately NOT gated on hubpArmed or
     * amtrArmed: the backlight needs only the panel, and coupling it to the
     * HUBP write would mean a boot that cannot test one cannot test the
     * other (rule 38 names what each half depends on - this half depends on
     * nothing but owning the panel). Rule 30 checked against every token in
     * use: -rbgpufbaty / -rbgpufbamtr / -rbgpufbhubp / -rbgpufbflipall /
     * -rbgpufbflippend / -rbgpufbnotready / -rbgpufbotgany / -rbgpufbretire
     * / -rbgpufbvbl / -rbgpufbvram / -rbgpufbaccel / -rbgpufbmatch /
     * -rbgpufbvramrange / -rbgpufbnocrumb / -rbgpufbpoll - none prefixes
     * -rbgpufbbacklight and it prefixes none of them (the longest shared
     * prefix with any of them is `-rbgpufb`). */
    dmubInit();
    dmubBlArmed = false;
    blArmed = false;
    /* 3bnd-eb: the sleep path. Zeroed here, before any power call can arrive,
     * and published whether or not the feature is armed. */
    fbslArmed = false;
    fbsl.seen_on = 0u;
    fbsl.dark = 0u;
    fbslSavedCount = 0u;
    fbslLastCount = 0u;
    fbslLastAttr = 0u;
    fbslLastValue = 0u;
    fbslPowCalls = 0u;
    fbslConnCalls = 0u;
    fbslOffCalls = 0u;
    fbslOnCalls = 0u;
    fbslUnknown = 0u;
    fbslIgnored = 0u;
    fbslDarkens = 0u;
    fbslLightens = 0u;
    fbslWriteFail = 0u;
    fbslWhileDark = 0u;
    blBuiltIn = false;
    blFloor = RB_BL_LEVEL_FLOOR;
    blFloorRefused = 0;
    {
        blArmed = argOn("-rbgpufbbacklight");
        /* 3bnd-eb: -rbgpufbsleep, default on, disarm -rbgpunofbsleep. Separately
         * armed from the backlight itself: with it off, the panel is never
         * darkened, and the events are still counted. */
        fbslArmed = argOn("-rbgpufbsleep");
        fbslPMUp = false;
        fbslPMRet = kIOReturnSuccess;
        fbslPwrsCalls = 0u;
        /* 2xy: -rbgpufbbuiltin, the AppleBacklightDisplay match. Deliberately
         * NOT `&& blArmed`: arming the match with the write off is a useful
         * boot - it answers "does AppleBacklightDisplay match on this
         * machine" without one register write - and arming the write with the
         * match off is 2xs' own never-booted configuration. Rule 30 and the
         * full reasoning are on getAppleSense in
         * RBAMDFramebufferBacklight.cpp. */
        blBuiltIn = argOn("-rbgpufbbuiltin");
        /* 2y0: -rbgpufbblparm publishes the full-name "brightness" parameter
         * through our own IODisplayParameterHandler. Rule 30 against every
         * token in use: it shares `-rbgpufbb` with -rbgpufbbacklight and
         * -rbgpufbbuiltin and diverges at the next character (l against a
         * and u), so no two of the three prefix each other, and the derived
         * negatives -rbgpunofbblparm / -rbgpunofbbacklight /
         * -rbgpunofbbuiltin are distinct for the same reason. The hosttest
         * asserts it over the whole namespace. */
        blParmArmed = argOn("-rbgpufbblparm");
        /* 2zn: -rbgpufbdmubbl arms the DMCUB route - the one 2zl identified
         * as the real one. Opt-in and will stay opt-in: it is a new
         * hardware-write surface, a 64-byte command into memory the
         * microcontroller reads, and even armed nothing is sent until a
         * userspace trigger names a level (RBAMDFramebufferDMUB.cpp says
         * why the slider is not wired to it). Rule 30 against every token in
         * use: the only one sharing more than `-rbgpufb` is -rbgpufbdrr, and
         * the two diverge at the next character (m against r), so neither
         * prefixes the other and the derived negatives -rbgpunofbdmubbl /
         * -rbgpunofbdrr are distinct for the same reason. */
        dmubBlArmed = argOn("-rbgpufbdmubbl");
        /* 2DC: DOMAIN_CONTROL - the first DMUB_CMD__VBIOS command this
         * project sends, and the only remaining test of whether this
         * firmware EXECUTES an inbox command (2DB retired the other four
         * instruments). Opt-in and the user's decision, by the same
         * precedent 2BA set for the first write outside the panel's pipe.
         *
         * Rule 30: the longest token it shares a prefix with is
         * -rbgpufbdmubbl, and the two diverge at the character after
         * `-rbgpufbdmub` (d against b), so neither prefixes the other and
         * the derived negatives -rbgpunofbdmubdom / -rbgpunofbdmubbl are
         * distinct for the same reason. rb_defaults.h's hosttest does not
         * cover opt-in tokens, so this was checked by hand (2BA).
         *
         * What it can change on the chip: the power state of ONE display
         * DOMAIN that is not the pipe driving the panel - rb_pg_sel_refuse()
         * refuses DOMAIN0 outright - and a power-UP is refused unless that
         * domain is currently in a different state from DOMAIN0's, so the
         * armed default direction turns nothing off. */
        dmubDomArmed = argOn("-rbgpufbdmubdom");
        /* 2E2: the DIG1 transmitter ENABLE. Opt-in for the same reason as
         * the two above - it produces on DMCUB's inbox, which is a hardware
         * write surface - and even armed NOTHING is sent until `dmubbl dig`
         * runs. Token checked by hand against the other `-rbgpufb*` names
         * (rule 30): it diverges from `-rbgpufbdmubdom` and `-rbgpufbdpalt`
         * at the sixth character and prefixes none of them.
         *
         * What it can change on the chip: it asks DMCUB to bring up ONE
         * UNIPHY transmitter. The default target is PHY2, which 2E1 derived
         * from the VBIOS object table as the Type-C port and which 2C1
         * measured dark, and `rb_dig_refuse()` declines PHY0 by name because
         * that is the eDP panel this desktop is running on. */
        digArmed = argOn("-rbgpufbdig");
        /* 310c: SET_PHY_FSM. Arms its own dependency rather than documenting
         * it (rule 34): the before/after survey is the measurement, and that
         * survey rides -rbgpufbdpalt, so arming fsm without it would be an
         * experiment whose instrument is off. Set BEFORE dpaltArmed's own
         * assignment would be setting it before the line that overwrites it -
         * 305's trap - so it is applied after, below. */
        fsmArmed = argOn("-rbgpufbfsm");
        /* And it ARMS ITS OWN DEPENDENCY. The command goes over dmubPush,
         * which refuses with code 1 unless the ring half is armed, so
         * `-rbgpufbdig` alone would otherwise refuse for a reason that looks
         * nothing like its cause - and an experiment needing two tokens in
         * combination is one that gets run with one of them missing (rule
         * 34; 2DA lost two sessions to exactly this shape, and 2E2's kext
         * and tool sides are both single calls for the same reason).
         *
         * Widening the ring arm is safe in the only direction that matters:
         * `dmubBlArmed` maps and locates the ring and permits a push, and
         * every sender behind it is inert until a userspace trigger names
         * something - no level, no pipe, no caps query and no transmitter is
         * sent by arming anything. */
        if (digArmed) { dmubBlArmed = true; }
        if (fsmArmed) { dmubBlArmed = true; }
        /* 2EC: the FE connection, DIG_BE_CNTL.DIG_FE_SOURCE_SELECT - the one
         * step 2E8 established is genuinely ours to write, and the first
         * write this kext makes to the DIG back end.
         *
         * What it can change on the chip: it ORs one front end's bit into
         * one back end's selection field. Instance 0 (the panel's back end,
         * 2E8's FE_SEL 0x1) and front end DIGA (that same panel's stream
         * encoder - the field ACCUMULATES, so ORing it elsewhere would put
         * the live desktop's encoder on a second back end) are both refused
         * BY NAME in `rb_digbe_fe_refuse()`, and the live word must already
         * decode to a DIG_MODE Linux writes or nothing is stored - rule 47
         * asked of a write instead of a read.
         *
         * TOKEN NAME: `-rbgpufbdigfe` would have had `-rbgpufbdig` as a
         * strict prefix, which is exactly rule 30 - two milestones after
         * 2EA hit the same thing with `-rbgpufbdpaltq`. Checked mechanically
         * over all 21 argOn() tokens in src/, both directions.
         *
         * It arms its own dependencies for the same reason `-rbgpufbdig`
         * does (rule 34): the ring, because the FE connect is sequenced
         * inside the transmitter experiment, and the PHY aperture, because
         * these dwords live in the block `dpaltFits` bounds. Even armed
         * NOTHING is written until `build/out/dmubbl dig <phy> fe` names a
         * front end - the dial defaults to 0, which is the documented
         * INVALID and is refused. */
        feArmed = argOn("-rbgpufbfe");
        if (feArmed) { dmubBlArmed = true; }
        /* 305: THE STREAM WRITE on DIG2. Opt-in, and it arms its own read
         * dependency (rule 34): the stream-encoder block must be sampled for
         * the licence to exist at all, and `strencReady` is gated on one of
         * dpalt/dig/fe. `-rbgpufbstrm` was checked against every existing
         * token and is neither one nor a prefix of one, and nor is the
         * derived negative (rule 30; opt-in tokens are not covered by
         * rb_defaults.h's assertion, so that scan is the check).
         *
         * Even armed, NOTHING is written until the tool names a target and
         * triggers: DIG0 and OTG0 are refused BY NAME in the builder, and
         * the write is declined unless THIS call's own sample shows the MSA
         * derivation reproducing the live panel. */
        strmArmed = argOn("-rbgpufbstrm");
        /* 2EF: the DP DTO pixel-clock READ. Opt-in, and it arms NOTHING
         * else - unlike every DMUB experiment beside it, this writes no
         * register, sends no command and produces nothing on any ring. It is
         * four MMIO reads per pipe at a segment this kext has never
         * addressed, plus the same four offsets at the segment it has, as the
         * alias control.
         *
         * WHY OPT-IN ANYWAY, when it is read-only: the offsets COLLIDE with
         * the DOMAIN power-gating block at the base this kext already holds
         * (0x0080..0x0083 at BASE_IDX 2 are DOMAIN0/1's config and status),
         * so a boot that reads them is a boot establishing an address, and
         * every boot before it should read exactly what it read. The WRITE
         * those addresses are for is a later milestone and must not be built
         * until this read comes back from hardware.
         *
         * TOKEN NAME, rule 30, checked mechanically over every quoted
         * `-rbgpu*` literal in src/ and tools/ in both directions, with
         * `-rbgpufbdigx` as a known-colliding control so the scan itself was
         * verified (rule 26 - a search is an instrument). The `-rbgpufbd`
         * family is the crowded one: -rbgpufbdig, -rbgpufbdmubbl,
         * -rbgpufbdmubdom, -rbgpufbdpalt and -rbgpufbdrr. `-rbgpufbdto`
         * diverges from all five at the character after `d` and prefixes
         * none of them, and the derived negative -rbgpunofbdto is distinct
         * for the same reason. An opt-in token is not in rb_defaults.h's
         * table, so its hosttest does not cover this - hence by hand, here,
         * which is the gap 2BA and 2EA's comments both record. */
        dtoArmed = argOn("-rbgpufbdto");
        /* 2BA: the DPCD read. Opt-in, and the user's decision - it is the
         * first write this project makes to a display block outside the
         * panel's own pipe. Even armed, NOTHING is sent until a userspace
         * trigger names an address (RBAMDFramebufferAux.cpp says what bounds
         * it). Rule 30 against every token in use, and the first draft of
         * this comment got it wrong: the longest shared prefix is NOT
         * `-rbgpufb` but `-rbgpufba`, with **-rbgpufbaccel** in
         * rb_defaults.h. The two diverge at the next character (u against c),
         * so neither prefixes the other and the derived negatives
         * -rbgpunofbaux / -rbgpunofbaccel are distinct for the same reason.
         * Note what does NOT cover this: rb_defaults.h's hosttest asserts the
         * prefix property for tokens IN its table, and an opt-in token is not
         * in the table - so this one is checked by hand, here. */
        auxDpcdArmed = argOn("-rbgpufbaux");
        /* 2F4: the DP transmitter's link block - the PHY side of link
         * training, and a NEW WRITE SURFACE, so it gets its own opt-in rather
         * than riding on the AUX one.
         *
         * Rule 30 BY HAND, because rb_defaults.h's hosttest only covers the
         * tokens in its own table and this is not one of them: no existing
         * token starts with `-rbgpufbt`, and `-rbgpufbtrain` is a prefix of
         * nothing. Scanned both directions over every "-rbgpu*" literal in
         * src/ before being chosen. Anything later wanting to extend this
         * needs a NEW name, not a suffix on this one.
         *
         * RULE 34: it arms its own dependency. dptxTrain() takes its verdict
         * from the sink's lane status over AUX, so without the DPCD half it
         * could write a pattern and then have nothing to read - an experiment
         * whose B side cannot be instrumented. Arming it here rather than
         * documenting it is what 2E2 and 2B6 paid for. */
        dptxArmed = argOn("-rbgpufbtrain");
        if (dptxArmed) { auxDpcdArmed = true; }

        /* 2FA: the SECOND RASTER, optc1_program_timing plus
         * optc31_enable_crtc on a dark pipe. A new write surface on the OTG
         * block, which this project has only ever read, and the one surface
         * here that could take a display down if it were pointed at the
         * wrong instance - so it gets its own opt-in and refuses pipe 0 by
         * name in both halves.
         *
         * RULE 30 BY HAND, because rb_defaults.h's hosttest covers only the
         * tokens in its own table and this is not one. Scanned over every
         * quoted "-rbgpu*" literal in src/ and tools/ in BOTH directions,
         * with `-rbgpufbdtox` as the known-colliding control so the scan
         * itself was verified (rule 26).
         *
         * THE OBVIOUS NAME IS REFUSED. `-rbgpufbotg` would have
         * **`-rbgpufbotgany`** - an existing HUBP dial - as an extension of
         * it, which is the shape rule 30 forbids and which has now bitten
         * four times. `-rbgpufbraster` is neither a prefix of any existing
         * token nor extended by one, and nothing later may extend it with a
         * suffix.
         *
         * RULE 34: this one does NOT arm a dependency, deliberately. Its
         * gate refuses unless that pipe's DP DTO is already running, and the
         * DTO is its own opt-in with its own verdict. Arming `-rbgpufbdto`
         * from here would hide the step whose success this one depends on,
         * and the refusal code (RB_OTGPROG_W_NOCLOCK 45) says exactly which
         * step is missing instead. */
        otgArmed = argOn("-rbgpufbraster");
        /* 2C0. Rule 30 by hand again, for the same reason: this is an
         * opt-in token and rb_defaults.h's hosttest only covers its own
         * table. The kernel's parse is exact (token_len == strlen), so a
         * shared prefix is harmless to it; what matters is that no token
         * EQUALS another. -rbgpufbdpalt shares -rbgpufbd with -rbgpufbdrr and
         * -rbgpufbdmubbl and diverges at p/r/m, and the derived negative
         * -rbgpunofbdpalt is distinct on the same reasoning.
         *
         * Opt-in rather than default-on because this is the only register
         * block in this kext whose documented failure mode is a HANG: Linux
         * calls the path "Legacy path, avoid if possible". A boot that does
         * not pass this reads exactly what every boot before it read. */
        dpaltArmed = argOn("-rbgpufbdpalt");
        /* 305's dependency, armed HERE and not where strmArmed is read:
         * `dpaltArmed` is ASSIGNED on this line, so setting it earlier is
         * setting it before the line that overwrites it. Rule 34 is about an
         * experiment's arm being part of the experiment, and an arm that a
         * later initialiser clobbers is the same defect one level down. */
        if (strmArmed) { dpaltArmed = true; }
        /* 310c, and the trap fired on the first draft: this assignment MUST
         * be after dpaltArmed's own, because dpaltArmed is assigned (not
         * or-ed) at the line above's neighbour and an earlier `= true` is
         * simply overwritten. 305 recorded this for strmArmed; the first
         * draft of 310c put it 155 lines too early and the grep caught it. */
        if (fsmArmed) { dpaltArmed = true; }
        /* 2EA: the QUERY_DP_ALT sweep, and the TOKEN NAME is rule 30 biting
         * for real rather than being checked and cleared. The obvious
         * `-rbgpufbdpaltq` has `-rbgpufbdpalt` - the line directly above -
         * as a strict PREFIX, which is the one arrangement rule 30 names.
         * The kernel's own parse is exact so it would have worked there;
         * what breaks is every shell grep in tools/, and `efi.sh` reporting
         * which rbgpu tokens it kept. So it is `-rbgpufbaltq`, which
         * diverges from the whole `-rbgpufba` family (-rbgpufbaux,
         * -rbgpufbaccel, rbgpufbatymb) at the next character and prefixes
         * nothing. Checked by hand because an opt-in token is not in
         * rb_defaults.h's table and its hosttest therefore does not cover
         * it - the same gap 2BA's comment records.
         *
         * What it can change on the chip: NOTHING. Every field of this
         * command but phy_id is an output and no register is written; the
         * only write is the inbox push 2E9 measured safe. It is opt-in all
         * the same because producing on the DMUB inbox is a write surface
         * (2BA's standard), and because the sweep sends five commands where
         * every other experiment here sends one. */
        dpaltqArmed = argOn("-rbgpufbaltq");
        /* The same self-arm as `-rbgpufbdig`, for the same reason: without
         * it dmubPush refuses with code 1 and the refusal looks nothing
         * like its cause (rule 34). Nothing is sent until the userspace
         * trigger names a fill byte. */
        if (dpaltqArmed) { dmubBlArmed = true; }
        /* rbgpufbblfloor=<N>, in Linux's u16.16 units where 0x10000 is full
         * scale. Rule 40: the value comes back as a BINARY INT of the
         * caller's width, so this is an int and not a char buffer - the bug
         * that made three tunables inert for twenty milestones. Refused
         * outside 1 %..50 %: a floor of 0 is the one state rule 12 says we
         * cannot diagnose from, and a floor above half the range would make
         * the control useless. */
        int floorn = 0;
        if (PE_parse_boot_argn("rbgpufbblfloor", &floorn, sizeof(floorn))) {
            if (floorn >= (int)(RB_BL_LEVEL_FULL / 100u) &&
                floorn <= (int)(RB_BL_LEVEL_FULL / 2u)) {
                blFloor = (uint32_t)floorn;
            } else {
                blFloorRefused = (uint32_t)floorn;
            }
        }
    }
    /* 2wi: -rbgpufbretire. Deliberately NOT named -rbgpufbvbl-something:
     * rule 30 warns that a shell grep for an existing arg matches a longer
     * one, and `-rbgpufbvbl` is already in use. */
    retireArmed = false;
    retireEnables = 0;
    retireKicks = 0;
    retireDelivered = 0;
    vblKickCall = nullptr;
    {
        retireArmed = argOn("-rbgpufbretire");
    }

    hubpSetup();
    drrReset();       /* 2y5: before anything can publish it */
    modeReset();      /* 2y6: and before getDisplayModeCount can be asked */
    b3Reset();        /* B3: scaled slots/counters, before enumeration */
    vblPeriodNs = kVBLPeriodNsSafe;
    vblRetunes = 0;
    otgTimingReset(); /* 2y4: before blSetup, which may not run at all */
    blSetup();        /* 2xs: independent of hubpSetup's result by design */

    /* 3fb (issue #4): a framebuffer that could not learn its own geometry must
     * not take the panel. Falling back to this board's 1920x1080 is exactly
     * the reported failure - WindowServer never starts on a 2560x1600 panel
     * and watchdogd panics ~139 s in - whereas declining leaves the firmware's
     * working framebuffer in place, which is the state `-rbgpuoff` produces
     * and which that reporter confirmed boots. So this is the safe direction,
     * and it is a refusal with a published code rather than a silent one. */
    if (!geoOk) {
        armRefuseWhy = 11;
        LOG("3fb: declining the panel - the geometry derivation refused %u, so "
            "there is no measured mode to publish. The firmware framebuffer "
            "keeps the display. RBFBGeoWhy carries the code.", geoWhy);
        setProperty("RBFBGeoWhy", (UInt64)geoWhy, 32);
        setProperty("RBFBArmWhy", (UInt64)armRefuseWhy, 32);
        return false;
    }
    /* 2y0: AFTER blSetup, because it refuses unless blReady, and BEFORE
     * IOFramebuffer::start() below, because that is what can create an
     * IODisplayConnect - and IOKit matching is asynchronous, so a handler
     * registered afterwards would be racing the display's own driver to
     * exist before IODisplay walks our children. */
    blParamsSetup();
    /* 2y6: BEFORE drrSetup, which declines if the mode table is armed, and
     * before IOFramebuffer::start() below, because that is what asks
     * getDisplayModeCount() - a second mode appearing afterwards would be a
     * mode list that changed under the compositor. */
    modeSetup();
    drrSetup();       /* 2y5: needs blSetup's BAR5 map, so it follows it */
    curSetup();       /* 3bnd-gj: needs hubpSetup's map and hubpOrig */

    /* #8: the frame clock's initial period, derived rather than inherited
     * from this board's constant. AFTER modeSetup, because the mode list's
     * native entry is already a period derived from the same raster and
     * reusing it costs no second spin; the fresh measurement is only for the
     * default path, where neither -rbgpufbmodes nor -rbgpufbdrr ran and
     * nothing has measured anything. Both routes end at the same arithmetic
     * in rb_vblsrc_period_ns(), which the hosttest decides.
     *
     * 3bnd-dq: the constant is gone; a refusal publishes its code and the safe
     * 60 Hz, and nativeSrc says which route won (rule 14). */
    /* 3bnd-dq: THE NATIVE RATE IS DERIVED, NOT THE CONSTANT. Three routes, in
     * order, and each refusal is a code that is published:
     *   - the mode list's native entry, when -rbgpufbmodes built one (already
     *     derived from the same raster);
     *   - otherwise the FRAME_COUNT sampler over the live OTG0 raster, checked
     *     against the DP DTO PHASE when -rbgpufbdto sampled it (the register
     *     that IS the pixel clock; rate = PHASE / (H*V));
     *   - otherwise the SAFE 60 Hz (RB_VBLSRC_FALLBACK), never 143.83.
     * Not vblRetune(): nothing is armed yet, and vblRetunes must keep meaning
     * "mode switches that retuned the live clock". */
    {
        const uint32_t htot = blRegs ? (blRegs[RB_DPDTO_SEG2_CONTROL +
                                              RB_DPDTO_DW_OTG0_H_TOTAL] &
                                        RB_DPDTO_TOTAL_MASK) : 0u;
        const uint32_t vtot = blRegs ? (blRegs[RB_DPDTO_SEG2_CONTROL +
                                              RB_DPDTO_DW_OTG0_V_TOTAL] &
                                        RB_DPDTO_TOTAL_MASK) : 0u;
        uint32_t mhz = 0;

        if (!nativeArmed) {
            nativeWhy = RB_REFRESH_DISARMED;
            nativeSrc = RB_VBLSRC_FALLBACK;
        } else if (modeArmed && modeCount && modeList[0].period_ns) {
            nativeRate1616 = modeList[0].rate1616;
            nativePeriodNs = modeList[0].period_ns;
            nativeWhy = RB_REFRESH_OK;
            nativeSrc = RB_VBLSRC_MODELIST;
        } else if (blReady && blRegs) {
            nativeMhz = measureMhz(blRegs);
            /* The DTO is read only when its sampler is armed, and then only if
             * this boot's own base check confirms PHASE[0] against THIS
             * measurement, at the segment the alias control vouches for. */
            nativeDtoHz = 0;
            if (dtoReady && dtoPipeVerdict == RB_DPDTO_PIPE_DTO &&
                nativeMhz && htot && vtot &&
                rb_dpdto_base_verdict(dtoWord[0], dtoAlias,
                                      rb_drr_clk_from_mhz(nativeMhz, htot,
                                                          vtot))
                    == RB_DPDTO_BASE_CONFIRMED) {
                nativeDtoHz = dtoWord[0][RB_DPDTO_REG_PHASE];
            }
            nativeWhy = rb_refresh_decide(htot, vtot, nativeMhz, nativeDtoHz,
                                          &mhz);
            if (nativeWhy == RB_REFRESH_OK) {
                nativeRate1616 = rb_drr_rate1616(mhz);
                nativePeriodNs = rb_drr_period_ns(nativeRate1616);
                nativeSrc = nativeDtoHz ? RB_VBLSRC_DTO : RB_VBLSRC_MEASURED;
            } else {
                nativeSrc = RB_VBLSRC_FALLBACK;
            }
        } else {
            nativeWhy = RB_REFRESH_NO_SOURCE;
            nativeSrc = RB_VBLSRC_NO_MAP;
        }

        if (nativeSrc == RB_VBLSRC_FALLBACK || nativeSrc == RB_VBLSRC_NO_MAP ||
            !nativePeriodNs) {
            nativeRate1616 = kRefreshRateSafe1616;
            nativePeriodNs = kVBLPeriodNsSafe;
        }
        vblPeriodNs = nativePeriodNs;
        LOG("3bnd-dq: native rate %u mHz (16.16 %#x, period %llu ns), src %u, "
            "why %u; totals H%u V%u, sampler %u mHz, DTO %u Hz",
            (unsigned)((uint64_t)nativeRate1616 * 1000u / 65536u),
            (unsigned)nativeRate1616, (unsigned long long)nativePeriodNs,
            (unsigned)nativeSrc, (unsigned)nativeWhy, (unsigned)htot,
            (unsigned)vtot, (unsigned)nativeMhz, (unsigned)nativeDtoHz);
    }

    /* B1: capture the native OTG0 timing once from the same BAR5 mapping
     * blSetup() used, and turn it into a detailed V2. Read-only. Token off
     * changes nothing; no mode is installed here. */
    if (timingArmed && nativeArmed && !nativeMhz) {
        if (modeArmed && modeCount && modeList[0].mhz) {
            nativeMhz = modeList[0].mhz;
        } else if (nativePeriodNs) {
            nativeMhz = rb_vblsrc_mhz_from_ns(nativePeriodNs);
        }
    }
    timingReady = false;
    timingWhy = 0;
    timingConvertWhy = 0;
    bzero(timingV2, sizeof(timingV2));
    if (timingArmed) {
        static const uint32_t kTimingSeg2 = RB_DPDTO_SEG2_CONTROL;
        static const uint32_t kOtgHBlank = 0x1b2bu;
        static const uint32_t kOtgHSyncA = 0x1b2cu;
        static const uint32_t kOtgHSyncCntl = 0x1b2du;
        static const uint32_t kOtgVBlank = 0x1b36u;
        static const uint32_t kOtgVSyncA = 0x1b37u;
        static const uint32_t kOtgVSyncCntl = 0x1b38u;
        struct rb_otg_timing live;
        bzero(&live, sizeof(live));
        if (nativeMhz && blReady && blRegs) {
            live.h_total = blRegs[kTimingSeg2 + RB_DPDTO_DW_OTG0_H_TOTAL];
            live.h_blank_start_end = blRegs[kTimingSeg2 + kOtgHBlank];
            live.h_sync_a = blRegs[kTimingSeg2 + kOtgHSyncA];
            live.h_sync_a_cntl = blRegs[kTimingSeg2 + kOtgHSyncCntl];
            live.v_total = blRegs[kTimingSeg2 + RB_DPDTO_DW_OTG0_V_TOTAL];
            live.v_blank_start_end = blRegs[kTimingSeg2 + kOtgVBlank];
            live.v_sync_a = blRegs[kTimingSeg2 + kOtgVSyncA];
            live.v_sync_a_cntl = blRegs[kTimingSeg2 + kOtgVSyncCntl];
            live.refresh_mhz = nativeMhz;
            const int rc = rb_otg_to_v2(&live, timingV2, sizeof(timingV2));
            timingReady = (rc == RB_OTG_OK);
            timingConvertWhy = rb_timing_start_code(1, 1, timingReady ? 1 : 0);
            timingWhy = timingReady ? RB_TIMING_OK : RB_TIMING_E_CONVERT;
        } else {
            timingConvertWhy = rb_timing_start_code(1, 0, 0);
            timingWhy = RB_TIMING_E_NO_BASE;
        }
        setProperty("RBFBTimingArmed", timingArmed);
        setProperty("RBFBTimingReady", timingReady);
        setProperty("RBFBTimingConvertWhy", (uint64_t)timingConvertWhy, 32);
        setProperty("RBFBTimingWhy", (uint64_t)timingWhy, 32);
        setProperty("RBFBTimingH",
                    (uint64_t)rb_timing_get32(timingV2 + RB_V2_HACTIVE), 32);
        setProperty("RBFBTimingV",
                    (uint64_t)rb_timing_get32(timingV2 + RB_V2_VACTIVE), 32);
        setProperty("RBFBTimingClock",
                    rb_timing_get64(timingV2 + RB_V2_PIXELCLOCK), 64);
    }

    /* B2: DECLARATION ONLY. Publishing kIOFBScalerInfoKey lets CoreDisplay
     * consider a scaled detailed timing; it programs nothing. Gated on its
     * own opt-in token so a default boot is byte-for-byte the B1 behaviour.
     * No register is read or written here. */
    scalerPublished = false;
    if (scalerArmed) {
        IODisplayScalerInformation si;
        bzero(&si, sizeof(si));
        si.scalerFeatures = kIOScaleCanDownSamplePixels;
        si.maxHorizontalPixels = scalerMaxW;
        si.maxVerticalPixels = scalerMaxH;
        setProperty(kIOFBScalerInfoKey, &si, (unsigned int)sizeof(si));
        scalerPublished = true;
        LOG("B2: IOFBScalerInfo published (declaration only): features %#x "
            "max %ux%u - no scaler programmed",
            (unsigned)si.scalerFeatures, (unsigned)si.maxHorizontalPixels,
            (unsigned)si.maxVerticalPixels);
    }
    setProperty("RBFBValidateArmed", scaledTimingArmed);
    setProperty("RBFBScalerArmed", scalerArmed);
    setProperty("RBFBScalerPublished", scalerPublished);
    setProperty("RBFBScalerMaxW", (uint64_t)scalerMaxW, 32);
    setProperty("RBFBScalerMaxH", (uint64_t)scalerMaxH, 32);

    /* #13 (3iss-d): AFTER hubpSetup (so BAR5/HPD/AUX are mapped) and BEFORE
     * IOFramebuffer::start() below, which attaches IODisplayConnect and asks
     * kConnectionSupportsHLDDCSense / hasDDCConnect / getDDCBlock. */
    ddcSetup(provider);
    panelSizeSetup();   /* 2.0.1: from the DDC cache; before IOFramebuffer::start() */

    /* B3 preinstall: place the first validated scaled candidate in the mode
     * table BEFORE IOFramebuffer::start() enumerates it. Gated inside on the
     * opt-in write/timing/scaler tokens; writes no register. */
    b3Preinstall();

    /* 2t0: the breadcrumb target. Opened once and retained, because crumb()
     * is also called from the VBL thread_call and fromPath there would be a
     * registry walk per milestone. A failure is reported, not fatal - rule 14,
     * and the kext must still work with no instrument. */
    crumbStage = 0;
    char nocrumb[16];
    crumbOn = !PE_parse_boot_argn("-rbgpufbnocrumb", nocrumb, sizeof(nocrumb));
    nvram = crumbOn ? IORegistryEntry::fromPath("/options", gIODTPlane) : nullptr;
    /* Snapshot the boot counter the plugin publishes. "?" is a reading too
     * (rule 14): it means the plugin did not run, so a crumb from this boot
     * cannot be told from an older one and must not be trusted. */
    crumbBoot[0] = '?';
    crumbBoot[1] = '\0';
    if (nvram) {
        if (OSObject *bv = nvram->getProperty("rbgpu-boot")) {
            const char *p = nullptr;
            unsigned n = 0;
            if (auto d = OSDynamicCast(OSData, bv)) {
                p = static_cast<const char *>(d->getBytesNoCopy());
                n = d->getLength();
            } else if (auto st = OSDynamicCast(OSString, bv)) {
                p = st->getCStringNoCopy();
                n = st->getLength();
            }
            if (p && n) {
                if (n > sizeof(crumbBoot) - 1) {
                    n = sizeof(crumbBoot) - 1;
                }
                unsigned w = 0;
                for (unsigned i = 0; i < n; i++) {
                    /* `nvram` stores this with a trailing NUL inside the data
                     * ("171%00" as printed), so stop at the first non-digit
                     * rather than copying embedded junk into the key. */
                    if (p[i] < '0' || p[i] > '9') {
                        break;
                    }
                    crumbBoot[w++] = p[i];
                }
                crumbBoot[w] = '\0';
                if (w == 0) {
                    crumbBoot[0] = '?';
                    crumbBoot[1] = '\0';
                }
            }
        }
    }
    setProperty("RBFBCrumbBoot", crumbBoot);
    setProperty("RBFBCrumbOn", crumbOn && nvram != nullptr);
    if (crumbOn && !nvram) {
        LOG("/options not found; crash breadcrumbs are OFF for this boot "
            "(nvram rbgpu-fbcrumb will be stale - do not read it as this boot's)");
    }
    crumb(1);   /* start() entered, provider is an IOPCIDevice */

    /* The firmware already lit the panel and the GOP framebuffer is BAR0
     * offset 0 (2pr), so the aperture is a sub-range of BAR0 rather than
     * anything we program. getDeviceMemoryWithRegister returns a reference
     * owned by the PCI device; withSubRange retains it for us. */
    IODeviceMemory *bar0 = pci->getDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
    if (!bar0) {
        LOG("no BAR0 device memory; refusing to start");
        drrTeardown();     /* 3bnd-dz: a failed start leaves no timer on a dead object */
        blParamsTeardown();
        return false;
    }
    aperture = IODeviceMemory::withSubRange(bar0, 0, geoAper);
    if (!aperture) {
        LOG("could not make the %u-byte aperture sub-range of BAR0", geoAper);
        drrTeardown();     /* 3bnd-dz: a failed start leaves no timer on a dead object */
        blParamsTeardown();
        return false;
    }
    LOG("aperture: BAR0 phys %#llx + 0, %u bytes, %ux%u stride %u",
        bar0->getPhysicalSegment(0, nullptr, 0), geoAper,
        geoW, geoH, geoRow);
    crumb(2);   /* aperture sub-range made */

    /* 3bnd-dz: the callouts take the gate, not the object (see RBCallGate.h). */
    vblGate = rbCallGateNew(this);
    vblCall = vblGate ? thread_call_allocate(vblFiredGate, vblGate) : nullptr;
    if (!vblCall) {
        LOG("thread_call_allocate failed; the vblank will not be delivered");
    }
    /* 2wk: a separate call for the immediate kick, so it can never cancel or
     * reschedule a pending periodic tick. A failure here is reported and not
     * fatal - the periodic path still runs (rule 14). */
    vblKickCall = vblGate ? thread_call_allocate(vblKickedGate, vblGate) : nullptr;
    if (!vblKickCall) {
        LOG("kick thread_call_allocate failed; retirement will rely on the "
            "periodic tick, which boot 195 measured as always too late");
    }
    setProperty("RBFBVBLTimerAllocated", vblCall != nullptr);
    publishVBLState();  // zero is a reading; missing properties are not
    crumb(3);   /* thread_call allocated (or refused, see the property) */

    /* 2t3: these three are INPUTS. IOFramebuffer::open() calls
     * getProperty("IOFBGammaWidth"/"IOFBGammaCount"/"IOFBGammaHeaderSize") on
     * the driver, casts each to an OSNumber and stores it at private+0x1a0 /
     * +0x1a4 / +0x198; when the property is absent the safeMetaCast returns
     * NULL, the je is taken and the field stays ZERO (measured in
     * IOGraphicsFamily at 0x14fc6304-0x14fc63b4). So an absent key does not
     * mean "default gamma", it means "this framebuffer has no gamma", which is
     * what we have been telling IOGraphics - and matches 2sa's
     * `System Gamma - Unknown`, the one DisplayPipeState operation that never
     * resolved.
     *
     * The values are MEASURED, not chosen: they are what IONDRVFramebuffer
     * published on THIS machine (captured in logs/). Rule 17. */
    setProperty("IOFBGammaCount", 256ULL, 32);
    setProperty("IOFBGammaWidth", 8ULL, 32);
    setProperty("IOFBGammaHeaderSize", 12ULL, 32);
    gammaCalls = 0;
    setProperty("RBFBGammaCalls", 0ULL, 64);

    /* 3bnd-eb-2: register as a power driver before the superclass start, which
     * creates the display connects that join this node (rb_fbsleep.h). Gated
     * on -rbgpufbsleep, so disarming it restores the registration-free start. */
    if (fbslArmed) {
        fbPMSetup();
    }
    crumb(4);   /* about to enter IOFramebuffer::start - the superclass */
    if (!IOFramebuffer::start(provider)) {
        LOG("IOFramebuffer::start refused");
        if (fbslPMUp) {         /* 3bnd-eb-2: a refused start leaves no PM node */
            PMstop();
            fbslPMUp = false;
        }
        crumb(5);   /* ...and it refused */
        drrTeardown();     /* 3bnd-dz: a failed start leaves no timer on a dead object */
        blParamsTeardown();
        return false;
    }
    crumb(6);   /* IOFramebuffer::start accepted */

    /* The labels System Profiler reads. 2CA replaces both with values the
     * CHIP reports - see gpuNameSetup() below - but they are published here
     * first, unconditionally, for two reasons. IOFramebuffer registration is
     * in flight and WindowServer is entitled to look at this node at any
     * point (2xx is what a WindowServer that dislikes its framebuffer
     * costs), and the plugin may not have brought the accelerator's register
     * aperture up yet, so a derived value is not available this early.
     *
     * 3bnd-dq: these are the FALLBACK, and the fallback names NOTHING specific.
     * "AMD Radeon 680M" and VRAM 4096 MB were this board's values, so every
     * other Rembrandt (660M, a 4 GB-carve-out tester) was labelled as this
     * machine. Without a measurement the model is the generic name and no
     * VRAM key is published; gpuNameSetup() replaces both only with values
     * the chip reported (rb_gpuname.h). Whether anything in the stack needs
     * VRAM,totalMB when it is absent is NOT established here (3bnd-dq). */
    setProperty("model", "AMD Radeon Graphics");
    setProperty("RBFBModelSrc", "fallback");

    /* 2w9: THE TWO PROPERTIES THE ACCELERATOR READS OFF THE FRAMEBUFFER.
     *
     * Boot 189 measured `pipe->0x340 == 0` as the single reason
     * `AMDRadeonX6000_AMDAccelDisplayPipe::initFramebufferResource`
     * (0xbe49356) returns 0 silently, which leaves `pipe->0x298` unset, which
     * makes `IOAccelDisplayPipe::isActive()` false, which is why
     * `IOAccelDisplayPipeUserClient2::transactionEnd` answered
     * kIOReturnNotReady 140 times. Read from the consumer, not guessed:
     *
     *   AMDRadeonX6000_AMDHWDisplay::getDisplayInfo (0xbe8700e)
     *       info+0x00 = *(uint64_t *)((OSData *)fb->getProperty
     *                                  ("ATY,fb_offset"))->getBytesNoCopy()
     *       info+0x0c = *(uint32_t *)((OSData *)fb->getProperty
     *                                  ("ATY,fb_size"))->getBytesNoCopy()
     *   AMDRadeonX6000_AMDHWDisplay::isDisplayEnabled (0xbe86f9c)
     *       returns `*(uint64_t *)ATY,fb_size != 0`, and
     *       set_display_mode_and_vram (0xbe48604) stores that in pipe->0x35d
     *       and then REQUIRES it to be 1.
     *
     * `info` IS `&pipe->0x340`, passed as the out-parameter of slot 0x130
     * (rule 7: dump 0x140 = getDisplayInfo) from set_display_mode_and_vram.
     * So both of these are hard gates and BOTH VALUES MUST BE NON-ZERO.
     *
     * The class is OSData, established from the use and not from the GOT: the
     * consumer calls vt[0x178] and then DEREFERENCES the result, which is
     * getBytesNoCopy() returning a pointer. An OSNumber would have handed back
     * the value itself. Hence setProperty(key, bytes, length) - the overload
     * AMDFramebuffer itself uses at 0x2a4478/0x2a4523 with ecx = 8.
     *
     * fb_offset is a BYTE OFFSET, not an address. initFramebufferResource adds
     * a base to it before reserving:
     *     addr = pipe->0x340 + hw->0x370->vt[0x1e0]()   (= mem->0x50)
     *     reserveFrameBuffer(pipe, addr, max(info+0x08, info+0x0c), resource)
     * where pipe->0x328 is accel->0x1a38 = AMDRadeonX6000_AMDNavi21Hardware.
     *
     * WHY THE OFFSET IS NOT ZERO, WHICH WOULD BE THE TRUTHFUL VALUE. Our
     * scanout IS at VRAM offset 0 - the GOP framebuffer is BAR0 offset 0 (2pr)
     * and the aperture is withSubRange(bar0, 0, kApertureBytes). But the gate
     * is `cmpq $0x0, (%r15); je fail`, so an offset of 0 is indistinguishable
     * from the property being absent, and AMD's own driver never puts the
     * scanout at offset 0. So this boot deliberately publishes a non-zero
     * offset while the display engine keeps scanning offset 0.
     *
     * THE CONSEQUENCE, STATED PLAINLY: if this works, the pipe goes ACTIVE and
     * the compositor renders at kAtyOffsetDefault while the panel still shows
     * whatever is at offset 0 - so the expected outcome is a stale or wrong
     * IMAGE with a working PIPE. SSH and the probe are the instruments, not the
     * screen. Pointing the scanout at the same offset means writing DCN
     * primary-surface registers, which this kext has never done and which is a
     * separate, narrower step once the chain is proven.
     *
     * Off unless `-rbgpufbaty` is in boot-args. Rule 30: the token is tested
     * whole by PE_parse_boot_argn, and `-rbgpufbaty` neither prefixes nor is
     * prefixed by -rbgpufbvbl / -rbgpufbvram / -rbgpufbvramrange /
     * -rbgpufbaccel / -rbgpufbmatch / -rbgpufbnocrumb. */
    {
        bool atyOn = argOn("-rbgpufbaty");
        setProperty("RBFBAtyArmed", atyOn);
        /* 2xw: why the panel was taken, published unconditionally beside the
         * other arm keys (rule 15). 0 armed by default, 4 /options was not
         * readable and we armed anyway. A DECLINE cannot publish anything -
         * there is no service - and is read the other way round: an
         * IONDRVFramebuffer in ioreg means we declined, and boot-args plus
         * `nvram rbgpu-fb rbgpu-safe` say which of the three reasons it was. */
        setProperty("RBFBArmWhy", (UInt64)armRefuseWhy, 32);
        setProperty("RBFBAmtrArmed", amtrArmed);
        /* 2A2: the hold is a runtime dial now, so its state must be readable
         * or an A/B cannot verify which side it is on (rule 20). */
        setProperty("RBFBAmtrNotReady", amtrNotReady);
        if (atyOn) {
            UInt32 mb = kAtyOffsetDefaultMB;
            int want = 0;
            if (PE_parse_boot_argn("rbgpufbatymb", &want, sizeof(want))) {
                if (want >= 1 && want <= 3072) {
                    mb = (UInt32)want;
                } else {
                    /* Rule 19: a refusal path publishes the value it refused. */
                    setProperty("RBFBAtyOffsetRefused", (UInt64)want, 32);
                    LOG("rbgpufbatymb=%d is outside 1-3072; keeping %u MB",
                        want, mb);
                }
            }
            UInt64 offset = (UInt64)mb << 20;
            UInt64 size   = geoAper;

            /* 3bnd-hn: the plugin reserves [0, cursor_off + 1 MiB) for the
             * cursor, so on a 2560x1600 panel (boot picture 0xFA0000) that
             * reservation reaches 17 MiB and the default 16 MiB ATY window
             * overlaps it by 1 MiB - set_display_mode_and_vram then refuses
             * the display pipe's reserve and the primary plane never takes
             * over. Move only ATY,fb_offset above the reservation; the cursor
             * stays where the plugin reserved it (both halves ask
             * rb_cursor_vram_off). No cursor armed = resv_end 0, unchanged. */
            UInt64 resv_end = argOn("-rbgpudmubmove")
                                  ? RB_DMUBRGN_NDRV1_WIDE : 0;
            if (argEnabled("-rbgpufbcursor") && getPlatform()) {
                PE_Video v {};
                getPlatform()->getConsoleInfo(&v);
                const UInt64 cur = rb_cursor_vram_off(
                    (UInt64)v.v_rowBytes * v.v_height);
                if (cur != 0 && cur + RB_CUR_RESV_BYTES > resv_end) {
                    resv_end = cur + RB_CUR_RESV_BYTES;
                }
            }
            const UInt64 before = offset;
            offset = rb_aty_offset_above(offset, resv_end);
            if (offset != before) {
                mb = (UInt32)(offset >> 20);
            }
            setProperty("RBFBAtyResvEnd", resv_end, 64);
            setProperty("RBFBAtyShifted", offset != before);

            setProperty("ATY,fb_offset", &offset, (unsigned int)sizeof(offset));
            setProperty("ATY,fb_size",   &size,   (unsigned int)sizeof(size));

            /* Rule 31: IOLog is not an instrument here - publish what we wrote
             * so `ioreg -rl -c RBAMDFramebuffer` can confirm it, and publish it
             * under our OWN names so the ATY keys stay exactly 8 raw bytes. */
            setProperty("RBFBAtyOffset", offset, 64);
            setProperty("RBFBAtySize", size, 64);
            setProperty("RBFBAtyOffsetMB", (UInt64)mb, 32);
            LOG("published ATY,fb_offset = 0x%llx (%u MB) and "
                "ATY,fb_size = %llu as 8-byte OSData",
                offset, mb, size);
        } else {
            LOG("-rbgpufbaty is not in boot-args; ATY,fb_offset and "
                "ATY,fb_size are NOT published, so initFramebufferResource "
                "will keep failing on pipe->0x340 == 0 (2w9)");
        }
    }
    LOG("started; %s", ownsPanel()
        ? "OWNS THE PANEL (displaced IONDRVFramebuffer): console yes, 1 connection"
        : "attached BESIDE the boot framebuffer: console no, 0 connections - "
          "this configuration measures start(), it does not drive the display");
    crumb(7);   /* start() returning true */
    return true;
}

/* -- gamma --------------------------------------------------------------- */

/* 2t3: we accept the table and program NOTHING, which is the honest behaviour
 * for this driver and needs saying plainly, because rule 20 exists to forbid
 * exactly the shape this has: a call that reports success without anything
 * being applied.
 *
 * Why accepting is still right: the panel is lit by firmware and this driver
 * deliberately writes nothing to the display engine (2sj/2sm), so the LUT in
 * DCN keeps whatever the firmware programmed - which is the state the desktop
 * already runs in today. Returning an error instead would leave IOGraphics
 * believing gamma is broken rather than simply fixed, and `IOBootFramebuffer`
 * - Apple's own software framebuffer - overrides this same 4-argument method.
 *
 * What makes the no-op auditable rather than a lie: every call is counted and
 * published, with its parameters, so `ioreg` says whether macOS ever actually
 * set a table and with what shape. If RBFBGammaCalls stays 0 then publishing
 * the three keys changed nothing downstream and this override is inert - which
 * is a result, not a silence (rule 14). */
IOReturn RBAMDFramebuffer::setGammaTable(UInt32 channelCount, UInt32 dataCount,
                                         UInt32 dataWidth, void *data)
{
    gammaCalls++;
    setProperty("RBFBGammaCalls", gammaCalls, 64);
    setProperty("RBFBGammaChannels", (UInt64)channelCount, 32);
    setProperty("RBFBGammaDataCount", (UInt64)dataCount, 32);
    setProperty("RBFBGammaDataWidth", (UInt64)dataWidth, 32);
    setProperty("RBFBGammaDataNull", data == nullptr);
    if (gammaCalls == 1) {
        LOG("setGammaTable #1: channels %u, entries %u, width %u, data %s - "
            "ACCEPTED AND NOT PROGRAMMED (firmware LUT retained; this driver "
            "writes nothing to the display engine)",
            channelCount, dataCount, dataWidth, data ? "present" : "NULL");
    }
    return kIOReturnSuccess;
}

IOReturn RBAMDFramebuffer::setGammaTable(UInt32 channelCount, UInt32 dataCount,
                                         UInt32 dataWidth, void *data,
                                         bool /*syncToVBL*/)
{
    /* Both arities are exported by IOGraphicsFamily
     * (__ZN13IOFramebuffer13setGammaTableEjjjPv and ...EjjjPvb) and which one
     * macOS calls here is NOT established, so both are overridden and the
     * five-argument form delegates. There is no hardware write to sync to. */
    return setGammaTable(channelCount, dataCount, dataWidth, data);
}

/* -- crash breadcrumbs --------------------------------------------------- */

/* 2t0: boot 171 panicked after the lock screen and wrote NO panic report, so
 * the furthest point reached was unrecoverable. Rule 10 states the general
 * case: a boot that dies leaves NVRAM only, and rule 31's registry properties
 * - the right instrument for a LIVE boot - are gone with the machine, which is
 * exactly the boot worth reading.
 *
 * One key, last-wins, which is correct HERE: what is wanted is the FURTHEST
 * stage reached, and crumbStage is monotonic so a later call cannot walk it
 * back. (Rule 14's "a last-wins key cannot express a per-entry fact" still
 * holds - that is why the per-slot VBL facts stay in the registry.)
 *
 * Bounded BY CONSTRUCTION, because every NVRAM write is a flash commit: stage
 * transitions only, plus four fixed VBL milestones at exact equality so each
 * fires once. NEVER per-fire - at the measured refresh that would be ~144
 * commits a second, and rule 16 says the instrument is the suspect. The first
 * milestone is 100, not 1, deliberately: ~0.7 s in, so no synchronous commit
 * lands inside display bring-up, where 2ft already found such commits suspect.
 * `-rbgpufbnocrumb` disables the mechanism outright.
 *
 * Read it after a crash with:  nvram rbgpu-fbcrumb */
/* 2wp: consume rbgpu-fb for the next boot, by OVERWRITE on the syncing path -
 * the same mechanism 2wj measured and for the same reason: removeProperty
 * reaches no sync, setProperty does. The arming check already treats a literal
 * "0" as not armed, for both OSData and OSString, so nothing else changes.
 *
 * This is deliberately NOT a rescue of the running boot. The panel is already
 * ours and cannot be handed back; what it buys is that the NEXT power cycle
 * comes up on IONDRVFramebuffer with a usable desktop instead of repeating
 * the frozen screen. Rule 37 asked what recovery looks like when a feature
 * half-works; this is that answer for the case where the accelerator is
 * missing underneath us. */
void RBAMDFramebuffer::disarmFB(void)
{
    if (selfDisarmed || !nvram) {
        return;
    }
    selfDisarmed = true;
    /* 2xw: this used to write `rbgpu-fb=0`, which is now the USER's durable
     * disarm - and a self-disarm that sets it would stay set until they
     * noticed and cleared it. So it sets the sentinel latch instead: the next
     * boot comes up stock, the plugin clears the latch, and the boot after
     * that is armed again. One bad boot costs one stock boot, and the key the
     * user owns is never written by us. */
    if (auto one = OSString::withCString("1")) {
        nvram->setProperty("rbgpu-safe", one);
        one->release();
    }
    if (auto sync = OSString::withCString("now")) {
        nvram->setProperty("IONVRAM-FORCESYNCNOW-PROPERTY", sync);
        sync->release();
    }
}

void RBAMDFramebuffer::crumb(uint32_t stage)
{
    if (!crumbOn || !nvram) {
        return;
    }
    if (stage > crumbStage) {
        crumbStage = stage;
    }
    char buf[256];
    /* 2t0 addendum: the nonce comes FIRST because it decides whether anything
     * after it is this boot's. rbgpu-fbcrumb persists in NVRAM, so without it
     * a boot that died before stage 1 leaves the PREVIOUS boot's crumb reading
     * exactly like this one's - rule 11, and rule 8's whole point. Compare b=
     * against `nvram rbgpu-boot` before believing a single other field. */
    /* 2wi: the HUBP fields ride along, because boot 195 proved the display
     * works and left NO capture - the box could not be driven well enough to
     * run plugin_check.sh, so every RBFBHubp* value was unmeasured. Rule 10:
     * a boot that cannot be captured leaves NVRAM only, so what must survive
     * has to be here. h= is the refusal code (0 = set up), w= the write
     * count, and k= 1 iff the pair read back exactly what we last wrote,
     * which is the whole content of "the store reached the chip". */
    /* 2wl: p= is the fullest 1000-fire (~7 s) window the boot ever saw and
     * n= the transactions whose flag word had bit 0x1 clear; K=/D= are the
     * retire kick and its delivery. Boot 197 ran for twenty minutes with the
     * retire build installed and left NOTHING readable, because the crumb was
     * written at four fixed fire counts and the last of them is 70 seconds in
     * - so this one is REWRITTEN every 10000 fires and s= carries which
     * sample it is. The last crumb in NVRAM is then the whole boot. */
    /* 2x1: E= and A= are the two numbers this experiment has owed for three
     * boots, and they were registry-only - which is unreadable in exactly the
     * boot that matters, because at the measured 0.09 fps there is no desktop
     * to run ioreg from (rule 10, and the reason 2wl made the crumb periodic).
     * E= is retireEnables, the force-enables WE performed; A= is the summed
     * fire count of every 'vbl ' slot we did NOT register, i.e. how often
     * Apple's own handler actually ran. Together with t= they decide it four
     * ways without a capture - see the handoff. */
    snprintf(buf, sizeof(buf),
             "b=%s s=%u f=%llu e=%u r=%u h=%u w=%llu k=%u t=%llu "
             "p=%llu n=%llu K=%llu D=%llu E=%llu A=%llu R=%llu G=%llu",
             crumbBoot, crumbStage, (unsigned long long)vblFires, vblEnables,
             vblRunning ? 1u : 0u,
             hubpReady ? 0u : (hubpArmed ? (hubpRefuse ? hubpRefuse : 0xffu) : 0xfeu),
             (unsigned long long)hubpWrites,
             (hubpWrites && hubpReadback == hubpLast) ? 1u : 0u,
             (unsigned long long)amtrSets,
             (unsigned long long)amtrPeak, (unsigned long long)amtrNoFlip,
             (unsigned long long)retireKicks,
             (unsigned long long)retireDelivered,
             (unsigned long long)retireEnables,
             (unsigned long long)foreignFires(),
             (unsigned long long)pollReads,
             (unsigned long long)pollChanges);
    if (auto str = OSString::withCString(buf)) {
        /* 2sr measured that setPropertyWithGUIDAndName is the ONLY path that
         * reaches IODTNVRAM::syncInternal, so a plain setProperty here DOES
         * sync - unlike removeProperty, which is exactly why rbgpu-fb keeps
         * surviving its own removal. */
        nvram->setProperty("rbgpu-fbcrumb", str);
        str->release();
    }
}

/* 3bnd-dz: the callouts take their object through a gate (RBCallGate.h), so the object can
 * be released after the gate's bounded wait: a late callout sees a null target. Only public
 * thread-call KPI is used (no cancel_wait). A call that is still running after the wait
 * is leaked, not freed: thread_call_free refuses it, and the leak is a few bytes. */
void RBAMDFramebuffer::vblFiredGate(thread_call_param_t p0, thread_call_param_t p1)
{
    auto *g = static_cast<RbCallGate *>(p0);
    auto *fb = static_cast<RBAMDFramebuffer *>(rbCallGateEnter(g));
    if (!fb) { return; }
    vblFired(fb, p1);
    rbCallGateLeave(g);
}

void RBAMDFramebuffer::vblKickedGate(thread_call_param_t p0, thread_call_param_t p1)
{
    auto *g = static_cast<RbCallGate *>(p0);
    auto *fb = static_cast<RBAMDFramebuffer *>(rbCallGateEnter(g));
    if (!fb) { return; }
    vblKicked(fb, p1);
    rbCallGateLeave(g);
}

static void rbCallRelease(thread_call_t *c)
{
    if (*c) { (void)rbCallGateFreeCall(*c); }   /* false: still running, leaked on purpose */
    *c = nullptr;
}

void RBAMDFramebuffer::stop(IOService *provider)
{
    vblRunning = false;             /* before the waits: vblFired re-arms only while set */
    rbCallGateDisarm(vblGate, vblCall);     /* no new callouts reach the object */
    rbCallGateDisarm(vblGate, vblKickCall);
    rbCallGateWait(vblGate);                /* bounded: callouts already inside */
    rbCallRelease(&vblCall);
    rbCallRelease(&vblKickCall);
    crumb(8);   /* stop() entered - a clean teardown, not a crash */
    crumbOn = false;            /* no writes once the object is going away */
    if (fbslPMUp) {             /* 3bnd-eb-2: no power changes past this point */
        PMstop();
        fbslPMUp = false;
    }
    OSSafeReleaseNULL(nvram);
    OSSafeReleaseNULL(aperture);
    curTeardown();                 /* 3bnd-gj: before the map it writes through goes */
    if (scaledActive) {
        (void)b3RestoreNative();
    }
    hubpTeardown();
    /* 2y6: both of these put OTG timing back and both need blSetup's BAR5
     * map, so they run BEFORE blTeardown() unmaps it. drrTeardown() cancels its
     * callout with a wait (3bnd-dz), so the revert it does cannot race drrRun.
     * 3bnd-dz: blParamsTeardown() was never called here, which left the child
     * RBAMDBacklightParams attached to this object after it went away. */
    modeTeardown();
    drrTeardown();
    blParamsTeardown();
    blTeardown();
    if (vblRetPeer) {               /* 3bnd-dz: the retained peer from vblRetSetup */
        vblRetArmed = 0;
        vblRetPeer->release();
        vblRetPeer = nullptr;
    }
    if (vblRetSym) {
        const_cast<OSSymbol *>(vblRetSym)->release();
        vblRetSym = nullptr;
    }
    IOFramebuffer::stop(provider);
}

/* -- memory ------------------------------------------------------------- */

IODeviceMemory *RBAMDFramebuffer::getApertureRange(IOPixelAperture aperture_)
{
    if (aperture_ != kIOFBSystemAperture || !aperture) {
        return nullptr;
    }
    aperture->retain();     /* IOFramebuffer consumes a reference */
    return aperture;
}

IODeviceMemory *RBAMDFramebuffer::getVRAMRange(void)
{
    /* The visible framebuffer, not the whole 256 MB BAR. 2pr measured that a
     * wider range buys nothing, and `-rbgpufbvramrange` is on the must-stay-out
     * list for costing a large kernel mapping for no effect. */
    if (!aperture) {
        return nullptr;
    }
    aperture->retain();
    return aperture;
}

/* -- modes -------------------------------------------------------------- */

const char *RBAMDFramebuffer::getPixelFormats(void)
{
    return IO32BitDirectPixels "\0\0";
}

/* 2y6: two modes when the table is armed, one otherwise. The "otherwise" is
 * the configuration every boot since 2sl has been read against, and a refusal
 * anywhere in modeSetup() lands here rather than advertising a mode we cannot
 * deliver. */
IOItemCount RBAMDFramebuffer::getDisplayModeCount(void)
{
    return (modeArmed ? (IOItemCount)modeCount : 1) +
           (IOItemCount)scaledCount;
}

IOReturn RBAMDFramebuffer::getDisplayModes(IODisplayModeID *allDisplayModes)
{
    if (!allDisplayModes) {
        return kIOReturnBadArgument;
    }
    const IOItemCount base = modeArmed ? (IOItemCount)modeCount : 1;
    for (IOItemCount i = 0; i < base; i++) {
        allDisplayModes[i] = kModeIDBase + (IODisplayModeID)i;
    }
    for (uint32_t i = 0; i < scaledCount && i < RB_B3_MAX_MODES; i++) {
        allDisplayModes[base + i] = (IODisplayModeID)rb_b3_mode_id(i);
    }
    return kIOReturnSuccess;
}

/* One place that decides whether an id is ours, so the five query methods
 * cannot disagree about it. */
bool RBAMDFramebuffer::modeKnown(IODisplayModeID id) const
{
    return modeIndexOf(id) >= 0 || scaledIndexOf(id) >= 0;
}

IOReturn RBAMDFramebuffer::getInformationForDisplayMode(IODisplayModeID displayMode,
                                                        IODisplayModeInformation *info)
{
    if (!modeKnown(displayMode) || !info) {
        return kIOReturnBadArgument;
    }
    const int sidx = scaledIndexOf(displayMode);
    if (sidx >= 0) {
        const struct rb_b3_slot *slot = &scaledSlots[sidx];
        bzero(info, sizeof(*info));
        info->nominalWidth = slot->scaled_w;
        info->nominalHeight = slot->scaled_h;
        info->refreshRate = rb_b3_refresh1616(slot->v2);
        info->maxDepthIndex = 0;
        if (panelWmm && panelHmm) {
            info->imageWidth = panelWmm;
            info->imageHeight = panelHmm;
        }
        info->flags = rb_b3_mode_flags(hidpiArmed ? 1 : 0,
                                       kDisplayModeValidForHiResFlag);
        return kIOReturnSuccess;
    }
    bzero(info, sizeof(*info));
    info->nominalWidth  = geoW;
    info->nominalHeight = geoH;
    /* The only field that differs between the two: same 1920x1080 active
     * raster, same depth, same everything else, because a longer V_TOTAL is a
     * longer vertical blank and nothing more (2y5). */
    info->refreshRate   = modeRate1616(displayMode);
    /* 2.0.1: EDID physical size, metadata only. Zero/zero keeps the old
     * fallback (CGDisplayScreenSize() reports ~42"); no raster changes. */
    if (panelWmm && panelHmm) {
        info->imageWidth = panelWmm;
        info->imageHeight = panelHmm;
    }
    info->maxDepthIndex = 0;
    info->flags         = kDisplayModeValidFlag | kDisplayModeSafeFlag;
    /* #9: with -rbgpufbhidpi, offer the mode for HiDPI derivation. The bit
     * adds no mode and no id - CoreDisplay reuses THIS displayMode and halves
     * the nominal size, so the backing store it then asks for is the raster
     * the display engine is already scanning and no scaling stage exists.
     * rb_hidpi.h holds the reasoning and why this is not the default. The
     * counters are two, not one: asks says the method ran at all, given says
     * the bit went out, and a boot where they differ is a boot where the arm
     * was read inconsistently (rule 14). */
    hidpiModeAsks++;
    info->flags = rb_hidpi_mode_flags(info->flags, hidpiArmed ? 1 : 0,
                                      kDisplayModeValidForHiResFlag);
    if (hidpiArmed) {
        hidpiFlagsGiven++;
    }
    /* 143.83 Hz stays the default and the safe mode. 60 Hz is offered, never
     * imposed: it is ours, it is three milestones younger, and a boot that
     * comes up in it would be a boot where nothing has been measured. */
    if (displayMode == kModeIDFast) {
        info->flags |= kDisplayModeDefaultFlag;
    }
    return kIOReturnSuccess;
}

/* B1: only the native raster captured in start() may be handed out. The
 * 60 Hz mode has a different V_TOTAL and would be a substituted value, so it
 * is refused with its own code. No register read or write happens here. */
IOReturn RBAMDFramebuffer::getTimingInfoForDisplayMode(
    IODisplayModeID displayMode, IOTimingInformation *info)
{
    const int sidx = scaledIndexOf(displayMode);
    if (sidx >= 0) {
        const int why = rb_timing_fill(1, 1, 1, scaledSlots[sidx].v2, info,
                                       info ? sizeof(*info) : (size_t)0,
                                       (uint32_t)displayMode);
        timingAsks++;
        timingWhy = (uint32_t)why;
        setProperty("RBFBTimingAsks", timingAsks, 64);
        setProperty("RBFBTimingWhy", (uint64_t)timingWhy, 32);
        if (why == RB_TIMING_OK) {
            timingValid++;
            setProperty("RBFBTimingValid", timingValid, 64);
            return kIOReturnSuccess;
        }
        setProperty("RBFBTimingValid", timingValid, 64);
        return (why == RB_TIMING_E_ARGS) ? kIOReturnBadArgument
                                         : kIOReturnUnsupported;
    }
    const int nativeMode = (displayMode == kModeIDFast) ? 1 : 0;
    const int why = rb_timing_fill(timingArmed ? 1 : 0, timingReady ? 1 : 0,
                                   nativeMode, timingV2, info,
                                   info ? sizeof(*info) : (size_t)0,
                                   (uint32_t)displayMode);
    timingAsks++;
    timingWhy = (uint32_t)why;
    setProperty("RBFBTimingAsks", timingAsks, 64);
    setProperty("RBFBTimingWhy", (uint64_t)timingWhy, 32);
    if (why == RB_TIMING_OK) {
        timingValid++;
        setProperty("RBFBTimingValid", timingValid, 64);
        return kIOReturnSuccess;
    }
    setProperty("RBFBTimingValid", timingValid, 64);
    return (why == RB_TIMING_E_ARGS) ? kIOReturnBadArgument
                                     : kIOReturnUnsupported;
}

/* B2: dry-run validation of an OS scaled detailed timing. Parses either the
 * direct V2 (0xa0) or IOFBDisplayModeDescription (0xcc), runs the pure B2
 * check, publishes counters and the requested fields, and ALWAYS returns
 * kIOReturnUnsupported so no programmable mode can be installed. Nothing
 * here writes a register or changes the mode list. */
IOReturn RBAMDFramebuffer::validateDetailedTiming(void *description,
                                                  IOByteCount descripSize)
{
    int installDecision = 0;
    const uint8_t *v2 = NULL;
    struct rb_b3_slot vslot;
    uint32_t b3PlanOk = 0;
    uint32_t b3SrcW = 0, b3SrcH = 0, b3DstW = 0, b3DstH = 0;

    bzero(&vslot, sizeof(vslot));
    validateCalls++;
    if (description) {
        v2 = rb_b2_description_v2(description, (size_t)descripSize);
    }
    validateLayout = v2 ? rb_b2_layout((size_t)descripSize) : RB_B2_LAYOUT_NONE;
    validateReqW = 0;
    validateReqH = 0;
    validateScaledW = 0;
    validateScaledH = 0;
    validateInsetH = 0;
    validateInsetV = 0;
    validateFlags = 0;
    if (v2) {
        validateReqW = rb_timing_get32(v2 + RB_V2_HACTIVE);
        validateReqH = rb_timing_get32(v2 + RB_V2_VACTIVE);
        validateScaledW = rb_timing_get32(v2 + RB_V2_HSCALED);
        validateScaledH = rb_timing_get32(v2 + RB_V2_VSCALED);
        validateInsetH = rb_timing_get32(v2 + RB_V2_HSCALED_INSET);
        validateInsetV = rb_timing_get32(v2 + RB_V2_VSCALED_INSET);
        validateFlags = rb_timing_get32(v2 + RB_V2_SCALER_FLAGS);
    }

    validateWhy = rb_b2_validate_policy(
        scaledTimingArmed ? 1 : 0, timingReady ? 1 : 0, timingV2,
        description, (size_t)descripSize, &installDecision);
    if (validateWhy == RB_B2_DRY_RUN && scaledWriteArmed) {
        const uint32_t b3why = v2
            ? rb_b3_slot_validate(timingV2, timingReady ? 1 : 0, 1, v2,
                                  &vslot)
            : RB_B3_E_SHAPE;
        if (b3why == RB_B3_OK) {
            b3PlanOk = 1;
            b3SrcW = vslot.scaled_w;
            b3SrcH = vslot.scaled_h;
            b3DstW = vslot.plan.dst_w;
            b3DstH = vslot.plan.dst_h;
            validateWhy = rb_b3_validate_gate(1, 1);
        } else if (b3why == RB_B3_E_PLAN) {
            validateWhy = RB_B3_VALIDATE_E_PLAN;
        } else {
            validateWhy = RB_B3_VALIDATE_E_SHAPE;
        }
        if (validateWhy == RB_B2_OK &&
            descripSize == (IOByteCount)RB_B2_DESC_FULL_SIZE &&
            description) {
            IOFBDisplayModeDescription *desc =
                (IOFBDisplayModeDescription *)description;
            IODisplayModeInformation *mi = &desc->info;
            bzero(mi, sizeof(*mi));
            mi->nominalWidth = vslot.scaled_w;
            mi->nominalHeight = vslot.scaled_h;
            mi->refreshRate = rb_b3_refresh1616(vslot.v2);
            mi->maxDepthIndex = 0;
            mi->flags = rb_b3_mode_flags(hidpiArmed ? 1 : 0,
                                         kDisplayModeValidForHiResFlag);
            if (panelWmm && panelHmm) {
                mi->imageWidth = panelWmm;
                mi->imageHeight = panelHmm;
            }
        }
        installDecision = (validateWhy == RB_B2_OK) ? 1 : 0;
    }
    if (validateWhy == RB_B2_DRY_RUN) {
        validateDryRuns++;
    } else if (validateWhy != RB_B2_OK) {
        validateRefused++;
    }

    setProperty("RBFBValidateArmed", scaledTimingArmed);
    setProperty("RBFBValidatePlanOk", (uint64_t)b3PlanOk, 32);
    setProperty("RBFBValidatePlanSrcW", (uint64_t)b3SrcW, 32);
    setProperty("RBFBValidatePlanSrcH", (uint64_t)b3SrcH, 32);
    setProperty("RBFBValidatePlanDstW", (uint64_t)b3DstW, 32);
    setProperty("RBFBValidatePlanDstH", (uint64_t)b3DstH, 32);
    setProperty("RBFBValidateCalls", validateCalls, 64);
    setProperty("RBFBValidateRefused", validateRefused, 64);
    setProperty("RBFBValidateDryRuns", validateDryRuns, 64);
    setProperty("RBFBValidateWhy", (uint64_t)validateWhy, 32);
    setProperty("RBFBValidateLayout", (uint64_t)validateLayout, 32);
    setProperty("RBFBValidateReqW", (uint64_t)validateReqW, 32);
    setProperty("RBFBValidateReqH", (uint64_t)validateReqH, 32);
    setProperty("RBFBValidateScaledW", (uint64_t)validateScaledW, 32);
    setProperty("RBFBValidateScaledH", (uint64_t)validateScaledH, 32);
    setProperty("RBFBValidateInsetH", (uint64_t)validateInsetH, 32);
    setProperty("RBFBValidateInsetV", (uint64_t)validateInsetV, 32);
    setProperty("RBFBValidateFlags", (uint64_t)validateFlags, 32);
    setProperty("RBFBValidateInstall", (uint64_t)(installDecision ? 1 : 0), 32);
    return (validateWhy == RB_B2_OK) ? kIOReturnSuccess
                                     : kIOReturnUnsupported;
}

UInt64 RBAMDFramebuffer::getPixelFormatsForDisplayMode(IODisplayModeID, IOIndex)
{
    /* Documented as returning 0 by every modern IOFramebuffer subclass; the
     * real answer comes from getPixelInformation. */
    return 0;
}

IOReturn RBAMDFramebuffer::getPixelInformation(IODisplayModeID displayMode, IOIndex depth,
                                               IOPixelAperture aperture_,
                                               IOPixelInformation *info)
{
    if (!modeKnown(displayMode) || depth != 0 || aperture_ != kIOFBSystemAperture || !info) {
        return kIOReturnBadArgument;
    }
    const int sidx = scaledIndexOf(displayMode);
    bzero(info, sizeof(*info));
    if (sidx >= 0) {
        info->bytesPerRow =
            rb_dscl_aligned_bytes_per_row(scaledSlots[sidx].scaled_w);
        info->activeWidth = scaledSlots[sidx].scaled_w;
        info->activeHeight = scaledSlots[sidx].scaled_h;
    } else {
        info->bytesPerRow  = geoRow;
        info->activeWidth  = geoW;
        info->activeHeight = geoH;
    }
    info->bitsPerPixel     = 32;
    info->pixelType        = kIORGBDirectPixels;
    info->componentCount   = 3;
    info->bitsPerComponent = 8;
    info->componentMasks[0] = 0x00ff0000;
    info->componentMasks[1] = 0x0000ff00;
    info->componentMasks[2] = 0x000000ff;
    strlcpy(info->pixelFormat, IO32BitDirectPixels, sizeof(info->pixelFormat));
    return kIOReturnSuccess;
}

IOReturn RBAMDFramebuffer::getCurrentDisplayMode(IODisplayModeID *displayMode, IOIndex *depth)
{
    if (displayMode) {
        *displayMode = scaledActive
            ? (IODisplayModeID)rb_b3_mode_id(scaledActiveSlot)
            : (modeArmed ? modeCur : kModeIDFast);
    }
    if (depth) {
        *depth = 0;
    }
    return kIOReturnSuccess;
}

IOReturn RBAMDFramebuffer::setDisplayMode(IODisplayModeID displayMode, IOIndex depth)
{
    const int sidx = scaledIndexOf(displayMode);
    modeReqCalls++;
    modeLastRet = (uint32_t)kIOReturnUnsupported;
    b3SwitchBegin((uint32_t)displayMode);
    if (depth != 0 || (!modeKnown(displayMode))) {
        LOG("setDisplayMode(%d, %d) refused; depth 0 and modes %d..%d",
            displayMode, (int)depth, kModeIDBase,
            kModeIDBase + (modeArmed ? (int)modeCount : 1) - 1);
        b3SwitchEnd((uint32_t)kIOReturnUnsupported);
        return kIOReturnUnsupported;
    }

    modeLastAsked = (uint32_t)displayMode;
    if (sidx >= 0) {
        if (!scaledWriteArmed) {
            scaledWhy = RB_B3_E_NOT_ARMED;
            b3Publish();
            b3SwitchEnd((uint32_t)kIOReturnUnsupported);
            return kIOReturnUnsupported;
        }
        if (scaledActive && scaledActiveSlot == (uint32_t)sidx) {
            modeApplies++;
            modeLastRet = (uint32_t)kIOReturnSuccess;
            b3SwitchEnd((uint32_t)kIOReturnSuccess);
            return kIOReturnSuccess;
        }
        if (b3DeferArmed) {
            if (!b3DeferPrepareSlot((unsigned)sidx)) {
                LOG("setDisplayMode(%d) deferred prepare refused why %u",
                    (int)displayMode, (unsigned)scaledWhy);
                b3SwitchEnd((uint32_t)kIOReturnUnsupported);
                return kIOReturnUnsupported;
            }
            modeSwitches++;
            modeLastRet = (uint32_t)kIOReturnSuccess;
            b3SwitchEnd((uint32_t)kIOReturnSuccess);
            return kIOReturnSuccess;
        }
        if (scaledActive && !b3RestoreNative()) {
            b3SwitchEnd((uint32_t)kIOReturnUnsupported);
            return kIOReturnUnsupported;
        }
        if (!b3ApplySlot((unsigned)sidx)) {
            LOG("setDisplayMode(%d) scaled apply refused why %u",
                (int)displayMode, (unsigned)scaledWhy);
            b3SwitchEnd((uint32_t)kIOReturnUnsupported);
            return kIOReturnUnsupported;
        }
        modeSwitches++;
        modeLastRet = (uint32_t)kIOReturnSuccess;
        b3SwitchEnd((uint32_t)kIOReturnSuccess);
        return kIOReturnSuccess;
    }

    if (b3DeferArmed) {
        if (scaledActive) {
            (void)rb_b3_defer_begin_restore(&b3Defer);
            modeSwitches++;
            modeLastRet = (uint32_t)kIOReturnSuccess;
            b3SwitchEnd((uint32_t)kIOReturnSuccess);
            return kIOReturnSuccess;
        }
        rb_b3_defer_cancel(&b3Defer);
    }
    if (scaledActive && !b3RestoreNative()) {
        b3SwitchEnd((uint32_t)kIOReturnUnsupported);
        return kIOReturnUnsupported;
    }

    /* Unarmed: accept the one mode the firmware already set and write NOTHING
     * to the display engine. This is the pre-2y6 behaviour verbatim. */
    if (!modeArmed) {
        modeLastRet = (uint32_t)kIOReturnSuccess;
        b3SwitchEnd((uint32_t)kIOReturnSuccess);
        return kIOReturnSuccess;
    }

    if (displayMode == modeCur) {
        /* Not a no-op worth skipping silently: the compositor asks for the
         * current mode on wake and on every display reconfigure, and counting
         * it separately from a real switch is what keeps modeSwitches
         * meaningful (rule 33 - an index is not a count). */
        modeApplies++;
        modeLastRet = (uint32_t)kIOReturnSuccess;
        b3SwitchEnd((uint32_t)kIOReturnSuccess);
        return kIOReturnSuccess;
    }

    if (!modeApply(displayMode)) {
        LOG("setDisplayMode(%d) failed, refuse %u; staying at %d",
            displayMode, modeRefuse, modeCur);
        modeLastRet = (uint32_t)kIOReturnUnsupported;
        b3SwitchEnd((uint32_t)kIOReturnUnsupported);
        return kIOReturnUnsupported;
    }
    modeLastRet = (uint32_t)kIOReturnSuccess;
    b3SwitchEnd((uint32_t)kIOReturnSuccess);
    return kIOReturnSuccess;
}

IOReturn RBAMDFramebuffer::getStartupDisplayMode(IODisplayModeID *displayMode, IOIndex *depth)
{
    /* The mode the machine BOOTS in, which is the firmware's 143.83 Hz and not
     * whatever is current - those are different questions and forwarding to
     * getCurrentDisplayMode answered the wrong one as soon as a second mode
     * existed. */
    return getStartupDisplayMode_fast(displayMode, depth);
}

IOReturn RBAMDFramebuffer::getStartupDisplayMode_fast(IODisplayModeID *displayMode,
                                                      IOIndex *depth)
{
    if (displayMode) { *displayMode = kModeIDFast; }
    if (depth)       { *depth = 0; }
    return kIOReturnSuccess;
}

IOReturn RBAMDFramebuffer::setStartupDisplayMode(IODisplayModeID displayMode, IOIndex depth)
{
    /* Accepted and NOT persisted. There is nowhere to persist it to - the
     * firmware lights the panel before this kext exists - and a startup mode
     * that silently did not take would be worse than one that was never
     * offered. The boot always comes up at 143.83 Hz; the compositor can
     * switch once the desktop is up. */
    if (depth != 0 || !modeKnown(displayMode)) {
        return kIOReturnUnsupported;
    }
    return kIOReturnSuccess;
}

/* -- controller and connection ------------------------------------------ */

IOReturn RBAMDFramebuffer::enableController(void)
{
    /* Nothing to enable: OTG0 is already running (OTG0_CONTROL 0x00011201,
     * DMCUB 4.0.15.47, measured) and we never program it. */
    return kIOReturnSuccess;
}

bool RBAMDFramebuffer::isConsoleDevice(void)
{
    /* True only when we displaced the boot framebuffer; then we own the GOP
     * framebuffer the kernel console is already drawing into. Attached beside
     * it, IONDRVFramebuffer is the console and saying otherwise could take the
     * screen. */
    return ownsPanel();
}

IOItemCount RBAMDFramebuffer::getConnectionCount(void)
{
    /* One connection - the internal panel - but only when we are the driver
     * for it. Beside the real framebuffer we report none, so no second display
     * is created for a panel we are not driving. */
    return ownsPanel() ? 1 : 0;
}

IOReturn RBAMDFramebuffer::getAttributeForConnection(IOIndex connectIndex,
                                                     IOSelect attribute,
                                                     uintptr_t *value)
{
    if (connectIndex != 0) {
        return kIOReturnBadArgument;
    }
    switch (attribute) {
    case kConnectionEnable:
    case kConnectionCheckEnable:
        if (value) {
            *value = 1;             /* the panel is lit */
        }
        return kIOReturnSuccess;
    case kConnectionFlags:
        /* 2xy: kIOConnectionBuiltIn is the first of the two things
         * IOBacklightDisplay::probe requires before AppleBacklightDisplay can
         * match this connection and System Settings can draw a brightness
         * slider. The reasoning, and why it is armed separately from the
         * backlight WRITE, is on getAppleSense in
         * RBAMDFramebufferBacklight.cpp. Counted, not just answered: a probe
         * that never asked and a probe that asked and rejected us are
         * otherwise indistinguishable (rule 14). */
        if (value) {
            *value = blBuiltIn ? (uintptr_t)kIOConnectionBuiltIn : 0;
        }
        if (blBuiltIn) {
            blFlagsGets++;
        }
        return kIOReturnSuccess;
    case kConnectionSupportsAppleSense:
        /* 2xy: this says whether getAppleSense is worth calling, and with the
         * match armed it is - we answer it for connection 0. With the match
         * disarmed we decline, which is 2xs' behaviour unchanged. */
        if (blBuiltIn) {
            if (value) {
                *value = 1;
            }
            return kIOReturnSuccess;
        }
        return kIOReturnUnsupported;
    case kConnectionSupportsHLDDCSense:
        /* #13 (3iss-d): advertise high-level DDC (hasDDCConnect / getDDCBlock)
         * only when a validated EDID was cached at start() from property
         * injection or the internal panel's AUX0 I2C path. When no valid EDID
         * is available (including when -rbgpufbedid is off), decline so the
         * existing fallback behaviour stands unchanged. */
        if (ddcReady && ddcBlockCount > 0) {
            return kIOReturnSuccess;
        }
        return kIOReturnUnsupported;

    /* 2xs: the backlight parameter. IOFramebufferParameterHandler::
     * displayModeChange (IOGraphicsFamily 0x14fc8ece) asks 'pcnt' for a
     * count, allocates count * 8 bytes, asks 'parm' to fill it with 8-byte
     * entries whose low dword is a FourCC, and then asks us for each FourCC
     * with a three-word buffer { value, min, max }. All three steps are
     * answered here; the base already answers the first two for its own four
     * parameters ('rgsc', 'ggsc', 'bgsc', 'vblm' - visible in our live
     * AppleDisplay's IODisplayParameters), so we APPEND rather than replace. */
    case kConnectionDisplayParameterCount: {
        const IOReturn r =
            IOFramebuffer::getAttributeForConnection(connectIndex, attribute, value);
        if (r == kIOReturnSuccess && value && blReady) {
            *value += 1;
        }
        return r;
    }
    case kConnectionDisplayParameters: {
        if (!value) {
            return IOFramebuffer::getAttributeForConnection(connectIndex,
                                                            attribute, value);
        }
        /* Ask the base how many entries IT will write, so our one goes after
         * the last of them. The caller sized the buffer from the count we
         * returned above, which is this number plus one, so index [n] is in
         * bounds exactly when the base agrees with itself between the two
         * calls - and if it does not, we append nothing rather than writing
         * past the end. */
        uintptr_t n = 0;
        const IOReturn rc =
            IOFramebuffer::getAttributeForConnection(connectIndex,
                                                     kConnectionDisplayParameterCount,
                                                     &n);
        const IOReturn r =
            IOFramebuffer::getAttributeForConnection(connectIndex, attribute, value);
        if (r == kIOReturnSuccess && rc == kIOReturnSuccess && blReady &&
            n > 0 && n < RB_BL_PARM_MAX) {
            value[n] = RB_BL_ATTR_BRIGHTNESS;
            blParmAdds++;
        }
        return r;
    }
    case RB_BL_ATTR_BRIGHTNESS:
        /* { value, min, max }, the layout displayModeChange reads at
         * 0x14fc92fa: -0xb8 is a lower bound it raises the value to and
         * -0xb0 an upper bound it lowers it to. 3bnd-ei: the published min is
         * RB_BL_PUBLISH_MIN (0), the same as the "brightness" parameters. A set
         * below the floor is lifted to the floor by blSetLevel, so the panel
         * still never goes dark (rule 12). */
        if (!blReady) {
            return kIOReturnUnsupported;
        }
        if (value) {
            value[0] = blCurrentLevel();
            value[1] = RB_BL_PUBLISH_MIN;
            value[2] = RB_BL_LEVEL_FULL;
        }
        return kIOReturnSuccess;

    default:
        return IOFramebuffer::getAttributeForConnection(connectIndex, attribute, value);
    }
}

IOReturn RBAMDFramebuffer::setAttributeForConnection(IOIndex connectIndex,
                                                     IOSelect attribute,
                                                     uintptr_t value)
{
    if (connectIndex != 0) {
        return kIOReturnBadArgument;
    }
    switch (attribute) {
    case kConnectionPower:
        /* 3bnd-eb: display power for the panel. Before this it was only
         * acknowledged, so a display sleep never reached the backlight. The
         * acknowledgement is still returned as before. */
        fbslConnCalls++;
        fbslEvent(rb_fbsleep_decode_conn((uint64_t)value),
                  (uint32_t)kConnectionPower, (uint64_t)value);
        return kIOReturnSuccess;
    case kConnectionProbe:
        /* Acknowledged; the firmware's modeset is the only one there is. */
        return kIOReturnSuccess;
    /* 2xs: the brightness write. 'brig' is not a constant anybody chose -
     * IOFramebufferParameterHandler::doIntegerSet byte-swaps the first four
     * characters of the parameter NAME into the attribute it sends, and
     * kIODisplayBrightnessKey is the string "brightness". */
    case RB_BL_ATTR_BRIGHTNESS:
        if (!blReady) {
            return kIOReturnUnsupported;
        }
        /* 3bnd-eb: while the display sleeps, the request is kept, not written.
         * The level is clamped and converted exactly as blSetLevel would, and
         * it is what the panel restores to on wake. A period we cannot trust
         * is refused, the same as blSetLevel's gate. */
        if (fbslArmed && fbsl.dark) {
            const uint32_t period = blLivePeriod();
            if (rb_bl_dead(period)) {
                blDeadReads++;
                return kIOReturnNotReady;
            }
            fbslSavedCount = rb_fbsleep_count_for_level((uint32_t)value, blFloor, period);
            fbslWhileDark++;
            return kIOReturnSuccess;
        }
        if (!blSetLevel((uint32_t)value)) {
            return kIOReturnNotReady;
        }
        /* 3bnd-ek: the 'brig' path does not go through doIntegerSet, so the
         * "brightness", "linear-brightness" and "usable-linear-brightness"
         * values are re-published here to carry the level just applied. Not
         * called from blSetLevel itself: publishing allocates. */
        if (blParams) {
            (void)blParams->refresh();
        }
        return kIOReturnSuccess;
    default:
        return IOFramebuffer::setAttributeForConnection(connectIndex, attribute, value);
    }
}

/* 2wc: 'amtr' - the attribute Apple's accelerator uses to ask a framebuffer
 * whether it can take display-pipe transactions, and then to hand one over.
 * Read end to end, no boot:
 *
 *   IOAccelDisplayPipeTransaction2::set_transaction_args (0x14e5ea68) ends in
 *       r = pipe->vt[0x8a0](txn)           call 0x8a0 -> dump 0x8b0 (rule 7)
 *                                          = IOAccelDisplayPipe::validateTransaction
 *       if (r) { log "%s returning error 0x%x for transaction(%d)"; return r; }
 *   and that is the ONLY site in the function that can return an arbitrary
 *   code - the other two returns are the literals 0xe00002c2 and 0xe00002bd.
 *   The base validateTransaction is `xorl %eax,%eax; ret`; ours is
 *   AMDRadeonX6000_AMDAccelDisplayPipe::validateTransaction (0xbe49a9e), a
 *   kdebug-signposted wrapper (0x85ad2009/0x85ad200a) around
 *       AMDRadeonX6000_AMDAccelDisplayPipe::executeTransaction(txn, false)
 *   (0xbe49b54), whose FIRST test is
 *       ok = pipe->0x330 /-* the AMDDCNDisplay *-/ ->vt[0x190](getFramebufferIndex())
 *       if (!txn || !ok) return 0xe00002c2 + 5*(txn != NULL)
 *   and `0xe00002c2 + 5` is 0xe00002c7 = kIOReturnUnsupported. The assembler
 *   writes it as `leal (%rax,%rax,4), %r12d; addl $0xe00002c2, %r12d`, so a
 *   grep for the constant finds the five literal sites and MISSES this one -
 *   rule 26, and it is the sixth.
 *
 * Slot 0x190 (dump 0x1a0 in both __ZTV27AMDRadeonX6000_AMDHWDisplay and
 * __ZTV28AMDRadeonX6000_AMDDCNDisplay; 0x258 = isDisplayControlEnabled is the
 * control that fixes the table's alignment) is an unnamed accessor at
 * 0xbec02ce:  return ((uint8_t *)this->0x40)[idx * 0xd0 + 1] & 1;
 * i.e. bit 8 of the per-display dword at the head of a 0xd0-stride array that
 * AMDHWDisplay::init IOMallocs as `count * 0xd0`. Its SOLE writer is
 * AMDRadeonX6000_AMDHWDisplay::getDisplayInfo (0xbe8700e), the same function
 * 2w9 traced for ATY,fb_offset, forty bytes further on:
 *
 *   0xbe87165  r = fb->vt[0xa30]('amtr', &out)     call 0xa30 -> dump 0xa40
 *                                                 = IOFramebuffer::getAttribute
 *   0xbe8717e  if (r == 0 || r == kIOReturnNotReady) dstate |=  0x100
 *   0xbe8718b  else                                  dstate &= ~0x100
 *
 * ('wsaa' = 0x77736161 is the control: the line above does the same thing for
 * kIOWindowServerActiveAttribute and bit 0x80.) So the bit is ours, and ours
 * alone, and IOFramebuffer's base getAttribute answers an unknown selector
 * with kIOReturnUnsupported - which is exactly 122 refused transactions.
 *
 * Why this and not the gamma ceiling: with dirtyBits 0x3c1 and options 0x801
 * (boot 191's measured inputs) the other five kIOReturnUnsupported sites are
 * each gated on a dirty bit. Three are clear (0x4, 0x20, 0x400), one needs
 * dirtyBits == 0x100 exactly, and the live one - bit 0x80 - returns it only
 * when `getPipePostGammaTable()->getTableCount() > 0x100`. Boot 190's capture
 * counts the LLUT CoreDisplay actually submits: 71 dumps of 256 entries and 2
 * of 1024. A ceiling that 2 submissions in 73 cross cannot produce 122
 * failures out of 122; an unconditional first-line gate can, and does.
 *
 * What AMDFramebuffer does with the two selectors, so the shape of the answer
 * is copied rather than guessed:
 *
 *   getAttribute('amtr', out)            0x2a6faa
 *       if (!(ctrl->0x31332 >> 9 & 1)) return kIOReturnUnsupported;
 *       if (getOutstandingDisplayPipeTransactions()) return kIOReturnNotReady;
 *       return kIOReturnSuccess;         // *out is never written
 *   setAttribute('amtr', value)          0x2a65a4
 *       if (!value) return kIOReturnBadArgument;
 *       if (!tryAcquireIOPGuard()) return kIOReturnNotReady;
 *       r = handleDisplayPipeTransaction((_AMD_PIPE_TRANSACTION *)value);
 *       releaseIOPGuardNotify();
 *       return r;
 *
 * The `value` is `&pipe->0x410`, the transaction struct executeTransaction has
 * just finished filling: the flag word at +0x00 (it ORs 0x1, 0x2, 0x4, 0x8,
 * 0x10, 0x20, 0x40, 0x100 and 0x201 into it), the plane resource at +0x10, the
 * destination rect at +0x18/+0x20, the colour matrix at +0x30, the gamma
 * tables from +0x220 on. We do not program DCN yet, so this answers success
 * and SNAPSHOTS the first struct we are given - that snapshot is the whole
 * point of the boot, because it is the first time this project has seen a
 * cooked transaction, and the surface address in it is what the scanout
 * eventually has to be pointed at.
 *
 * Nothing in either handler allocates. They run on the accelerator's thread
 * with its locks held; the VBL thread_call publishes the counters (rule 31).
 */
static const IOSelect kRBAttrAMDTransaction = 0x616d7472; /* 'amtr' */

IOReturn RBAMDFramebuffer::getAttribute(IOSelect attribute, uintptr_t *value)
{
    switch (attribute) {
    case kIOHardwareCursorAttribute:
        /* 3bnd-gj: offered only with -rbgpufbcursor. Otherwise IOFramebuffer
         * composites the cursor into the framebuffer itself. */
        if (value) {
            *value = curOffered ? 1u : 0u;   /* kIOFBHWCursorSupported */
        }
        return kIOReturnSuccess;
    case kRBAttrAMDTransaction: {
        /* Braced: 2A0 declares a local here, and a declaration with an
         * initialiser in an unbraced case is a jump across an initialisation
         * once another label follows it. */
        if (!amtrArmed) {
            break;
        }
        amtrGets++;
        /* 2A0: time the GET. This measures only our own decision, NOT the
         * wait it causes: hubpHoldNotReady() reads two words of MMIO and
         * returns, and what blocks is Apple's isTransactionComplete calling
         * back (2x6). So the hold's cost lands in `gap` and therefore in
         * RBFBFtUpstreamNs even though it is ours - read RBFBAmtrHeld against
         * RBFBAmtrGets to attribute that share, because a budget that labelled
         * it upstream without saying so would be exactly the kind of
         * confidently mislabelled number rule 17 is about. */
        const uint64_t ftG0 = ftOn ? mach_absolute_time() : 0;
        /* 2xn: answer the way Apple's AMDFramebuffer does. The decision is
         * rb_hubp_hold_notready() in src/common/rb_hubp.h, which the hosttest
         * runs first and which is BOUNDED by hubpFlipDeadline - answering
         * NotReady makes Apple's isTransactionComplete WAIT (2x6), so an
         * unbounded hold would wedge the display. Reads two words of MMIO and
         * nothing else: no allocation, no log, no block (rule 31). */
        {
            /* 2A9: read the bit when EITHER the hold needs it or the
             * budget is on, so a hold-off boot still measures the pending
             * run. One MMIO read per GET either way - the same cost the
             * hold-on path has always paid. */
            const bool pending = (amtrNotReady || ftOn) ? hubpFlipPending()
                                                        : false;
            const bool hold = hubpHoldNotReady(pending);
            if (ftOn) {
                const uint64_t ftG1 = mach_absolute_time();
                ftFile(&ftGet, ftG0, ftG1, true);
                /* 2A1: the gap SINCE THE LAST GET, filed into whichever
                 * accumulator the LAST GET's answer selects - so the bucket is
                 * chosen by what we told Apple, and the quantity measured is
                 * how long Apple then took to ask again. Bounded, because an
                 * idle desktop stops asking entirely and one idle second in
                 * either bucket would read as the retry cost. */
                if (ftPrevGetExit != 0) {
                    ftFile(ftPrevGetHeld ? &ftRetry : &ftPoll,
                           ftPrevGetExit, ftG0, true);
                }
                ftPrevGetExit = ftG1;
                ftPrevGetHeld = hold;

                /* 2A7: bracket one flip's worth of holding. The run opens on
                 * the first held GET and closes on the first GET after it
                 * that answers ready, which is the one that saw the flip
                 * latched - so ftLatchWait is everything this flip cost
                 * Apple, and ftHoldRunAsks is how many round trips it took.
                 * A run that never closes (a mode set, the pipe going away)
                 * simply files nothing, which is the right answer: rule 14
                 * wants the absence visible, and it is - as an ftLatchWait.n
                 * lower than ftWork.n. */
                if (hold) {
                    if (ftHoldStart == 0) { ftHoldStart = ftG0; }
                    ftHoldAsks++;
                } else if (ftHoldStart != 0) {
                    ftFile(&ftLatchWait, ftHoldStart, ftG1, true);
                    /* The ask count rides in an rb_ft_acc so it gets the same
                     * mean/max/n treatment as everything else; the unit is a
                     * count, not ns, and nothing divides it by a clock. */
                    rb_ft_add(&ftHoldRunAsks, ftHoldAsks, 0);
                    ftHoldStart = 0;
                    ftHoldAsks = 0;
                }

                /* 2A9: the same bracket keyed on the PENDING BIT instead of
                 * on our answer, so it is filed in both regimes. With the
                 * hold on this should reproduce ftLatchWait; with it off it
                 * is the only measurement of the exposure window there is.
                 * The histogram goes beside the mean because the mean cannot
                 * tell "every flip needs a whole vblank" from "most are
                 * nearly done and a tail is exposed" - and only the second
                 * has a middle setting in it (rb_frametime.h). */
                if (pending) {
                    if (ftPendStart == 0) { ftPendStart = ftG0; }
                    ftPendAsks++;
                } else if (ftPendStart != 0) {
                    ftFileHist(&ftPendWait, &ftPendHist, ftPendStart, ftG1);
                    rb_ft_add(&ftPendRunAsks, ftPendAsks, 0);
                    ftPendStart = 0;
                    ftPendAsks = 0;
                }
            }
            if (hold) {
                return kIOReturnNotReady;
            }
        }
        /* AMDFramebuffer never writes *out on this selector, and the one
         * consumer (getDisplayInfo) presets its local and ignores it. */
        return kIOReturnSuccess;
    }
    default:
        break;
    }
    return IOFramebuffer::getAttribute(attribute, value);
}

IOReturn RBAMDFramebuffer::setAttribute(IOSelect attribute, uintptr_t value)
{
    /* 3bnd-eb: the base class's power state change arrives here as
     * kIOPowerAttribute (IOFramebuffer.h:737: "the subclass should carry out
     * the power management state change with this attribute"). The panel's
     * part is done first, then the superclass as always, so the base's own
     * power bookkeeping still runs for every value. */
    /* 3bnd-eb-2: 'pwrs' (kIOPowerStateAttribute) is what IOGraphics actually
     * sends once the framebuffer is a registered power driver (checkPowerWork,
     * rb_fbsleep.h). 'powr' is kept as the older, documented path. */
    if (attribute == kIOPowerAttribute || attribute == kIOPowerStateAttribute) {
        if (attribute == kIOPowerStateAttribute) {
            fbslPwrsCalls++;
        } else {
            fbslPowCalls++;
        }
        fbslEvent(rb_fbsleep_decode_power((uint64_t)value),
                  (uint32_t)attribute, (uint64_t)value);
        return IOFramebuffer::setAttribute(attribute, value);
    }
    if (attribute == kRBAttrAMDTransaction && amtrArmed) {
        amtrSets++;
        /* 2A0: the transaction clock. t0 is taken before anything that can
         * return early, and the gap is filed from the PREVIOUS transaction's
         * exit, so mean(gap) + mean(work) reconstructs the interval between
         * transactions - the quantity whose reciprocal is the ~73 sets/s this
         * project has been unable to move seven times.
         *
         * The null transaction below returns without filing either piece. It
         * is not a frame, and including it would put a near-zero interval
         * into a mean of ~13.7 ms ones. */
        const uint64_t ftT0 = ftOn ? mach_absolute_time() : 0;
        if (value == 0) {
            /* AMDFramebuffer's own answer to a null transaction. */
            return kIOReturnBadArgument;
        }
        /* 2wl: the rate instrument, before anything that can return early.
         * One increment and one bit test - rule 31 still holds. */
        if (value >= 0xffffff8000000000ULL) {
            amtrBucket++;
            if ((((const uint64_t *)value)[0] & 0x1) == 0) {
                amtrNoFlip++;
            }
        }
        if (!amtrSnapped) {
            /* Rule 19: the right floor for a kalloc'd object is the KERNEL
             * base, not the kext one, and a refusal publishes what it refused.
             * This pointer is &pipe->0x410 inside an IOAccelDisplayPipe, whose
             * own fields run past 0x3b68, so 0x80 bytes from it are inside the
             * object by a wide margin. */
            if (value >= 0xffffff8000000000ULL) {
                memcpy(amtrSnap, (const void *)value, sizeof(amtrSnap));
                amtrPtr = (uint64_t)value;
                amtrSnapped = true;
            } else {
                amtrRefused = (uint64_t)value;
            }
        }
        /* 2wf: follow txn->0x10 to the _AMD_PIPE_FLIP and take the whole
         * 0x220 bytes. Separate flag from amtrSnapped so the two failures are
         * distinguishable: a header we could read with a plane state we could
         * not is a different fact from never being called. The flag word's bit
         * 0x1 is what makes txn->0x10 valid, and boot 193 measured it SET
         * (0x75), so a null here would itself be a result. */
        if (!amtrFlipSnapped && value >= 0xffffff8000000000ULL) {
            uint64_t ps = ((const uint64_t *)value)[2];   /* txn->0x10 */
            if (ps >= 0xffffff8000000000ULL) {
                memcpy(amtrFlipSnap, (const void *)ps, sizeof(amtrFlipSnap));
                amtrFlipPtr = ps;
                amtrFlipSnapped = true;
            } else {
                amtrFlipRefused = ps;
            }
        }
        /* read-only flip pitch probe: flip+0x14 is the resource pitch in
         * pixels. Expected width is the active scanout, or the aligned
         * stride of the scaled slot backing width while a B3 mode is
         * active (WindowServer is told the same aligned bytesPerRow). */
        if (amtrFlipSnapped) {
            const volatile uint32_t *fp =
                (const volatile uint32_t *)(uintptr_t)amtrFlipPtr;
            const uint32_t pitch = fp[5];   /* +0x14 */
            const uint32_t exp =
                (scaledActive && scaledActiveSlot < RB_B3_MAX_MODES)
                    ? scaledSlots[scaledActiveSlot].scaled_w
                    : (uint32_t)geoW;
            amtrFlipPitch = pitch;
            amtrFlipPitchExp = exp;
            amtrFlipPitchSets++;
            if (pitch != exp) {
                amtrFlipPitchBad++;
            }
        }
        /* 2wh: and the write. The address is _AMD_PIPE_FLIP +0x08/+0x0c, a
         * low/high pair in exactly the layout HUBP's register pair wants
         * (2wg). Taken fresh from EVERY transaction, not from the snapshot:
         * the snapshot is the first one only, and a swap chain moves the
         * surface each flip. hubpProgram() is a no-op unless armed and set
         * up, and it refuses anything outside the measured carve-out. */
        /* 2wi: transaction retirement. Boot 195 showed the display working at
         * the TRANSACTION rate - 1 frame per ~10.8 s, which boots 193/194 had
         * already measured as 0.093 sets/s before this code existed. The
         * prime suspect is that Apple's accelerator never learns a vblank
         * happened: it registers a 'vbl ' handler, disables its own slot
         * immediately, and 192/193/194 all read RBFBVBL1Fires 0 WITH
         * transactions in flight. 2s5 measured what should re-arm it
         * (transaction_queue_gated -> enableTransactionInterrupt ->
         * enableVBLInterrupt), and it is evidently not running here.
         *
         * So re-enable the slots we did not register, once a transaction has
         * actually arrived - which is exactly the condition Apple's own
         * enableTransactionInterrupt waits for. Field writes only: no
         * allocation, no logging, no blocking (rule 31). Counted so the
         * boot says whether it ever fired, and gated on its own boot-arg so
         * this is a separable experiment and not a silent change to 2wh. */
        /* 2x1: and DELIVER one immediately, instead of waiting for the next
         * periodic tick. The force-enable above has been armed for three
         * boots and never measured; the one race it leaves is real. Our tick
         * is 7 ms, so between transactions at the measured 0.09/s it fires
         * ~1500 times and would catch the window easily - UNLESS Apple
         * re-disables its slot inside those 7 ms, which is precisely what
         * every RBFBVBL1Fires reading of 0 is consistent with. Delivering on
         * our own thread_call closes it: the enable and the delivery are then
         * not separated by anything Apple can observe or undo.
         *
         * This is the same mechanism and hazard class as 2wk's kick on the
         * enable transition - thread_call_enter plus field writes, no
         * allocation, no logging, no blocking on the accelerator's thread
         * (rule 31) - and kickVBL re-checks `enabled` itself, so a window
         * that has already closed costs one scheduled call and is counted as
         * such. Kept under -rbgpufbretire rather than a third boot-arg: that
         * arg already means "make Apple learn a vblank happened", and adding
         * an arg per refinement multiplies boots without separating
         * hypotheses. */
        if (retireArmed) {
            bool forced = false;
            for (unsigned i = 0; i < kMaxInterrupts; i++) {
                if (interrupts[i].used && interrupts[i].target != this &&
                    !interrupts[i].enabled) {
                    interrupts[i].enabled = true;
                    retireEnables++;
                    forced = true;
                }
            }
            if (forced && vblKickCall) {
                retireKicks++;
                thread_call_enter(vblKickCall);
            }
        }
        if (hubpReady && value >= 0xffffff8000000000ULL) {
            /* Bit 0x1 of the flag word is what makes txn->0x10 a plane state
             * this transaction actually updated - 2wf read the consumer doing
             * exactly this test before it touches the pointer, and boot 193
             * measured the bit SET (flags 0x75). Without it we would write a
             * stale address on a transaction that only changed, say, the
             * colour matrix. */
            const uint64_t flags = ((const uint64_t *)value)[0];
            const uint64_t ps    = ((const uint64_t *)value)[2];  /* txn->0x10 */
            if (rb_hubp_should_write(flags, hubpAll ? 1 : 0) &&
                ps >= 0xffffff8000000000ULL) {
                if (b3DeferArmed && b3Defer.pending != RB_B3_DEFER_NONE) {
                    b3DeferCommitWithFlip(((const uint64_t *)ps)[1]);
                } else {
                    hubpProgram(((const uint64_t *)ps)[1]);       /* flip +0x08 */
                }
            }
        }
        /* 2A0: close the budget. The gap is filed first and BOUNDED, because
         * an idle desktop makes it arbitrarily large (rb_frametime.h explains
         * why that one has to be discarded rather than averaged); the work is
         * unbounded, since nothing about an idle desktop lengthens the inside
         * of this function. ftPrevExit is stamped last so the next gap starts
         * where this transaction really ended, past hubpProgram. */
        if (ftOn) {
            const uint64_t ftT1 = mach_absolute_time();
            if (ftPrevExit != 0) {
                ftFile(&ftGap, ftPrevExit, ftT0, true);
            }
            ftFile(&ftWork, ftT0, ftT1, false);
            ftPrevExit = ftT1;
        }
        return kIOReturnSuccess;
    }
    return IOFramebuffer::setAttribute(attribute, value);
}

/* 2zd: find the plugin's peer ONCE, off the vblank.
 *
 * copyMatchingService and NOT waitForMatchingService: the latter blocks until
 * a match appears, and a block inside IOFramebuffer::open would hang the boot
 * on exactly the configuration this lookup exists to tolerate - no plugin.
 * copyMatchingService asks once and returns null if nothing is published. The
 * plugin lives in BootKernelExtensions.kc and starts long before an
 * auxiliary-collection kext loads, so if it is going to be there at all it is
 * there now. Even so this runs off the vblank, because matching takes locks
 * and rule 31 forbids that on the vblank thread_call. A null peer is
 * not an error: it is the configuration where the plugin is absent, disarmed
 * or older than this build, and rule 38 says the two halves must check each
 * other rather than assume. The timer keeps retiring in that case and the
 * only cost is 2zc's beat, which is the behaviour of every boot before this
 * one.
 *
 * The OSSymbol is created here too, because creating it per vblank would be
 * an allocation at 144 Hz. */
/* 2CA: REPLACE THE TWO LITERALS WITH WHAT THE CHIP SAYS.
 *
 * 2C9 found that "AMD Radeon 680M / 4 GB" in System Information is not an
 * OpenCore spoof - `DeviceProperties/Add` carries only `acpi-wake-type` and
 * `built-in` - but two literals in start() above, so the fix is ours to
 * make. The plugin does the register reads (it owns the aperture; this kext
 * runs no discovery and its `ATY,fb_size` comes from a boot-arg) and hands
 * the answers over by name, the same cross-collection route 2zd opened.
 *
 * ITS OWN LOOKUP, deliberately not vblRetSetup's. That one is gated on
 * `-rbgpuretirevbl` and would make the GPU's name depend on which timer
 * drives frame retirement, which is an unrelated configuration - exactly
 * the kind of coupling rule 34 asks you to notice before an experiment
 * reads the wrong thing. copyMatchingService and not waitForMatchingService
 * for 2zd's reason: a null peer is a configuration, not an error.
 *
 * WHAT A FAILURE LOOKS LIKE, so it cannot be confused with a success: the
 * literals above stay, `RBFBModelSrc` keeps reading `fallback`, and
 * `RBFBModelWhy` carries the plugin's refusal code. A derived name sets
 * `RBFBModelSrc` to `derived` or `derived-generic` and publishes the CU
 * count it was derived from, so the boot says WHICH of the two it used
 * rather than leaving a reader to compare strings.
 *
 * On this machine the derived name is byte-identical to the literal, which
 * is why this is safe to have on by default: the only observable change on
 * a 680M is the new keys. `-rbgpunofbgpuname` turns it off. */
void RBAMDFramebuffer::gpuNameSetup(void)
{
    char     name[RB_GPUNAME_MAX];
    uint32_t mb = 0, cu = 0, why = 0;

    if (gpuNameLookups) {
        return;
    }
    gpuNameLookups++;
    if (!argOn("-rbgpufbgpuname")) {
        return;
    }

    OSDictionary *match = IOService::serviceMatching("RembrandtGPUPeer");
    if (!match) {
        return;
    }
    IOService *peer = IOService::copyMatchingService(match);
    match->release();
    if (!peer) {
        LOG("2CA: RembrandtGPUPeer not found - the start() literals keep the "
            "job and RBFBModelSrc stays 'fallback'");
        setProperty("RBFBModelWhy", 16ULL, 32);   /* 16: no peer at all */
        return;
    }

    const OSSymbol *sym = OSSymbol::withCString("RBGPUGpuName");
    if (!sym) {
        peer->release();
        return;
    }
    name[0] = '\0';
    const IOReturn r = peer->callPlatformFunction(sym, false, name, &mb,
                                                  &cu, &why);
    sym->release();
    peer->release();

    /* The return code is read, and so is each out-parameter, because they
     * answer independently: an unreadable harvest mask must not cost a
     * correct carve-out size (rule 13 - a return code is not a result). */
    setProperty("RBFBModelWhy", static_cast<unsigned long long>(why), 32);
    setProperty("RBFBModelCu",  static_cast<unsigned long long>(cu), 32);
    setProperty("RBFBModelMb",  static_cast<unsigned long long>(mb), 32);

    if (r != kIOReturnSuccess) {
        LOG("2CA: the peer answered 0x%x - literals keep the job", r);
        return;
    }

    const uint32_t vmb = rb_gpu_vram_mb(mb);
    if (vmb) {
        setProperty("VRAM,totalMB", static_cast<unsigned long long>(vmb), 32);
    }
    if (name[0] && cu) {
        setProperty("model", name);
        /* `derived` vs `derived-generic` is the difference between a
         * marketing name this project has established on two sources and a
         * name carrying only the measured CU count. A reader must be able to
         * tell those apart without re-deriving them. */
        setProperty("RBFBModelSrc",
                    rb_gpu_name_known(cu) ? "derived" : "derived-generic");
        gpuNameDerived = 1;
    }
    LOG("2CA: chip says '%s' (%u CU), %u MB -> model %s, VRAM %s",
        name[0] ? name : "(refused)", cu, vmb,
        gpuNameDerived ? "DERIVED" : "fallback",
        vmb ? "DERIVED" : "fallback");
}

void RBAMDFramebuffer::vblRetSetup(void)
{
    if (vblRetPeer || vblRetLookups) {
        return;
    }
    vblRetLookups++;
    if (!argOn("-rbgpuretirevbl")) {
        return;
    }
    OSDictionary *match = IOService::serviceMatching("RembrandtGPUPeer");
    if (!match) {
        return;
    }
    vblRetPeer = IOService::copyMatchingService(match);
    match->release();
    if (!vblRetPeer) {
        LOG("2zd: -rbgpuretirevbl is set but RembrandtGPUPeer was not found - "
            "the timer keeps the job");
        return;
    }
    vblRetSym = OSSymbol::withCString("RBGPURetireNow");
    if (!vblRetSym) {
        vblRetPeer->release();
        vblRetPeer = nullptr;
        return;
    }
    vblRetArmed = 1;
    LOG("2zd: retiring frames from the vblank");
}

/* 2zd: offer this vblank to the retire path. Runs on the vblank thread_call:
 * one virtual call by name, nothing allocated, nothing logged, nothing locked.
 *
 * The answer is READ rather than assumed (rule 13): the plugin returns
 * kIOReturnNotReady when the offer did not drive a retire - the handover is
 * disarmed on its side, the scheduler object is not sane yet, or the
 * consecutive-refusal stop has fired - and each case is counted here so that
 * "the vblank is driving" is a measurement and not a configuration. */
void RBAMDFramebuffer::vblRetOffer(void)
{
    if (!vblRetArmed || !vblRetPeer || !vblRetSym) {
        return;
    }
    /* 2zf + #13 (3iss-d): ONLY AT A MODE THE VBLANK CAN CARRY. Retirement
     * used to run at a fixed 6944 us whatever the display did; driving it
     * from here ties it to the display rate, and boot 267 measured that as
     * +24 % at native and -42 % at 60 Hz with `fed` pinned at exactly half.
     * Below native the timer keeps the job.
     *
     * #13 fixed the reference period: passing kVBLPeriodNsSafe unconditionally
     * compared non-143.83 Hz panels (120 Hz, 90 Hz) against the reference
     * board's 6952507 ns, classifying every native vblank as sub-native and
     * skipping it. When -rbgpufbnative derived nativePeriodNs, compare against
     * that panel's own native period; when 0, fall back to kVBLPeriodNsSafe. */
    const uint64_t nativeNs =
        rb_retire_native_ns(nativePeriodNs, kVBLPeriodNsSafe);
    if (!rb_retire_vbl_suits(vblPeriodNs ? vblPeriodNs : nativeNs, nativeNs)) {
        vblRetModeSkips++;
        return;
    }
    uint32_t drove = 0;
    vblRetCalls++;
    /* 2CF: hand the plugin THIS mode's vblank period, so it can place interior
     * retire occasions inside the frame at native refresh - where `tickset` is
     * inert because the vblank owns the quantum (rule 39, which is why that
     * tool refuses rather than measuring). The value is the one the VBL clock
     * itself runs on, re-derived per mode from the panel's own line count
     * (2y6), so a mode switch moves the subdivision on the very next offer and
     * there is no second copy of the rate to drift. A zero here is honest -
     * the plugin then places none, which is pre-2CF behaviour. */
    uint64_t periodNs = vblPeriodNs ? vblPeriodNs : nativeNs;
    const IOReturn r = vblRetPeer->callPlatformFunction(vblRetSym, false,
                                                        &drove, &periodNs,
                                                        nullptr, nullptr);
    if (r == kIOReturnSuccess && drove) {
        vblRetDrove++;
    } else {
        vblRetRefused++;
    }
}

/* #13 (3iss-d): populate the internal panel's EDID cache before
 * IOFramebuffer::start(). Mechanism is kept separate from data: no panel's
 * EDID is hardcoded. Order of sources:
 *   1. Provider OSData property (`RBFBEDID`, then `IODisplayEDID`), e.g. from
 *      OpenCore DeviceProperties;
 *   2. Runtime I2C-over-AUX read on the AUX engine mapped to HPD 0 (internal
 *      eDP panel), using auxEdidReadBlockRaw() without arming external DPCD
 *      writes.
 * If neither yields a validated EDID, ddcReady stays false and DDC stays
 * declined. */
void RBAMDFramebuffer::ddcSetup(IOService *provider)
{
    ddcReady = false;
    ddcSrc = RB_DDC_SRC_NONE;
    ddcWhy = RB_DDC_WHY_DISARMED;
    ddcBlockCount = 0;
    ddcDefers = 0;
    ddcInst = RB_AUX_COUNT;
    ddcPhysWcm = 0;
    ddcPhysHcm = 0;
    bzero(ddcEdid, sizeof(ddcEdid));

    if (!ddcArmed) {
        return;
    }

    /* Source 1: property injection on the provider IOPCIDevice. */
    if (provider) {
        OSData *edidProp = OSDynamicCast(OSData, provider->getProperty("RBFBEDID"));
        if (!edidProp) {
            edidProp = OSDynamicCast(OSData, provider->getProperty("IODisplayEDID"));
        }
        if (edidProp) {
            const uint8_t *bytes =
                static_cast<const uint8_t *>(edidProp->getBytesNoCopy());
            const uint32_t len = edidProp->getLength();
            uint32_t blocks = 0, why = RB_DDC_WHY_NO_DATA;
            if (rb_ddc_validate_blob(bytes, len, &blocks, &why)) {
                bcopy(bytes, ddcEdid, blocks * RB_DDC_BLOCK_LEN);
                ddcBlockCount = blocks;
                ddcSrc = RB_DDC_SRC_PROP;
                ddcWhy = RB_DDC_WHY_OK;
                ddcReady = true;
                rb_ddc_phys_cm(ddcEdid, RB_DDC_BLOCK_LEN,
                               &ddcPhysWcm, &ddcPhysHcm);
                LOG("3iss-d: DDC EDID loaded from provider property (%u blocks, %ux%u cm)",
                    ddcBlockCount, ddcPhysWcm, ddcPhysHcm);
                return;
            }
            /* Record why the injected property was rejected, then fall through
             * to try live AUX0 so a stale/malformed property does not hide a
             * readable panel (or stands as the refusal if AUX is unavailable). */
            ddcWhy = why;
        }
    }

    /* Source 2: runtime I2C-over-AUX read on HPD 0 (internal eDP panel). */
    if (!hpdReady || !hubpRegs) {
        if (ddcWhy == RB_DDC_WHY_DISARMED) { ddcWhy = RB_DDC_WHY_NO_HW; }
        return;
    }
    const unsigned inst = auxEngineFor(0u);
    if (inst >= RB_AUX_COUNT) {
        ddcWhy = RB_DDC_WHY_NO_AUX;
        return;
    }
    ddcInst = inst;

    uint32_t got = 0, ref = 0;
    if (!auxEdidReadBlockRaw(inst, 0u, ddcEdid, &ddcDefers, &got, &ref) ||
        got < RB_DDC_BLOCK_LEN) {
        ddcWhy = RB_DDC_WHY_AUX_FAIL;
        return;
    }

    uint32_t blocks = 0, why = RB_DDC_WHY_NO_DATA;
    if (!rb_ddc_validate_blob(ddcEdid, RB_DDC_BLOCK_LEN, &blocks, &why)) {
        ddcWhy = why;
        return;
    }

    ddcBlockCount = 1u;
    ddcSrc = RB_DDC_SRC_AUX;
    ddcWhy = RB_DDC_WHY_OK;
    ddcReady = true;
    rb_ddc_phys_cm(ddcEdid, RB_DDC_BLOCK_LEN, &ddcPhysWcm, &ddcPhysHcm);

    /* Read declared extension block (up to 1 ext = 256 B via 1-byte I2C off).
     * If the extension block fails or fails checksum, keep the valid base
     * block rather than discarding it, and record RB_DDC_WHY_EXT_TRUNC. */
    const uint32_t extWant = rb_ddc_aux_ext_count(ddcEdid, RB_DDC_BLOCK_LEN);
    if (extWant >= 1u) {
        uint8_t extBuf[RB_DDC_BLOCK_LEN];
        bzero(extBuf, sizeof(extBuf));
        uint32_t extGot = 0, extRef = 0;
        if (auxEdidReadBlockRaw(inst, 1u, extBuf, &ddcDefers, &extGot, &extRef) &&
            extGot == RB_DDC_BLOCK_LEN &&
            rb_edid_checksum_ok(extBuf, RB_DDC_BLOCK_LEN)) {
            bcopy(extBuf, ddcEdid + RB_DDC_BLOCK_LEN, RB_DDC_BLOCK_LEN);
            ddcBlockCount = 2u;
        } else {
            ddcWhy = RB_DDC_WHY_EXT_TRUNC;
        }
    }
    LOG("3iss-d: DDC EDID read over AUX%u (%u blocks, defers=%u, %ux%u cm)",
        ddcInst, ddcBlockCount, ddcDefers, ddcPhysWcm, ddcPhysHcm);
}

/* 2.0.1: physical panel size from the already validated DDC/EDID cache.
 * No I/O, no hardcoded EDID, no fallback size: a missing or refused EDID
 * keeps panelWmm/Hmm at 0 and publishes an explicit rb_panel_err code. */
void RBAMDFramebuffer::panelSizeSetup(void)
{
    if (!panelSizeArmed) {
        return;
    }
    panelWmm = 0;
    panelHmm = 0;
    panelSizeWhy = RB_PANEL_E_NO_EDID;
    if (ddcReady && ddcBlockCount > 0 && ddcBlockCount <= RB_DDC_MAX_BLOCKS) {
        struct rb_panel_size ps = { 0, 0 };
        const size_t len = (size_t)ddcBlockCount * RB_DDC_BLOCK_LEN;
        const int rc = rb_panel_size_from_edid(ddcEdid, len, &ps);
        panelSizeWhy = rb_panel_err_code(rc);
        if (rc == RB_PANEL_OK) {
            panelWmm = ps.width_mm;
            panelHmm = ps.height_mm;
        }
    }
    setProperty("RBFBPanelSizeW", (UInt64)panelWmm, 32);
    setProperty("RBFBPanelSizeH", (UInt64)panelHmm, 32);
    setProperty("RBFBPanelSizeWhy", (UInt64)panelSizeWhy, 32);
    LOG("2.0.1: panel size %ux%u mm, why %u (ddcReady=%u blocks=%u)",
        (unsigned)panelWmm, (unsigned)panelHmm, (unsigned)panelSizeWhy,
        ddcReady ? 1u : 0u, (unsigned)ddcBlockCount);
}

bool RBAMDFramebuffer::hasDDCConnect(IOIndex connectIndex)
{
    ddcConnectCalls++;
    return (connectIndex == 0 && ddcReady && ddcBlockCount > 0);
}

IOReturn RBAMDFramebuffer::getDDCBlock(IOIndex connectIndex, UInt32 blockNumber,
                                       IOSelect blockType, IOOptionBits options,
                                       UInt8 *data, IOByteCount *length)
{
    (void)options;
    ddcBlockCalls++;
    ddcLastBlock = blockNumber;
    if (connectIndex != 0 || !ddcReady || ddcBlockCount == 0) {
        return kIOReturnUnsupported;
    }
    if (blockType != kIODDCBlockTypeEDID) {
        return kIOReturnUnsupported;
    }
    if (!data || !length || *length < RB_DDC_BLOCK_LEN) {
        return kIOReturnBadArgument;
    }
    uint32_t off = 0;
    if (!rb_ddc_block_offset(blockNumber, ddcBlockCount, &off)) {
        return kIOReturnBadArgument;
    }
    bcopy(ddcEdid + off, data, RB_DDC_BLOCK_LEN);
    *length = RB_DDC_BLOCK_LEN;
    return kIOReturnSuccess;
}
