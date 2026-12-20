/* SPDX-License-Identifier: MIT */
/* 2y0: the full-name `brightness` parameter, which is the only thing between
 * 2xs/2xy and the System Settings slider.
 *
 * WHAT BOOT 250 ESTABLISHED, AND WHY THIS IS A THIRD PIECE. 2xs made the
 * panel's duty cycle writable and published `'brig'`; boot 249 proved the
 * write round-trips and the user confirmed the panel physically responds. 2xy
 * made `AppleBacklightDisplay` match the connection; boot 250 proved it, with
 * `IOProbeScore` 3000, `IODisplayConnectFlags <00080000>`, `AppleSense 0`,
 * `AppleDisplayType 2` and our own `RBFBBlFlagsGets`/`RBFBBlSenseGets` both 2.
 *
 * And the slider still did not appear, nor did the brightness keys respond,
 * because the parameter is named `"brig"` and every client looks for
 * `kIODisplayBrightnessKey`, which is the string `"brightness"`.
 * `IOFramebufferParameterHandler` builds each key from the 4-BYTE FourCC we
 * return in the `'parm'` list, so four characters is all a framebuffer can
 * ever name. 2xy's commit guessed that `IOBacklightDisplay` would publish the
 * full name once it matched. It does not - boot 250 settled that - and this
 * file is what does.
 *
 * HOW IT GETS FOUND, read out of IOGraphicsFamily with no boot spent:
 *
 *   IODisplay::searchParameterHandlers(this, entry)      0x14ce7d66
 *       iter = entry->getChildIterator(gIOServicePlane)
 *       for each child: if OSDynamicCast(IODisplayParameterHandler, child)
 *                           this->addParameterHandler(child)
 *
 *   and its FIRST caller passes the FRAMEBUFFER itself (0x14ce8ba4), before
 *   the IOBacklightDisplay-only branch that also searches the children of a
 *   service named "backlight" (0x14ce8c1c, via nameMatching). We have no ACPI
 *   backlight device, but we do not need one: the unconditional call searches
 *   our own framebuffer's children, and a child of our framebuffer is
 *   something this kext creates for itself.
 *
 *   IODisplay::addParameterHandler(this, h)              0x14ce7e04
 *       arr = OSDynamicCast(OSArray, this->fParameterHandler)
 *       if (arr && arr->getNextIndexOfObject(h, 0) != -1) return true
 *       if (!h->setDisplay(this)) return false            <- vtable 0x850
 *       if (!arr) { arr = OSArray::withCapacity(2); this->fParameterHandler = arr; }
 *       arr->setObject(h)
 *
 *   The handler list is an OSArray, so adding ours does NOT displace
 *   `IOFramebufferParameterHandler`: `'brig'`, `'rgsc'`, `'ggsc'`, `'bgsc'`
 *   and `'vblm'` keep working and `"brightness"` appears beside them.
 *
 *   IODisplay::doUpdate(this)                            0x14cea4be
 *       walks the same array and calls each handler's doUpdate (vtable 0x868)
 *
 * WHY THE SERVICE PLANE and not the device tree: the plane in
 * searchParameterHandlers is one of two imported globals and the GOT slot does
 * not name itself, so it is settled from the other end. Apple's own handler
 * for this category is `AppleIntelPanelA`, whose personality is
 * `IOProviderClass = IOACPIPlatformDevice`, `IOMatchCategory =
 * IODisplayParameters` - it is its provider's SERVICE-plane child, and the
 * entry searched for it is that provider. So the plane is `gIOServicePlane`
 * and `attach()` + `registerService()` is the whole requirement. Rule 14
 * rather than trust: `RBFBBlParmSetDisplays` counts the calls we actually
 * receive, so a boot where this reasoning is wrong says 0 instead of being
 * silent, and the next step is the device tree rather than a guess.
 *
 * ORDER: this is created before `IOFramebuffer::start()`, so the child exists
 * before any `IODisplayConnect` or `IODisplay` can be made. IOKit matching is
 * asynchronous, so registering later would be a race against the display's
 * own driver.
 *
 * WHAT IT DOES NOT DO. It publishes `"brightness"` ONLY. Apple also defines
 * `"linear-brightness"` and `"usable-linear-brightness"`, whose scale and
 * meaning differ (linear against perceptual), and publishing both at once
 * would change two things in one boot and could produce a slider whose
 * position disagrees with the panel. If the keys still do not respond with
 * `"brightness"` present, `linear-brightness` is the next single variable.
 */
