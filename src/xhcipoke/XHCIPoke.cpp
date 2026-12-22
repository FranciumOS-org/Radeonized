/* SPDX-License-Identifier: MIT */
/* XHCIPoke 2 (3bnd-ga).  Each xHCI controller here has one MSI vector, so
 * events on the other interrupters are never signalled (tools/xhci_intr0.py).
 * Every few ms this runs the controller's own interrupt source, the same entry
 * a real interrupt takes: filter first, then the action.
 *
 * It maps no registers, reads no private interrupt tables and publishes no
 * register dump.  Version 1 panicked in that dump five times: a powered-down
 * controller reads all ones, and RTSOFF + 0x40 wrapped past its bounds check. */
#include <IOKit/IOFilterInterruptEventSource.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <pexpert/pexpert.h>

extern "C" boolean_t ml_set_interrupts_enabled(boolean_t enable);

#define POKE_MAX_CTL   8u
#define POKE_MS        10u

/* The event chain has no public walker. */
struct PokeLoopPeek : public IOWorkLoop {
    static IOEventSource *head(IOWorkLoop *w) { return static_cast<PokeLoopPeek *>(w)->eventChain; }
};
struct PokeSourcePeek : public IOEventSource {
    static IOEventSource *next(IOEventSource *e) { return static_cast<PokeSourcePeek *>(e)->getNext(); }
};

class XHCIPoke : public IOService {
    OSDeclareDefaultStructors(XHCIPoke)
public:
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
private:
    void tick(IOTimerEventSource *t);
    void rescan();
    void drop();
    static IOReturn pokeGated(OSObject *self, void *ctl, void *, void *, void *);

    IOWorkLoop         *loop;
    IOTimerEventSource *timer;
    IOService          *ctl[POKE_MAX_CTL];     /* touched by our work loop only */
    uint32_t            count, period, ticks;
    uint64_t            pokes, skips;
};

OSDefineMetaClassAndStructors(XHCIPoke, IOService)

void XHCIPoke::drop() {
    for (uint32_t i = 0; i < count; i++) { OSSafeReleaseNULL(ctl[i]); }
    count = 0;
}

void XHCIPoke::rescan() {
    drop();
    OSDictionary *match = serviceMatching("AppleUSBXHCIPCI");
    if (!match) { return; }
    OSIterator *it = getMatchingServices(match);
    match->release();
    if (!it) { return; }
    while (OSObject *o = it->getNextObject()) {
        IOService *s = OSDynamicCast(IOService, o);
        if (s && count < POKE_MAX_CTL) { s->retain(); ctl[count++] = s; }
    }
    it->release();
}

/* Inside the controller's gate, so its event sources cannot change under us. */
IOReturn XHCIPoke::pokeGated(OSObject *self, void *arg, void *, void *, void *) {
    XHCIPoke *me = static_cast<XHCIPoke *>(self);
    IOService *c = static_cast<IOService *>(arg);
    IOService *nub = c->getProvider();
    IOWorkLoop *w = c->getWorkLoop();
    for (IOEventSource *e = w ? PokeLoopPeek::head(w) : nullptr; e; e = PokeSourcePeek::next(e)) {
        IOFilterInterruptEventSource *f = OSDynamicCast(IOFilterInterruptEventSource, e);
        if (!f || !f->isEnabled() || f->getProvider() != nub) { continue; }
        const boolean_t was = ml_set_interrupts_enabled(FALSE);
        f->interruptOccurred(nullptr, nullptr, 0);
        ml_set_interrupts_enabled(was);
        me->pokes++;
    }
    return kIOReturnSuccess;
}

void XHCIPoke::tick(IOTimerEventSource *t) {
    if (ticks++ % (1000u / period) == 0) {          /* once a second */
        rescan();
        setProperty("controllers", count, 32);
        setProperty("pokes", pokes, 64);
        setProperty("skips", skips, 64);
    }
    for (uint32_t i = 0; i < count; i++) {
        IOService *c = ctl[i];
        IOPCIDevice *pci = OSDynamicCast(IOPCIDevice, c->getProvider());
        IOWorkLoop *w = c->getWorkLoop();
        if (c->isInactive() || !pci || !w || c->getPowerState() == 0 ||
            pci->extendedConfigRead16(0) == 0xffffu) {
            skips++;
            continue;
        }
        w->runAction(pokeGated, this, c);
    }
    t->setTimeoutMS(period);
}

bool XHCIPoke::start(IOService *provider) {
    uint32_t v = 0;
    if (PE_parse_boot_argn("-xhcipokeoff", &v, sizeof(v))) { return false; }
    period = POKE_MS;
    if (PE_parse_boot_argn("xhcipoke", &v, sizeof(v)) && v >= 1 && v <= 100) { period = v; }
    if (!IOService::start(provider)) { return false; }
    loop = IOWorkLoop::workLoop();
    timer = IOTimerEventSource::timerEventSource(this,
        OSMemberFunctionCast(IOTimerEventSource::Action, this, &XHCIPoke::tick));
    if (!loop || !timer || loop->addEventSource(timer) != kIOReturnSuccess) {
        stop(provider);
        return false;
    }
    IOLog("XHCIPoke 2: every %u ms\n", period);
    timer->setTimeoutMS(period);
    registerService();
    return true;
}

void XHCIPoke::stop(IOService *provider) {
    if (timer) {
        timer->cancelTimeout();
        if (loop) { loop->removeEventSource(timer); }
        OSSafeReleaseNULL(timer);
    }
    OSSafeReleaseNULL(loop);
    drop();
    IOService::stop(provider);
}