#include "RBAMDFramebuffer.hpp"
#include "RBAMDBacklightParams.hpp"
#include "rb_backlight.h"
#include <IOKit/graphics/IODisplay.h>
#include <IOKit/IOLib.h>
#include <mach/mach_time.h>   /* 3bnd-ef: the set-history clock */

/* Rule 31 says IOLog is not an instrument and every FACT here is published
 * with setProperty instead. These lines are for the setup path only, where a
 * refusal has to be attributable before any counter exists to carry it. */
#define LOG(fmt, ...) IOLog("RBAMDFramebuffer: " fmt "\n", ##__VA_ARGS__)

OSDefineMetaClassAndStructors(RBAMDBacklightParams, IODisplayParameterHandler)

bool RBAMDBacklightParams::attachTo(RBAMDFramebuffer *owner)
{
    fb = owner;
    return fb != nullptr;
}

/* Called from IODisplay::addParameterHandler through vtable slot 0x850, and a
 * false return means we are NOT added to the array at all - so this answers
 * true for anything it can still do something with, and records the call
 * either way. */
bool RBAMDBacklightParams::setDisplay(IODisplay *disp)
{
    if (!fb) {
        return false;
    }
    fb->blParmSetDisplays++;
    display = disp;
    /* Publishing here as well as in doUpdate(): the contract read out of
     * IOGraphicsFamily guarantees doUpdate() is called for every handler in
     * the array, but it does not guarantee WHEN, and a parameter that appears
     * one vblank late looks exactly like one that never appeared. */
    (void)publish();
    return true;
}

/* 3bnd-ek: the framebuffer calls this after a write that moved the level
 * through a path other than doIntegerSet (the 'brig' setter), so the
 * published values follow the panel. Same publish() as every other entry
 * point: a copy of the display's dictionary, filled, then set. */
bool RBAMDBacklightParams::refresh(void)
{
    return publish();
}

/* vtable 0x868. Idempotent by construction - addParameter on a key already
 * present is a no-op in IODisplay and setParameter just overwrites the
 * value - so being called repeatedly costs nothing. */
bool RBAMDBacklightParams::doUpdate(void)
{
    if (fb) {
        fb->blParmUpdates++;
    }
    return publish();
}

/* One key: declare its range, then set its value. Both halves must land -
 * addParameter without setParameter leaves a parameter with no "value", which
 * a client reads as a parameter that exists and is unreadable. */
bool RBAMDBacklightParams::publishOne(OSDictionary *dict, const OSSymbol *key,
                                      SInt32 lo, SInt32 hi, SInt32 value)
{
    if (!dict || !key) {
        return false;
    }
    if (!IODisplay::addParameter(dict, key, lo, hi)) {
        return false;
    }
    return IODisplay::setParameter(dict, key, value);
}

bool RBAMDBacklightParams::publish(void)
{
    if (!fb || !display) {
        return false;
    }
    /* 2y1: NEVER mutate the dictionary the display already published.
     *
     * Boot 251 panicked here - "Trying to change a collection in the
     * registry" @OSCollection.cpp:70, from OSCollection::haveUpdated under
     * IODisplay::addParameter under this function - because the dictionary
     * fetched out of the registry with getProperty() carries kImmutable, and
     * every collection reachable as a registry property does.
     *
     * IOFramebufferParameterHandler::displayModeChange (0x14d01126) shows the
     * legal shape, and it never fetches the published dictionary to write to:
     * it allocates a dictionary of its OWN, merges the previous contents into
     * it, calls addParameter/setParameter on that private copy, and only then
     * hands it to the display with setProperty (its vtable 0x258) before
     * releasing it. That is also why Apple's own setParameter calls against
     * its +0x88 member are legal while ours were not - its object is one it
     * allocated, not one it took out of the registry.
     *
     * So: copy, fill the copy, publish the copy. withDictionary() copies by
     * reference, so 'brig' and the three gamma scales carry forward as the
     * same objects and keep working; we add a key beside them and replace the
     * property as a whole. */
    OSDictionary *cur =
        OSDynamicCast(OSDictionary, display->getProperty(gIODisplayParametersKey));
    if (!cur) {
        /* Not a failure: at setDisplay() time the display may not have
         * published its parameters yet. Counted because "there was nothing to
         * merge" and "the merge dropped something" look identical later. */
        fb->blParmNoDict++;
    }

    OSDictionary *next = cur ? OSDictionary::withDictionary(cur, cur->getCount() + 4)
                             : OSDictionary::withCapacity(4);
    if (!next) {
        fb->blParmPublishFails++;
        return false;
    }

    /* 3bnd-ek: blCurrentLevel() returns 0 when the backlight is not ready, and
     * 0 would then be published as the panel's level. Refuse instead: the
     * merged copy keeps the last values that were published, which is the
     * truthful state (rule 17). Cannot happen while blParamsSetup succeeded,
     * because it requires blReady; counted so it would show if it did. */
    if (!fb->blReady) {
        fb->blParmPublishFails++;
        next->release();
        return false;
    }

    /* 3bnd-ek: the level is re-read off the chip on every publish, so the first
     * publish carries the panel's real level and each later publish carries
     * the current one. All three keys take this value. */
    const uint32_t level = fb->blCurrentLevel();

    /* The SAME bounds 2xs answers for 'brig', deliberately: two parameters
     * naming one register must agree about its range or a client that reads
     * one and writes the other moves the panel somewhere neither asked for.
     * 3bnd-ei: the published minimum is RB_BL_PUBLISH_MIN (0), not the floor.
     * macOS stepped down to the floor and then jumped to the top, so a floor
     * minimum made the slider look broken. The floor is still enforced on the
     * WRITE: blSetLevel clamps through rb_bl_clamp, so a request for 0 lands on
     * RB_BL_LEVEL_FLOOR and the panel never goes dark (rule 12). The value a
     * client reads back is the applied level (blCurrentLevel). */
    /* 2y2: THREE names for one register, because the UI does not use the
     * obvious one.
     *
     * Boot 252 published "brightness" alone. The slider appeared and tracked
     * our value, so the UI reads this dictionary - but `RBFBBlParmSets` moved
     * only for ./build/out/blset and never once for a drag, and the value in
     * the dictionary stayed whatever WE last put there. The brightness UI
     * goes through CoreBrightness (`BrightnessSystem` /
     * `BrightnessSystemClient`), and that library holds the strings
     * "linear-brightness" (0x7ff814e8d332, 0x7ff814e8d364) and
     * "usable-linear-brightness" (0x7ff814e8d35d) - both inside its __TEXT
     * (0x7ff814d69000 + 0x172000) - while "brightness" is the one it does not
     * write. A set naming a key no handler claims is dropped by IODisplay
     * with nothing recorded anywhere, which is exactly a slider that moves
     * and a panel that does not.
     *
     * The SCALE is an assumption and is stated as one: neither header nor
     * disassembly documents the units of "linear-brightness", so it is
     * published on the same [RB_BL_PUBLISH_MIN, RB_BL_LEVEL_FULL] scale as "brightness".
     * That is defensible for this panel rather than merely convenient - the
     * PWM duty cycle is linear in our level by construction
     * (level / 0x10000 == duty fraction, rb_bl_count_from_level), so our
     * level IS a linear brightness. If the slider's travel turns out
     * non-monotonic or compressed, the perceptual/linear distinction is the
     * thing to revisit and "brightness" is the one that should carry a curve.
     *
     * "usable-linear-brightness" carries the SAME applied level as the other
     * two (3bnd-ek). It was pinned at RB_BL_LEVEL_FULL, and boot 759 showed
     * the slider starting at 100 % and fading to about 95 % after brightness-
     * down at the lowest step, while the level in the other two keys was
     * 20480. The range stays [RB_BL_PUBLISH_MIN, RB_BL_LEVEL_FULL]; the value
     * is what moves. A client that tries to WRITE it is still declined and
     * counted, because a capability being treated as a control is worth
     * knowing rather than silently obeying. */
    bool ok = publishOne(next, gIODisplayBrightnessKey,
                         static_cast<SInt32>(RB_BL_PUBLISH_MIN),
                         static_cast<SInt32>(RB_BL_LEVEL_FULL),
                         static_cast<SInt32>(level));
    if (ok) {
        ok = publishOne(next, gIODisplayLinearBrightnessKey,
                        static_cast<SInt32>(RB_BL_PUBLISH_MIN),
                        static_cast<SInt32>(RB_BL_LEVEL_FULL),
                        static_cast<SInt32>(level));
    }
    if (ok) {
        ok = publishOne(next, gIODisplayUsableLinearBrightnessKey,
                        static_cast<SInt32>(RB_BL_PUBLISH_MIN),
                        static_cast<SInt32>(RB_BL_LEVEL_FULL),
                        static_cast<SInt32>(level));
    }
    if (ok) {
        display->setProperty(gIODisplayParametersKey, next);
        fb->blParmPublished++;
    } else {
        fb->blParmPublishFails++;
    }
    next->release();
    return ok;
}

/* 3bnd-ef: one record. Plain stores and a clock read; no allocation, no lock,
 * no setProperty (rb_blhist.h, guards H1-H4). */
void RBAMDFramebuffer::blHistRecord(uint32_t key, uint32_t asked, uint32_t applied)
{
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    rb_blhist_record(&blHist, ns, key, asked, applied);
}

/* The set path. IODisplay walks every handler in the array, so returning
 * false for a name that is not ours is correct and lets the framebuffer's own
 * handler take 'brig', 'rgsc' and the rest. */
bool RBAMDBacklightParams::doIntegerSet(OSDictionary *params,
                                        const OSSymbol *paramName,
                                        UInt32 value)
{
    if (!fb || !paramName) {
        return false;
    }
    /* Pointer comparison is enough and is what Apple's own handlers do -
     * OSSymbols are interned, so the global IS the symbol for this string -
     * but the string compare is kept as the fallback because a symbol
     * created before the global was initialised would not be the same
     * object, and a silent no-match here is indistinguishable from "the UI
     * never asked" (rule 14). */
    const char *name = paramName->getCStringNoCopy();
    const bool perc = (paramName == gIODisplayBrightnessKey) ||
                      (name && strcmp(name, kIODisplayBrightnessKey) == 0);
    const bool lin  = (paramName == gIODisplayLinearBrightnessKey) ||
                      (name && strcmp(name, kIODisplayLinearBrightnessKey) == 0);
    const bool usab = (paramName == gIODisplayUsableLinearBrightnessKey) ||
                      (name && strcmp(name, kIODisplayUsableLinearBrightnessKey) == 0);

    /* The usable ceiling is a capability we report, not a control. Declined
     * so another handler could still claim it, and counted so that a client
     * driving the panel through it is visible rather than inferred. */
    if (usab) {
        fb->blParmSetsUsable++;
        fb->blHistRecord(RB_BLHIST_KEY_USABLE, value, RB_BLHIST_NOT_APPLIED);
        return false;
    }
    if (!perc && !lin) {
        return false;
    }
    if (perc) { fb->blParmSetsPerc++; } else { fb->blParmSetsLin++; }

    fb->blParmSets++;
    fb->blParmLastAsked = value;
    const uint32_t hkey = perc ? RB_BLHIST_KEY_PERC : RB_BLHIST_KEY_LIN;
    if (!fb->blSetLevel(value)) {
        fb->blParmSetFails++;
        fb->blHistRecord(hkey, value, RB_BLHIST_NOT_APPLIED);
        return false;
    }
    /* blLastLevel is the clamped level blSetLevel just wrote (no register read). */
    fb->blHistRecord(hkey, value, fb->blLastLevel);
    /* Reflect what the panel actually took, not what was asked: blSetLevel
     * clamps to the floor, and a dictionary that disagrees with the register
     * is how a slider ends up fighting the hardware.
     *
     * Through publish(), NOT by writing `params`: that argument is the
     * display's published dictionary, which is exactly the immutable
     * collection whose mutation panicked boot 251. publish() re-reads the
     * level off the chip, so what lands in the dictionary is the register's
     * value and not our idea of it. */
    (void)params;
    (void)publish();
    return true;
}

bool RBAMDBacklightParams::doDataSet(const OSSymbol *, OSData *)
{
    /* Nothing here takes a data-typed parameter. Declining is the truthful
     * answer and lets another handler have it. */
    return false;
}

/* -- the framebuffer's side -------------------------------------------- */

bool RBAMDFramebuffer::blParamsSetup(void)
{
    blParams = nullptr;
    blParmSetDisplays = 0;
    blParmUpdates = 0;
    blParmPublished = 0;
    blParmPublishFails = 0;
    blParmNoDict = 0;
    blParmSets = 0;
    blParmSetsPerc = 0;
    blParmSetsLin = 0;
    blParmSetsUsable = 0;
    blParmSetFails = 0;
    blParmLastAsked = 0;
    rb_blhist_init(&blHist);

    if (!blParmArmed) {
        return false;
    }
    /* Requires 2xs: with no register access there is nothing to publish a
     * range for, and a parameter whose writes cannot land is worse than an
     * absent one - the slider would move and the panel would not. Rule 38's
     * question, answered: this half depends on blReady and on nothing else. */
    if (!blReady) {
        LOG("2y0: -rbgpufbblparm is armed but the backlight is not ready "
            "(RBFBBlRefuse %u), so the \"brightness\" parameter is NOT "
            "published - a parameter whose writes cannot reach the register "
            "is worse than none.", blRefuse);
        return false;
    }

    blParams = new RBAMDBacklightParams;
    if (!blParams) {
        LOG("2y0: could not allocate the parameter handler");
        return false;
    }
    if (!blParams->init() || !blParams->attachTo(this)) {
        LOG("2y0: parameter handler init failed");
        blParams->release();
        blParams = nullptr;
        return false;
    }
    /* attach() makes it our SERVICE-plane child, which is exactly where
     * IODisplay::searchParameterHandlers looks (0x14ce7d66, called with the
     * framebuffer at 0x14ce8ba4). registerService() is what lets IOKit see
     * it; it needs no personality and matches nothing, because nothing
     * matches ON it - IODisplay finds it by walking our children. */
    if (!blParams->attach(this)) {
        LOG("2y0: parameter handler could not attach to the framebuffer");
        blParams->release();
        blParams = nullptr;
        return false;
    }
    blParams->registerService();
    LOG("2y0: \"brightness\" parameter handler attached as a child of the "
        "framebuffer; IODisplay should find it when it walks our children. "
        "RBFBBlParmSetDisplays says whether it did.");
    return true;
}

void RBAMDFramebuffer::blParamsTeardown(void)
{
    if (blParams) {
        blParams->detach(this);
        blParams->release();
        blParams = nullptr;
    }
}
