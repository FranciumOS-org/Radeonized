// 2ra: per-GPU AGDC bridge for IOPresentment. OFF unless -rbgpuagdc AND
// rbgpu-agdc one-shot. No IOFramebuffer takeover and no DCN register writes.
// Runtime superclass/vtables avoid a system-KC static dependency (2qy).
#include "rbgpu_agdc.hpp"
#include "rbgpu_agdc_lookup.hpp"
#include "RembrandtGPUPeer.hpp"
#include "rb_agdc.h"
#include "rb_agdc_ext.h"   /* 3bnd-cq: -rbgpuagdcext capability list (pure) */
#include "rb_pipetry.h"    /* 3bnd-fe: one-shot rbgpu-pipetry */
#include "rb_otg.h"
#include "rb_wrangler.h"   /* 3bnd-ck: AppleGPUWrangler reply recorder (pure logic) */
#include <Headers/kern_util.hpp>
#include <IOKit/IOLib.h>
#include <libkern/c++/OSSymbol.h>
#include <libkern/c++/OSDictionary.h>
#include <kern/clock.h>

// 3bnd-ck: publish requests are a bit set (RembrandtGPUPeer.cpp); the blob publisher
// runs on the refresh thread only (kern_start.cpp rbgpu_pub_run).
extern void rbgpu_pub_request(uint32_t id);
bool rbgpu_publish_blob(const char *key, const void *bytes, uint32_t len);

namespace {
constexpr size_t objectSize=0x110, tableBytes=0x8b8, metaTableBytes=0xe8;
constexpr uintptr_t kextFloor=0xffffff7f80000000ULL;
const char className[]="RembrandtGPUAGDC";
alignas(16) uint64_t metaStorage[16];
alignas(16) uintptr_t table[tableBytes/8], metaTable[metaTableBytes/8];
const OSMetaClass *superMeta;
IOService *service, *framebuffer;
IONotifier *wranglerNote;
// 2t8: the late path's own trigger. See fbArrived.
IONotifier *fbNote;

IOPCIDevice *pci;
thread_call_t work;
// 2s9: a SECOND thread_call, for the timing re-sample alone. It cannot reuse
// `work`, whose body returns immediately once `finished` is set - and must
// not, because `run()` is the registration path that boots 164-168 measured
// and rule 16 forbids putting a new suspect on it.
thread_call_t resample;
bool armed, finished;
// 2rz: the matched-notification trigger 2rx landed is OFF by default, because
// boot 164 measured what winning the AGDC gate costs. Boot 163 and boot 164
// ran BYTE-IDENTICAL boot-args; the only difference was this trigger, and 164
// published early (`agdc 0x1000004ad /RembrandtGPUAGDC` in the wrangler's own
// dump) with every one of 163's AGDC errors GONE - no "Unable to get AGDC
// information", no "Unable to acquire map", no "no display pipes are present"
// - and then wedged the desktop with no panic and no log. 163, late and
// refused, had a working accelerated desktop. docs/RULES.md pre-stated this exact
// hazard: past the gate IOPresentment needs
// IOPresentmentBindIOAccelSurfaceToResource and SetPlaneState, and
// IONDRVFramebuffer implements NEITHER. So the gate is not the finish line -
// opening it is what hangs the machine, and that is now MEASURED rather than
// feared. `-rbgpuagdcearly` re-arms it for a deliberate experiment.
bool early;
// 2sc: off by default. Answering the other four extended-capability types is
// a CLAIM about hardware we do not program, and three of the four carry a
// substituted field (rb_agdc.h names each one), so the default configuration
// keeps answering the scaler alone - byte-for-byte what boots 165-169 did.
bool extcapAll;
// 3bnd-cq: -rbgpuagdcext, OFF by default. With it, the 0x980 reply lists every
// AMDRadeonX6000_AmdRadeonFramebuffer on this GPU, not only the panel
// (rb_agdc_ext.h). The list is rebuilt in vendor(), which is a user-client
// call and not a DAL hook. Its objects are RETAINED until the next rebuild:
// Apple turns each pointer into a registry ID inside the same call, so the
// retain is what keeps each object alive until then. Nothing here is released
// at unload; the kext is never unloaded (rule: no kmutil unload of the stack).
bool extMode;
volatile UInt32 extBusy;
rb_agdc_fb_t extList[RB_AGDC_EXT_MAX];
unsigned extN;
volatile UInt32 extListed;   // 1 + extN; the 0x711 index check reads it
volatile uint32_t agdcCapCalls;
volatile uint32_t agdcExtReq;
volatile uint32_t agdcExtOnPub;
static inline bool extActive() {
    return rb_pipetry_agdcext(extMode ? 1 : 0, rbgpu_pipetry_active() ? 1 : 0) != 0;
}
// 2rx: run() may now be entered from THREE places (the wrangler notification,
// rbgpu_agdc_load and the framebuffer hook) where the restored tree had one
// live site, because `work` used to be NULL at load time. thread_call_enter on
// a call that is already executing requeues it, so two run() bodies could
// overlap - and run() does preModLoad/postModLoad, whose _sStalledClassesLock
// is taken by the first and released only by the second (2qx). Two overlapping
// bodies is therefore a candidate for a boot that hangs with no panic and no
// note. One claim, released only when we intend to be re-entered.
volatile UInt32 inRun;
unsigned retries;
using Ctor=void (*)(void *,const OSMetaClass *);
using Dtor=void (*)(void *);
using McCtor=void (*)(void *,const char *,const OSMetaClass *,unsigned);
using Pre=void *(*)(const char *);
using Post=int (*)(void *);
using Filter=IOReturn (*)(void *,unsigned,unsigned,void *,unsigned long,
                         void *,unsigned long *,void *);
Ctor ctor;
Dtor dtor;
// 2rd: the boot framebuffer's own timing, for attribute 0x921. Set from
// processNDRV once IONDRVSupport is up; NULL until then, and the bridge
// refuses 0x921 rather than inventing a reply while it is NULL.
RbNdrvCurrentMode ndrvCurrentMode;
RbNdrvTimingInfo  ndrvTimingInfo;
// 2rh: the timing is sampled ONCE, on our own thread_call, before the service
// is started - never from the vendor callback. See sampleTiming().
uint8_t timingCache[RB_AGDC_TIMING_SIZE];
bool    timingValid;
McCtor mcCtor;
Pre pre;
Post post;
Filter originalFilter;

// 3bnd-ck: the AppleGPUWrangler reply recorder. wrWant is set at plugin start
// (-rbgpudalbind and not -rbgpunowranglerlog). wrOn is set only once the route on
// filtered_doDeviceAttribute is in place. The state is written by the hook under a
// try-lock and a seqlock (rb_wrangler.h) and published from the refresh thread.
rb_wr_state_t wr;
uint32_t wrBlob[RB_WR_BLOB_DW];
bool wrWant=false, wrOn=false;

void refuse(unsigned code,const char *reason) {
    rbgpu_diag_set_num("agdc_error",code);
    rbgpu_diag_set_str("agdc_say",reason);
    rbgpu_log("2ra: AGDC refusal %u: %s",code,reason);
}

const OSMetaClass *ourMeta() {
    return reinterpret_cast<const OSMetaClass *>(metaStorage);
}
const OSMetaClass *getMeta(const void *) { return ourMeta(); }
void destroy(void *p) { dtor(p); }
void deleteObject(void *p) { destroy(p); IOFree(p,objectSize); }
OSObject *allocate(const void *) {
    // This experimental class has one pinned instance, no personality.
    if (service) return nullptr;
    void *p=IOMallocZero(objectSize);
    if (!p) return nullptr;
    ctor(p,ourMeta());
    *static_cast<uintptr_t **>(p)=table+2;
    ourMeta()->instanceConstructed(); // compiler-generated constructors do this
    return reinterpret_cast<OSObject *>(p);
}

// IOTimingInformation: appleTimingID, flags, then the detailed union. The
// V2 body therefore begins at +0x08 and is RB_AGDC_TIMING_SIZE bytes.
// kIODetailedTimingValid is quoted as a local constant rather than included,
// so this adds no import and the 2oz trap stays shut (2q4's rule).
constexpr uint32_t kRbDetailedTimingValid=0x80000000u;
constexpr size_t   kRbTimingDetailOff=0x08;
constexpr size_t   kRbTimingInfoSize=kRbTimingDetailOff+RB_AGDC_TIMING_SIZE;

// 2rh: SAMPLE the current mode's V2 timing into timingCache. Runs on our own
// thread_call, once, BEFORE service->start() publishes the bridge - never from
// the vendor callback.
//
// 2rh proposed a lock-order inversion here and 2ri MEASURED IT FALSE. Neither
// getter takes a lock: getCurrentDisplayMode is 34 bytes, two loads from
// this->0x1e8/0x1ec and two stores, with no call at all; and
// getTimingInfoForDisplayMode goes through _doStatus (0x15001610), which takes
// no lock, never blocks, and on the un-gated path merely logs Apple's own
// "%s::_doStatus(%d) not gated\n" via OSReportWithBacktrace and then performs
// the call anyway - EVERY path falls through to it. So this code could not
// have deadlocked, and the frozen panel was NOT caused by it: boot 156 froze
// the same way with agdc_started=1, before any of this existed.
//
// Sampling once off the callback is still right, and for a measured reason:
// the vendor callback runs on WindowServer's thread, which is not the
// IOGraphics gate, so calling from there earned an OSReportWithBacktrace on
// EVERY 0x921/0x711 query. Once, on our own thread, costs one.
//
// A failure here leaves timingValid false, and 0x921/0x711 then REFUSE rather
// than zero-fill (2rd: IOPresentment validates no timing field, so a zero
// reply would pass and poison its capability cache).
// 2rn: boot 160 showed the bridge publishing AFTER WindowServer had already
// asked IOPresentment for the AGDC, so "when" is now part of the evidence.
// mach_absolute_time() is ticks since boot, so this is uptime in ms and can be
// compared directly against the log's own timestamps.
static uint64_t rbgpuAgdcUptimeMs() {
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000000ull;
}

// 2rx (restores 2rp part 1, which 2rq kept and 2rs reverted wholesale):
// returns an agdc_tim_err code, 0 = the NDRV supplied a valid timing. Every
// failure code RETURNS instead of giving up, so the OTG0 fallback gets a turn
// after ANY of them - including 7, "no framebuffer", which is now the NORMAL
// case because the publish no longer waits for the framebuffer to exist.
int sampleTimingNdrv() {
    if (!ndrvCurrentMode || !ndrvTimingInfo) return 6;   // getters unresolved
    if (!framebuffer) return 7;                          // no framebuffer yet
    // 2t9: THESE TWO POINTERS ARE IONDRVFramebuffer METHODS, and they are
    // called with `framebuffer` as `this`. Until 2t8 that was safe by
    // construction - the only caller was 2pa's route on
    // IONDRVFramebuffer::enableController, so `framebuffer` could not be
    // anything else. 2t8 added an RBAMDFramebuffer notification and made it
    // reachable with OUR object as `this`, which PANICKED two boots:
    // getTimingInfoForDisplayMode dispatches virtually through `this`, our
    // vtable has nothing at that slot, and RIP came out 0 inside the inlined
    // sampleTimingNdrv (`sampleTiming + 0xcf`, boots 176/177).
    //
    // Returning non-zero is exactly right rather than merely safe:
    // sampleTiming() already falls through to sampleTimingOtg() when the NDRV
    // path fails, and OTG reads the panel's timing out of BAR5 with no object
    // at all (2rn) - so this is the correct source for our framebuffer, not a
    // degraded one.
    if (!framebuffer->getMetaClass() ||
        !framebuffer->getMetaClass()->getClassName() ||
        strcmp(framebuffer->getMetaClass()->getClassName(),"IONDRVFramebuffer"))
        return 8;                                        // not an NDRV object
    uint8_t scratch[kRbTimingInfoSize];
    int32_t mode=0, depth=0;
    if (ndrvCurrentMode(framebuffer,&mode,&depth)!=kIOReturnSuccess) return 1;
    rbgpu_diag_set_num("agdc_tim_mode",static_cast<uint64_t>(mode));
    for (size_t i=0;i<kRbTimingInfoSize;i++) scratch[i]=0;
    if (ndrvTimingInfo(framebuffer,mode,scratch)!=kIOReturnSuccess) return 2;
    uint32_t flags=0;
    for (unsigned i=0;i<4;i++) flags|=static_cast<uint32_t>(scratch[4+i])<<(8*i);
    rbgpu_diag_set_num("agdc_tim_flags",flags);
    // Rule 13/14: the struct is only meaningful when the driver says the
    // detailed timing is filled in. Refuse rather than ship whatever was there.
    // 2rm: boot 159's measured case. The NDRV answered, and what it answered
    // is "I have no detailed timing" - so the caller falls back to OTG0.
    if (!(flags & kRbDetailedTimingValid)) return 3;
    const uint8_t *v2=scratch+kRbTimingDetailOff;
    // Field offsets are Apple's own, named in rb_agdc.h from the CFNumber keys
    // IOPresentment publishes them under; all five are reported so a boot says
    // what timing was handed over and, on a refusal, exactly what was refused.
    const uint32_t hactive=rb_agdc_get32(v2+RB_AGDC_V2_HACTIVE);
    const uint32_t vactive=rb_agdc_get32(v2+RB_AGDC_V2_VACTIVE);
    const uint32_t hblank =rb_agdc_get32(v2+RB_AGDC_V2_HBLANKING);
    const uint32_t vblank =rb_agdc_get32(v2+RB_AGDC_V2_VBLANKING);
    const uint64_t clock  =rb_agdc_get64(v2+RB_AGDC_V2_PIXELCLOCK);
    rbgpu_diag_set_num("agdc_tim_h",hactive);
    rbgpu_diag_set_num("agdc_tim_v",vactive);
    rbgpu_diag_set_num("agdc_tim_hblank",hblank);
    rbgpu_diag_set_num("agdc_tim_vblank",vblank);
    rbgpu_diag_set_num("agdc_tim_clk",clock);
    if (!hactive || !vactive) return 4;
    // 2rg: __gatherCapabilities computes refresh = pixelClock / (hTotal*vTotal)
    // and publishes it as RefreshTime/Min/MaxRefreshTime. A zero clock passes
    // its > 0.0f guard and yields 0.0 Hz, so rb_agdc_link_config refuses it;
    // report the millihertz this boot's timing would produce either way, so the
    // capture says whether the number Apple will advertise is the panel's.
    const uint64_t total=static_cast<uint64_t>(hactive+hblank)*(vactive+vblank);
    rbgpu_diag_set_num("agdc_tim_mhz",total?(clock*1000ull)/total:0ull);
    if (!clock) return 5;
    for (size_t i=0;i<RB_AGDC_TIMING_SIZE;i++) timingCache[i]=v2[i];
    timingValid=true;
    rbgpu_diag_set_num("agdc_tim_cached",1);
    return 0;
}

// 2rx: the OTG0 fallback, reachable from EVERY NDRV failure. Read-only; it
// refuses rather than publishing a zero timing into Apple's capability cache.
void sampleTimingOtg() {
    // 2s1: do NOT spin on DCN MMIO during WindowServer's display bring-up.
    // The early path's own hazard is measured (2rz); 2ry then put a BAR5
    // mapping and an up-to-400 ms IODelay poll of OTG0 on it, and the boot
    // that ran that combination blocked inside the FIRST
    // CGXConstructVirtualFramebuffer pass - earlier than any previous failure
    // here, and earlier than boot 164's frozen panel. That is 2rq's
    // unexcluded suspect ("the up-to-400 ms IODelay spin during early
    // matching") arriving on a path where boot 164 could not reach it,
    // because the sampler was then bound only from processNDRV.
    // So the two variables stay separate: the early trigger publishes with NO
    // timing (agdc_tim_err 7, exactly what boot 164 did and still got past the
    // gate), and the OTG sample belongs to the late, framebuffer-triggered
    // path that boot 165 measured clean. A future -rbgpuagdcearly experiment
    // then tests ONE thing.
    if (early && !framebuffer) {
        rbgpu_diag_set_num("agdc_otg_src",3);   // 3 = declined, early path
        return;
    }
    struct rb_otg_timing otg;
    for (size_t i=0;i<sizeof otg;i++) reinterpret_cast<uint8_t *>(&otg)[i]=0;
    if (!rbgpu_agdc_sample_otg(pci,&otg)) { rbgpu_diag_set_num("agdc_otg_src",1); return; }
    rbgpu_diag_set_num("agdc_otg_src",2);
    // Publish the raw registers before converting: a refusal below must
    // say what it refused (rule 19), and these eight words are the whole
    // input, so a capture of them is a capture of the hardware.
    rbgpu_diag_set_num("agdc_otg_htot",otg.h_total);
    rbgpu_diag_set_num("agdc_otg_hbse",otg.h_blank_start_end);
    rbgpu_diag_set_num("agdc_otg_hsa", otg.h_sync_a);
    rbgpu_diag_set_num("agdc_otg_vtot",otg.v_total);
    rbgpu_diag_set_num("agdc_otg_vbse",otg.v_blank_start_end);
    rbgpu_diag_set_num("agdc_otg_vsa", otg.v_sync_a);
    rbgpu_diag_set_num("agdc_otg_mhz", otg.refresh_mhz);
    uint8_t otg_v2[RB_V2_SIZE];
    int orc=rb_otg_to_v2(&otg,otg_v2,sizeof otg_v2);
    rbgpu_diag_set_num("agdc_otg_ret",static_cast<uint64_t>(-orc));
    if (orc!=RB_OTG_OK) return;        // refuses, never zero-fills
    for (size_t i=0;i<RB_AGDC_TIMING_SIZE;i++) timingCache[i]=otg_v2[i];
    timingValid=true;
    rbgpu_diag_set_num("agdc_tim_h",rb_agdc_get32(otg_v2+RB_AGDC_V2_HACTIVE));
    rbgpu_diag_set_num("agdc_tim_v",rb_agdc_get32(otg_v2+RB_AGDC_V2_VACTIVE));
    rbgpu_diag_set_num("agdc_tim_clk",rb_agdc_get64(otg_v2+RB_AGDC_V2_PIXELCLOCK));
    rbgpu_diag_set_num("agdc_tim_mhz",otg.refresh_mhz);
    rbgpu_diag_set_num("agdc_tim_err",0);
    rbgpu_diag_set_num("agdc_tim_cached",2);   // 2 = from OTG0, 1 = NDRV
}

// 2rx: the orchestrator. agdc_tim_ndrv_err keeps the NDRV's own verdict
// visible even when OTG0 then succeeds and agdc_tim_err reads 0 - without it
// this fix would hide which source the published timing came from.
void sampleTiming() {
    const int ndrv=sampleTimingNdrv();
    rbgpu_diag_set_num("agdc_tim_ndrv_err",static_cast<uint64_t>(ndrv));
    rbgpu_diag_set_num("agdc_tim_err",static_cast<uint64_t>(ndrv));
    if (!ndrv) return;
    sampleTimingOtg();
}

// 3bnd-cq: the exact class. A subclass is not listed (rule: list what Apple's
// AGDC lists, nothing it has not been asked about).
const char extClass[]="AMDRadeonX6000_AmdRadeonFramebuffer";

void extRelease() {
    for (unsigned i=0;i<extN;i++) {
        if (extList[i].ptr)
            reinterpret_cast<IOService *>(extList[i].ptr)->release();
        extList[i].id=0;
        extList[i].ptr=0;
    }
    extN=0;
}

// 3bnd-cq: "the same GPU" = our IOPCIDevice is one of the first eight providers.
bool extOnThisGpu(IOService *s) {
    IOService *p=s->getProvider();
    for (unsigned hop=0;p && hop<8;hop++) {
        if (p==pci) return true;
        p=p->getProvider();
    }
    return false;
}

// 3bnd-cq: rebuild the extra framebuffers for the 0x980 reply. Returns false when
// another rebuild holds the list; the caller then lists the panel alone and does
// not read the list. A list over RB_AGDC_EXT_MAX is refused whole (the panel
// alone), never cut short: a partial list would be a claim about the rest.
bool extRebuild() {
    if (!OSCompareAndSwap(0,1,&extBusy)) {
        rbgpu_diag_inc("agdc_ext_busy");
        return false;
    }
    extRelease();
    rbgpu_diag_inc("agdc_ext_calls");
    bool overflow=false;
    uint32_t seen=0;
    if (pci && framebuffer) {
        OSDictionary *m=IOService::serviceMatching(extClass);
        OSIterator *it=m ? IOService::getMatchingServices(m) : nullptr;
        if (m) m->release();
        if (it) {
            while (OSObject *o=it->getNextObject()) {
                IOService *s=OSDynamicCast(IOService,o);
                const OSMetaClass *mc=s ? s->getMetaClass() : nullptr;
                if (!mc || !mc->getClassName() || strcmp(mc->getClassName(),extClass))
                    continue;
                if (s==framebuffer || s->isInactive() || !extOnThisGpu(s))
                    continue;
                seen++;
                bool dup=false;
                for (unsigned i=0;i<extN && !dup;i++)
                    dup=extList[i].ptr==reinterpret_cast<uint64_t>(s);
                if (dup) continue;
                if (extN>=RB_AGDC_EXT_MAX) { overflow=true; break; }
                s->retain();
                extList[extN].id=s->getRegistryEntryID();
                extList[extN].ptr=reinterpret_cast<uint64_t>(s);
                extN++;
            }
            it->release();
        }
    }
    if (overflow) extRelease();
    rbgpu_diag_set_num("agdc_ext_seen",seen);
    rbgpu_diag_set_num("agdc_ext_overflow",overflow ? 1u : 0u);
    extListed=1u+extN;
    rbgpu_diag_set_num("agdc_ext_count",extListed);
    /* 3bnd-dz: extBusy stays set on success. The caller reads extList and then clears it,
     * so a concurrent rebuild cannot release the pointers mid-read. */
    return true;
}

// 3bnd-cq: the 0x980 reply in -rbgpuagdcext. A busy rebuild lists the panel
// alone (n = 0), which is exactly what the default reply says.
int extCapReply(void *out,unsigned long *outSize) {
    const bool built=extRebuild();
    const unsigned n=built ? extN : 0u;
    const int r=rb_agdc_capability_ext(out,outSize ? *outSize : 0,
        reinterpret_cast<uint64_t>(pci),reinterpret_cast<uint64_t>(framebuffer),
        extList,n);
    if (built) extBusy=0;   /* 3bnd-dz: released only after the list has been read */
    return r<0 ? RB_AGDC_BAD_ARGUMENT : 0;
}

IOReturn vendor(void *,unsigned attr,unsigned long *,unsigned long inSize,
                unsigned long *out,unsigned long *outSize,void *) {
    rbgpu_diag_set_num("agdc_vendor_attr",attr);
    rbgpu_diag_set_num("agdc_vendor_in",inSize);
    rbgpu_diag_set_num("agdc_vendor_out",outSize ? *outSize : 0);
    if (attr==1) rbgpu_diag_inc("agdc_vendor_calls");
    if (attr==0x980) { agdcCapCalls++; rbgpu_diag_inc("agdc_cap_calls"); }
    if (attr==0x921) rbgpu_diag_inc("agdc_link_calls");
    if (attr==0x711) {
        rbgpu_diag_inc("agdc_extcap_calls");
        // 2rf: IOPresentment passes ONE buffer as both input and output, so
        // the type it asked for should be readable here, exactly as Apple's
        // own handler reads it. Publish it: if this is always 0 the kernel
        // handed us a separate zeroed output copy and every type would be
        // refused for that reason and not because it is unimplemented.
        // 2ri, rule 19: a NULL check is not a pointer check. The type lives at
        // +0x04, so reading it needs EIGHT bytes of output buffer, and until
        // now this read only tested `out` - an out-of-bounds kernel read for
        // any caller passing a shorter one.
        if (out && outSize && *outSize >= 8) {
            const uint32_t ty=rb_agdc_get32(
                                  reinterpret_cast<const uint8_t *>(out)+4);
            rbgpu_diag_set_num("agdc_extcap_type",ty);
            // 2sc: the gate. Refuse the four new types exactly as before unless
            // the boot asked for them, and publish WHICH type was gated so an
            // unchanged capture cannot be mistaken for the arg not being read.
            if (!extcapAll && ty!=0x10) {
                rbgpu_diag_set_num("agdc_extcap_gated",ty);
                rbgpu_diag_inc("agdc_extcap_gated_n");
                rbgpu_diag_set_num("agdc_vendor_unsupported",attr);
                return kIOReturnUnsupported;
            }
        } else {
            rbgpu_diag_set_num("agdc_extcap_type_short",outSize ? *outSize : 0);
        }
    }
    // 2rh: the cache, never a hardware sample or framebuffer call on
    // WindowServer's external-method thread. 2ri exonerated the NDRV getters
    // as the proposed deadlock, but they still report an ungated call here.
    const void *v2=((attr==0x921 || attr==0x711) && timingValid)
                   ? static_cast<const void *>(timingCache) : nullptr;
    // KERNEL pointers, not registry IDs. Apple's filtered 0x980 handler
    // still converts these before copying anything to userspace.
    // 3bnd-cq: -rbgpuagdcext lists the whole GPU in 0x980 and accepts a 0x711
    // index that names a listed entry. Default: the panel alone, index 0 only.
    const bool extOn=extActive();
    if (extOn && !agdcExtOnPub) { agdcExtOnPub=1u; rbgpu_diag_set_num("agdc_ext_on",1); }
    const int result=(extOn && attr==0x980)
        ? extCapReply(out,outSize)
        : rb_agdc_reply_n(attr,inSize,out,outSize,
              reinterpret_cast<uint64_t>(pci),reinterpret_cast<uint64_t>(framebuffer),v2,
              extOn ? static_cast<unsigned>(extListed) : 1u);
    if (attr==0x921) rbgpu_diag_set_num("agdc_link_result",
                                        static_cast<uint64_t>(result));
    if (attr==0x711) {
        rbgpu_diag_set_num("agdc_extcap_result",static_cast<uint64_t>(result));
        // 3bnd-cq: which non-zero index was asked for, and whether it was
        // answered. Index 0 is the panel and is not counted here.
        if (extOn && out && outSize && *outSize>=1) {
            const uint8_t k=reinterpret_cast<const uint8_t *>(out)[0];
            if (k) {
                agdcExtReq++;
                rbgpu_diag_inc("agdc_ext_req");
                rbgpu_diag_set_num("agdc_ext_last_fb",k);
                rbgpu_diag_set_num("agdc_ext_last_ok",result==0 ? 1u : 0u);
            }
        }
        if (result==0) rbgpu_diag_inc("agdc_extcap_answered");
        // 2v9: ONE KEY PER TYPE, because a last-wins key cannot express a
        // per-entry fact (rule 14) - `agdc_extcap_answered 0xf` says fifteen
        // calls were answered and NOT which fifteen, and the whole
        // display-pipe chain hangs on exactly one of them.
        //
        // 2v9 read that chain to its end: IOPTransaction::Submit fails at its
        // first step, silently, iff IOPresentment's plane count is 0; that
        // count is CFArrayGetCount(caps["DeviceArray"]); DeviceArray is NULL
        // iff CreatePlaneDictionary (0x7ff812e9aca4) is, which happens iff
        // caps->0x434 != 1; and 0x434 is set by one instruction
        // (0x7ff812e97b13) only when THIS query, with type 0x10, returns
        // IOReturn 0, a non-zero out-length and a non-zero count.
        //
        // So publish, per type, everything that gate reads:
        //   bits  7..0   our return, as a signed byte
        //   bits 15..8   the count we wrote at +0x08
        //   bits 23..16  the framebuffer index byte we were handed at +0x00,
        //                which rb_agdc_extcap refuses unless it is 0 and
        //                which IOPresentment seeds from (caps->0x20)->0x50
        //   bits 47..32  the out-length, which 0x7ff812e97a72 fails on if 0
        // A type that is never asked for leaves its key absent, and absence
        // here is informative because agdc_extcap_calls counts the asks.
        if (out && outSize && *outSize >= RB_AGDC_EXTCAP_ENTRY_OFF) {
            const uint8_t *q=reinterpret_cast<const uint8_t *>(out);
            const uint32_t ty=rb_agdc_get32(q+4);
            const char *key=nullptr;
            switch (ty) {
            case RB_AGDC_CAP_CSC:     key="agdc_ec_csc";     break;
            case RB_AGDC_CAP_GAMMA:   key="agdc_ec_gamma";   break;
            case RB_AGDC_CAP_DEGAMMA: key="agdc_ec_degamma"; break;
            case RB_AGDC_CAP_SCALER:  key="agdc_ec_scaler";  break;
            case RB_AGDC_CAP_CURSOR:  key="agdc_ec_cursor";  break;
            default: break;
            }
            if (key) {
                const uint64_t v=
                    (static_cast<uint64_t>(*outSize & 0xffffu) << 32) |
                    (static_cast<uint64_t>(q[0]) << 16) |
                    (static_cast<uint64_t>(
                        rb_agdc_get32(q+RB_AGDC_EXTCAP_COUNT_OFF) & 0xffu) << 8) |
                    static_cast<uint64_t>(static_cast<uint8_t>(result));
                rbgpu_diag_set_num(key,v);
            }
        }
        // 2v0: PROVENANCE THAT SURVIVES A WEDGE. Boot 180 ran the two-entry
        // gamma build and its capture died at `kmutil showloaded`, so nothing
        // on disk said which plugin was loaded - rule 15's check had no input,
        // and the boot's AGDC numbers could not be attributed to the build
        // they were meant to test. These two keys are read straight back out
        // of the reply we just wrote, so NVRAM alone identifies the gamma
        // shape: the published entry count and the second entry's element
        // count, which is the field 2u7 measured CoreDisplay refusing on.
        if (out && outSize
            && *outSize >= RB_AGDC_EXTCAP_ENTRY_OFF
                           + 2u*RB_AGDC_EXTCAP_ENTRY_SZ
            && result==0
            && rb_agdc_get32(reinterpret_cast<const uint8_t *>(out)+4)
               == RB_AGDC_CAP_GAMMA) {
            const uint8_t *q=reinterpret_cast<const uint8_t *>(out);
            rbgpu_diag_set_num("agdc_gamma_entries",
                rb_agdc_get32(q+RB_AGDC_EXTCAP_COUNT_OFF));
            // 2v5: entry ONE's +0x28 is the field under test - IOPresentment
            // publishes it as `MaximumSize` and CoreDisplay refuses a zero.
            // 2v0 published entry 2's and that was the wrong entry (entry 2's
            // Type is 1, a bit GammaChannelTableEntryCountAndType does not
            // accept, so it is skipped), which is exactly how boot 181 looked
            // armed while the value Apple reads stayed 0. Publish both.
            rbgpu_diag_set_num("agdc_gamma_elems1",
                rb_agdc_get32(q+RB_AGDC_EXTCAP_ENTRY_OFF+0x28));
            rbgpu_diag_set_num("agdc_gamma_elems2",
                rb_agdc_get32(q+RB_AGDC_EXTCAP_ENTRY_OFF
                                +RB_AGDC_EXTCAP_ENTRY_SZ+0x28));
        }
    }
    if (result==RB_AGDC_UNSUPPORTED) {
        rbgpu_diag_set_num("agdc_vendor_unsupported",attr);
        return kIOReturnUnsupported;
    }
    return result==0 ? kIOReturnSuccess : kIOReturnBadArgument;
}

// 3bnd-ck: one capture of the reply Apple's filter just wrote. Runs in the hook, so it
// only takes the try-lock, copies at most the caller's capacity and the slot maximum
// from `out` (a kernel pointer, checked), and requests the publish. Never waits.
void wrangler_capture(int slot,unsigned api,unsigned long inSize,void *out,
                      unsigned long cap,unsigned long *outSize,IOReturn rc) {
    if (!rb_wr_begin(&wr))
        return;
    const uint64_t len=outSize ? *outSize : 0;
    const uint64_t p=reinterpret_cast<uintptr_t>(out);
    uint32_t cut=0, copied=0, badptr=0;
    const uint32_t n=rb_wr_copy_len(len,cap,slot,&cut);
    if (n) {
        if (rb_wr_ptr_ok(p,n)) {
            memcpy(wr.bytes[slot],out,n);
            copied=n;
        } else {
            badptr=1;
        }
    }
    rb_wr_commit(&wr,slot,static_cast<uint32_t>(rc),api,static_cast<uint32_t>(inSize),
                 static_cast<uint32_t>(cap),static_cast<uint32_t>(len),copied,cut,badptr,
                 static_cast<uint32_t>(p>>32));
    rb_wr_end(&wr);
    rbgpu_pub_request(RB_WR_PUB_BIT);   /* 3bnd-af: the refresh publishes; never here */
}

IOReturn filter(void *self,unsigned api,unsigned attr,void *in,
                unsigned long inSize,void *out,unsigned long *outSize,void *state) {
    // 3bnd-ck: the recorder reads the caller's capacity BEFORE Apple writes *outSize.
    const int wslot=wrOn ? rb_wr_slot_of(attr) : -1;
    const unsigned long wcap=(wslot>=0 && outSize) ? *outSize : 0;
    if (wrOn) rb_wr_call(&wr);
    // Attribute 1 normally enters the global AGDCPlugin table. Only this
    // service answers it locally. ALL other services/attributes use Apple.
    // newUserClient and authorizeTask remain Apple's unchanged code.
    if (self==service && service) {
        rbgpu_diag_set_num("agdc_last_attr",attr);
        rbgpu_diag_set_num("agdc_last_api",api);
        if (api==3 && attr==1) rbgpu_diag_inc("agdc_user_vendor");
        if (api==3 && attr==0x980) rbgpu_diag_inc("agdc_user_cap");
    }
    const bool mine=self==service && service;
    const auto capacity=mine && outSize ? *outSize : 0;
    const IOReturn result=mine && attr==1 && (api==0 || api==2 || api==3)
        ? vendor(self,attr,static_cast<unsigned long *>(in),inSize,
                      static_cast<unsigned long *>(out),outSize,nullptr)
        : originalFilter(self,api,attr,in,inSize,out,outSize,state);
    if (wslot>=0)
        wrangler_capture(wslot,api,inSize,out,wcap,outSize,result);
    if (mine) {
        // Record AFTER Apple's filter as well: a request can fail there
        // without ever reaching our vendor callback. No buffers/pointers logged.
        rbgpu_diag_set_num("agdc_last_ret",static_cast<uint32_t>(result));
        if (attr==0x921) {
            rbgpu_diag_inc("agdc_logical_calls");
            rbgpu_diag_set_num("agdc_logical_in",inSize);
            rbgpu_diag_set_num("agdc_logical_out",capacity);
            rbgpu_diag_set_num("agdc_logical_ret",static_cast<uint32_t>(result));
        }
        if (result!=kIOReturnSuccess) {
            rbgpu_diag_inc("agdc_failed_calls");
            rbgpu_diag_set_num("agdc_failed_attr",attr);
            rbgpu_diag_set_num("agdc_failed_ret",static_cast<uint32_t>(result));
        }
    }
    return result;
}

uintptr_t solve(KernelPatcher &p,size_t id,const char *name,
                mach_vm_address_t base=0,size_t size=0,const char *key=nullptr) {
    uintptr_t raw=0;
    auto a=rb_agdc_lookup(p,id,name,static_cast<uintptr_t>(base),size,&raw);
    if (key) rbgpu_diag_set_num(key,raw);
    if (p.getError()!=KernelPatcher::Error::NoError || a<kextFloor) {
        p.clearError(); rbgpu_log("2rb: unresolved/refused %s (raw %p, base %p, size %#lx)",
            name,reinterpret_cast<void *>(raw),reinterpret_cast<void *>(base),size);
        return 0;
    }
    return a;
}

// 2rr: find the PCI device without touching anything mid-start. Our own peer
// matches IOPCIMatch 0x16811002 on IOPCIDevice, so a peer IN THE REGISTRY is
// proof its start() already returned - which is the fact 2rp assumed while
// publishing from inside that same start(). This runs on a thread_call, so
// there is no matching thread to contend with.
bool resolvePci() {
    if (pci) return true;
    auto matching=IOService::serviceMatching("RembrandtGPUPeer");
    if (!matching) { rbgpu_diag_set_num("agdc_pci_err",1); return false; }
    IOService *peer=IOService::copyMatchingService(matching);
    matching->release();
    if (!peer) { rbgpu_diag_set_num("agdc_pci_err",2); return false; }
    auto dev=OSDynamicCast(IOPCIDevice,peer->getProvider());
    const bool ok=dev && dev->configRead16(kIOPCIConfigVendorID)==0x1002 &&
                  dev->configRead16(kIOPCIConfigDeviceID)==0x1681;
    if (ok) { pci=dev; pci->retain(); rbgpu_diag_set_num("agdc_pci_seen",2); }
    else      rbgpu_diag_set_num("agdc_pci_err",3);
    peer->release();
    return ok;
}

// 2rr: the trigger. gIOMatchedNotification fires only once a service has
// matched AND started, on IOKit's notification thread - not inside anybody's
// start(). AppleGPUWrangler is the service to wait for because its arrival IS
// the readiness condition run() otherwise polls for: the wrangler is itself an
// AppleGraphicsDeviceControl subclass (2r5), so AGDC's metaclass is registered
// by then, and AGDC::start's infinite waitForMatchingService (2rj) is already
// satisfied. 2rw measured why this matters: the framebuffer hook fires at
// +7072 ms and IOPresentment asks its AGDC question at +5452 ms, so a
// framebuffer-triggered publish can never win.
//
// THE HANDLER DOES TWO DIAG WRITES AND thread_call_enter, NOTHING ELSE. That
// is 2rq's lesson, and it matters because addMatchingNotification fires the
// handler SYNCHRONOUSLY for an already-matched service, so this can run on the
// kext-load thread that installed it. attach()/start() happen only in run(),
// on a thread_call, with our provider long since started.
// 2t8: the late path's trigger, and the fix for boot 175. 2pa's route on
// IONDRVFramebuffer::enableController was the ONLY way rbgpu_agdc_framebuffer
// was ever reached, so once our framebuffer won the panel the bridge sat at
// agdc_say "ARMED (late): waiting for the framebuffer" for the whole boot:
// zero RembrandtGPUAGDC instances, and `agdcinfo` reporting candidates 0 -
// which is NOT a verdict on the bridge (rule 14), only on its trigger.
//
// gIOMatchedNotification fires after the service has matched AND start()
// returned true, which is the same "the controller is up" point the old route
// sat at, so this is a trigger change and not a timing change.
//
// THE HANDLER CALLS rbgpu_agdc_framebuffer AND NOTHING ELSE - retains plus a
// thread_call_enter. That is 2rr's rule, and it matters here too, because
// addMatchingNotification fires the handler SYNCHRONOUSLY for a service that
// has already matched, so this can run on the thread that installed it.
bool fbArrived(void *,void *,IOService *svc,IONotifier *) {
    rbgpu_diag_set_num("agdc_fbnote_fired",1);
    rbgpu_diag_set_num("agdc_t_fbnote_ms",rbgpuAgdcUptimeMs());
    if (svc) rbgpu_agdc_framebuffer(svc);
    return true;
}

bool wranglerArrived(void *,void *,IOService *,IONotifier *) {
    rbgpu_diag_set_num("agdc_note_fired",1);
    rbgpu_diag_set_num("agdc_t_note_ms",rbgpuAgdcUptimeMs());
    // 2rz: belt and braces - without -rbgpuagdcearly the notification is never
    // installed, so this cannot fire; if it somehow does, it must not publish.
    if (early && work) thread_call_enter(work);
    return true;
}

// 2s9: boot 168 measured why the early path wedges, and it is OURS.
// sampleTiming() is called from exactly one place - the start path - and on
// the early path it runs BEFORE the framebuffer exists: sampleTimingNdrv()
// returns 7 ("no framebuffer yet") and sampleTimingOtg() declines outright
// (`early && !framebuffer`, 2s1's deliberate guard against spinning on DCN
// MMIO during WindowServer's bring-up). So `timingValid` stays false, and
// every getLinkConfig is REFUSED for the rest of the boot.
//
// Boot 168's own numbers: sampled at 6320 ms, framebuffer arrived at 7405 ms
// - 1085 ms later - agdc_tim_ndrv_err 7, agdc_otg_src 3 (declined), no
// agdc_tim_cached, no otg_* keys at all, and attribute 0x921 refused 4 times
// out of 6 vendor calls with kIOReturnUnsupported. Nothing re-sampled,
// because the framebuffer path ends in `thread_call_enter(work)` guarded by
// `!finished` and `finished` was set at 6320 ms.
//
// So: when the framebuffer finally arrives, sample again - on OUR OWN
// thread_call, which is 2rh's requirement (never from the vendor callback,
// never with an Apple lock of ours held) and which keeps 2ry's hazard off the
// NDRV matching path. By then `framebuffer` is set, so sampleTimingOtg() no
// longer declines and takes the late path boot 167 measured clean (otg_err 0,
// 931 polls, 111 ms).
//
// Every exit says something (rule 14), and agdc_resample_valid reports the
// enabling field itself rather than the fact that we ran (rule 20).
void resampleRun(thread_call_param_t,thread_call_param_t) {
    rbgpu_diag_set_num("agdc_t_resample_ms",rbgpuAgdcUptimeMs());
    if (timingValid) { rbgpu_diag_set_num("agdc_resample",2); return; }
    if (!framebuffer) { rbgpu_diag_set_num("agdc_resample",3); return; }
    sampleTiming();
    rbgpu_diag_set_num("agdc_resample",1);
    rbgpu_diag_set_num("agdc_resample_valid",timingValid ? 1u : 0u);
}

void run(thread_call_param_t,thread_call_param_t) {
    if (finished) return;
    // 2rx: exactly one thread may be inside this body. Released only where we
    // deliberately schedule another entry (the retry below); on every terminal
    // path it stays claimed, so nothing can ever run the registration twice.
    if (!OSCompareAndSwap(0,1,&inRun)) {
        rbgpu_diag_inc("agdc_run_reentry"); return;
    }
    // 2ro/2rw: the PCI device is the requirement, not the framebuffer - which
    // does not exist yet on the path that beats the deadline.
    if (!pci && !resolvePci()) {
        rbgpu_diag_set_num("agdc_wait_pci",1); inRun=0; return;
    }
    if (!armed) {
        rbgpu_diag_set_num("agdc_wait_load",1); inRun=0; return;
    }
    // Lookup certifies registration; a BSS metaclass at kext-load time does
    // not yet contain an OSSymbol at +0x18 (2qv/2qx).
    const OSSymbol *name=OSSymbol::withCStringNoCopy("AppleGraphicsDeviceControl");
    const OSMetaClass *registered=name ? OSMetaClass::getMetaClassWithName(name) : nullptr;
    if (name) name->release();
    auto matching=IOService::serviceMatching("AppleGPUWrangler");
    IOService *wrangler=matching ? IOService::copyMatchingService(matching) : nullptr;
    if (matching) matching->release();
    const bool ready=registered && registered==superMeta && wrangler;
    if (wrangler) wrangler->release();
    if (!ready) {
        rbgpu_diag_set_num("agdc_wait",++retries);
        if (retries<100) {
            uint64_t deadline; clock_interval_to_deadline(100,kMillisecondScale,&deadline);
            inRun=0;   // 2rx: we are asking to be re-entered, so unclaim first
            thread_call_enter_delayed(work,deadline);
        } else {
            finished=true; refuse(8,"superclass/wrangler not ready");
        }
        return;
    }
    finished=true;
    if (superMeta->getClassSize()!=objectSize ||
        superMeta->getSuperClass()!=&IOService::gMetaClass) {
        refuse(9,"superclass layout changed"); return;
    }

    // All preparation is finished before the stalled-class lock. postModLoad
    // MUST run even on a NULL preModLoad handle; no diagnostics in between.
    rbgpu_diag_set_num("agdc_stage",40);
    void *handle=pre("com.rembrandtgpu.plugin");
    mcCtor(metaStorage,className,superMeta,objectSize);
    const int result=post(handle);
    rbgpu_diag_set_num("agdc_stage",41);
    rbgpu_diag_set_num("agdc_mc_post",static_cast<uint32_t>(result));
    if (result || metaStorage[3]==reinterpret_cast<uint64_t>(className)) {
        refuse(10,"metaclass registration failed"); return;
    }
    metaStorage[0]=reinterpret_cast<uintptr_t>(metaTable+2);
    const char *actual=ourMeta()->getClassName();
    if (!actual || strcmp(actual,className)) {
        refuse(11,"metaclass name mismatch"); return;
    }
    rbgpu_diag_set_num("agdc_mc_ok",1);
    service=reinterpret_cast<IOService *>(allocate(nullptr));
    if (!service) { refuse(12,"allocation failed"); return; }
    if (!service->init()) {
        auto failed=service; service=nullptr; failed->release();
        refuse(13,"init failed"); return;
    }
    service->setName(className);
    // 2rk: AppleGraphicsDevicePolicy's personality is
    // IOProviderClass = AppleGraphicsDeviceControl, so it probes EVERY AGDC -
    // ours included - and its probe (0x13e0989a) matches with score 1000
    // unless the provider carries NeedsPolicyDriver as an OSBoolean whose
    // getValue() is FALSE. An ABSENT property therefore RECRUITS the policy
    // driver. Apple's own nested AGDC sets it false for exactly this reason
    // (0x13e0e800: setProperty(name,false) between attach() and start()).
    // We are a single-GPU APU with no gmux, so we opt out by default;
    // -rbgpuagdcpolicy leaves the property absent for an A/B test.
    const bool allowPolicy=checkKernelArgument("-rbgpuagdcpolicy");
    if (!allowPolicy && !service->setProperty("NeedsPolicyDriver",false)) {
        auto failed=service; service=nullptr; failed->release();
        refuse(16,"NeedsPolicyDriver publish failed"); return;
    }
    rbgpu_diag_set_num("agdc_policy_optout",allowPolicy ? 0u : 1u);
    if (!service->setProperty("IOUserClientClass","AppleGraphicsDeviceControlClient") ||
        !service->setProperty("RBGPUAGDCBridge",true) || !service->attach(pci)) {
        auto failed=service; service=nullptr; failed->release();
        refuse(14,"properties/attach failed"); return;
    }
    rbgpu_diag_set_num("agdc_pci_id",pci->getRegistryEntryID());
    // 2rx: NULL on the fast path - the whole point is to publish before the
    // framebuffer exists - so this is a guard, not decoration.
    if (framebuffer)
        rbgpu_diag_set_num("agdc_fb_id",framebuffer->getRegistryEntryID());
    // 2rh: sample the timing HERE - on this thread_call, with nothing of ours
    // registered yet and no Apple lock held by us - so the vendor callback
    // never has to call into IOFramebuffer. Must precede start(), because
    // AGDC::start registers the service and WindowServer can query at once.
    rbgpu_diag_set_num("agdc_t_presample_ms",rbgpuAgdcUptimeMs());
    sampleTiming();
    rbgpu_diag_set_num("agdc_t_sampled_ms",rbgpuAgdcUptimeMs());
    rbgpu_diag_set_num("agdc_start_enter",1);
    rbgpu_diag_set_num("agdc_stage",60);
    bool started=service->start(pci); // AGDC::start registers the service itself
    rbgpu_diag_set_num("agdc_t_started_ms",rbgpuAgdcUptimeMs());
    rbgpu_diag_set_num("agdc_stage",70);
    rbgpu_diag_set_num("agdc_started",started ? 1 : 0);
    // Retain the initial allocation for the boot, EVEN on start failure.
    // start() may have registered with another kext; freeing it repeated 2pk's panic.
    rbgpu_diag_set_str("agdc_say",started ? "PUBLISHED: verify IOPresentment in WindowServer"
                                        : "START FAILED: instance pinned; inspect log");
    if (!started) refuse(15,"start failed; instance pinned");
    rbgpu_log("2ra: per-GPU AGDC start=%d, registry id=0x%llx; no DCN writes",
              started,service->getRegistryEntryID());
}
} // namespace

// 3bnd-ck: the AppleGPUWrangler reply recorder. Armed at plugin start (kern_start init),
// before any kext callback, so the flag is settled when the AGDC kext loads.
void rbgpu_wrangler_arm(bool want) {
    wrWant=want;
    rb_wr_set_route(&wr, want ? RB_WR_ROUTE_WAIT : RB_WR_ROUTE_OFF);
}

// 3bnd-ck: the recorder's own route, used when the AGDC bridge is not armed (no
// -rbgpuagdc). The same function and RouteRequest the bridge would use (rule 3: one
// RouteRequest per function), the measured prologue 55 48 89 e5 41 57 41 56 (rule 2),
// and nothing else: no class, vtable or service is created. Called from the AGDC
// kext-load callback. AppleGPUWrangler is an AGDC subclass, so it is opened only after
// this kext has loaded (3bnd-ck: SystemKernelExtensions.kc, com.apple.AppleGraphicsDeviceControl).
void rbgpu_wrangler_load(KernelPatcher &p,size_t id,mach_vm_address_t base,size_t size) {
    if (!wrWant) {
        rb_wr_set_route(&wr,RB_WR_ROUTE_OFF);
        return;
    }
    static const char fname[]=
        "__ZN26AppleGraphicsDeviceControl26filtered_doDeviceAttributeENS_19agdc_filtered_api_tEjPmmS1_S1_P17AGDCClientState_t";
    const auto fn=solve(p,id,fname,base,size,"wr_fn");
    if (!fn) {
        rb_wr_set_route(&wr,RB_WR_ROUTE_NOSYM);
        rbgpu_log("3bnd-ck: filtered_doDeviceAttribute did not resolve; recorder not routed");
        return;
    }
    const uint8_t prologue[]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56};
    if (memcmp(reinterpret_cast<void *>(fn),prologue,sizeof prologue)) {
        rb_wr_set_route(&wr,RB_WR_ROUTE_PROLOGUE);
        rbgpu_log("3bnd-ck: prologue mismatch at filtered_doDeviceAttribute; recorder not routed");
        return;
    }
    KernelPatcher::RouteRequest route(fname,filter,originalFilter);
    if (!p.routeMultiple(id,&route,1,base,size)) {
        p.clearError();
        rb_wr_set_route(&wr,RB_WR_ROUTE_FAILED);
        rbgpu_log("3bnd-ck: routeMultiple refused on filtered_doDeviceAttribute; recorder not routed");
        return;
    }
    wrOn=true;
    rb_wr_set_route(&wr,RB_WR_ROUTE_ON);
    rbgpu_log("3bnd-ck: AppleGPUWrangler reply recorder ROUTED on filtered_doDeviceAttribute");
}

// 3bnd-ck: refresh thread only (kern_start rbgpu_pub_run). A torn copy publishes nothing.
void rbgpu_wrangler_publish(void) {
    const uint32_t n=rb_wr_snapshot(&wr,wrBlob,RB_WR_BLOB_DW);
    if (!n) {
        rbgpu_diag_set_num("wr_torn",1);
        return;
    }
    rbgpu_publish_blob("RBWrangler",wrBlob,n*(uint32_t)sizeof(uint32_t));
}

// 3bnd-ck: every refresh, so an empty blob is explained by these counters (rule 14).
void rbgpu_wrangler_diag(void) {
    rbgpu_diag_set_num("wr_route",    wr.route);
    rbgpu_diag_set_num("wr_calls",    wr.calls);
    rbgpu_diag_set_num("wr_dropped",  wr.dropped);
    rbgpu_diag_set_num("wr_hit_a",    wr.s[0].hits);
    rbgpu_diag_set_num("wr_hit_b",    wr.s[1].hits);
    rbgpu_diag_set_num("wr_rc_a",     wr.s[0].rc);
    rbgpu_diag_set_num("wr_rc_b",     wr.s[1].rc);
    rbgpu_diag_set_num("wr_len_a",    wr.s[0].len);
    rbgpu_diag_set_num("wr_len_b",    wr.s[1].len);
    rbgpu_diag_set_num("wr_cap_b",    wr.s[1].cap);
    rbgpu_diag_set_num("wr_copied_b", wr.s[1].copied);
    rbgpu_diag_set_num("wr_cut_b",    wr.s[1].cut);
    rbgpu_diag_set_num("wr_badptr",   wr.s[0].badptr + wr.s[1].badptr);
    rbgpu_diag_set_num("wr_outhi_b",  wr.s[1].outhi);
}

void rbgpu_agdc_load(KernelPatcher &p,size_t id,mach_vm_address_t base,size_t size) {
    rbgpu_diag_set_num("agdc_on",rbgpu_arg("-rbgpuagdc") ? 1 : 0);
    // 2rh, rule 14: seed the verdict so an ABSENT agdc_tim_err is impossible.
    // 9 means sampleTiming() was never reached at all, which is exactly what
    // boot 157 could not distinguish from a full diag table.
    if (rbgpu_arg("-rbgpuagdc")) rbgpu_diag_set_num("agdc_tim_err",9);
    if (!rbgpu_arg("-rbgpuagdc")) {
        rbgpu_wrangler_load(p,id,base,size);   /* 3bnd-ck: recorder only */
        return;
    }
    if (wrWant) rb_wr_set_route(&wr,RB_WR_ROUTE_AGDC_PEND);
    rbgpu_diag_set_num("agdc_error",0);
    rbgpu_diag_set_num("agdc_base",base);
    rbgpu_diag_set_num("agdc_size",size);
    auto vt=solve(p,id,"__ZTV26AppleGraphicsDeviceControl",base,size,"agdc_vt");
    auto mvt=solve(p,id,"__ZTVN26AppleGraphicsDeviceControl9MetaClassE",base,size,"agdc_mvt");
    superMeta=reinterpret_cast<const OSMetaClass *>(solve(p,id,"__ZN26AppleGraphicsDeviceControl10gMetaClassE",base,size,"agdc_mc"));
    ctor=reinterpret_cast<Ctor>(solve(p,id,"__ZN26AppleGraphicsDeviceControlC2EPK11OSMetaClass",base,size,"agdc_ctor"));
    dtor=reinterpret_cast<Dtor>(solve(p,id,"__ZN26AppleGraphicsDeviceControlD2Ev",base,size,"agdc_dtor"));
    mcCtor=reinterpret_cast<McCtor>(solve(p,KernelPatcher::KernelID,"__ZN11OSMetaClassC2EPKcPKS_j",0,0,"agdc_mcc"));
    pre=reinterpret_cast<Pre>(solve(p,KernelPatcher::KernelID,"__ZN11OSMetaClass10preModLoadEPKc",0,0,"agdc_pre"));
    post=reinterpret_cast<Post>(solve(p,KernelPatcher::KernelID,"__ZN11OSMetaClass11postModLoadEPv",0,0,"agdc_post"));
    auto pure=solve(p,KernelPatcher::KernelID,"___cxa_pure_virtual",0,0,"agdc_pure");
    auto fn=solve(p,id,"__ZN26AppleGraphicsDeviceControl26filtered_doDeviceAttributeENS_19agdc_filtered_api_tEjPmmS1_S1_P17AGDCClientState_t",base,size,"agdc_filter");
    const unsigned solved=(vt?1u:0u)|(mvt?2u:0u)|(superMeta?4u:0u)|(ctor?8u:0u)|
        (dtor?16u:0u)|(mcCtor?32u:0u)|(pre?64u:0u)|(post?128u:0u)|(pure?256u:0u)|(fn?512u:0u);
    rbgpu_diag_set_num("agdc_solved",solved); // 0x3ff required; kernel inputs are bits 5..8
    if (!vt || !mvt || !superMeta || !ctor || !dtor || !mcCtor || !pre || !post || !pure || !fn ||
        vt<base || size<tableBytes || vt-base>size-tableBytes ||
        mvt<base || size<metaTableBytes || mvt-base>size-metaTableBytes) {
        refuse(1,"required symbols/ranges"); return;
    }
    memcpy(table,reinterpret_cast<void *>(vt),tableBytes);
    memcpy(metaTable,reinterpret_cast<void *>(mvt),metaTableBytes);
    struct Site { size_t slot; const char *name; } sites[]={
        {0x00,"__ZN26AppleGraphicsDeviceControlD1Ev"},
        {0x08,"__ZN26AppleGraphicsDeviceControlD0Ev"},
        {0x38,"__ZNK26AppleGraphicsDeviceControl12getMetaClassEv"},
        {0x5c0,"__ZN26AppleGraphicsDeviceControl5startEP9IOService"},
        {0x770,"__ZN26AppleGraphicsDeviceControl13newUserClientEP4taskPvjP12OSDictionaryPP12IOUserClient"},
        {0x858,"__ZN26AppleGraphicsDeviceControl24vendor_doDeviceAttributeEjPmmS0_S0_P17AGDCClientState_t"},
    };
    bool layout=table[0]==0 && table[1]==0 && table[tableBytes/8-1]==0 &&
                metaTable[metaTableBytes/8-1]==0 && table[2+0x850/8]==pure;
    for (auto &s:sites) {
        auto expected=solve(p,id,s.name,base,size);
        if (!expected || table[2+s.slot/8]!=expected)
            rbgpu_diag_set_num("agdc_bad_slot",s.slot);
        layout=layout && expected && table[2+s.slot/8]==expected;
    }
    auto alloc=solve(p,id,"__ZNK26AppleGraphicsDeviceControl9MetaClass5allocEv",base,size);
    layout=layout && alloc && metaTable[2+0x88/8]==alloc;
    for (size_t i=2;i<tableBytes/8-1;i++)
        if (table[i]<kextFloor || (table[i]==pure && i!=2+0x850/8)) layout=false;
    const uint8_t prologue[]={0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56};
    if (!layout || memcmp(reinterpret_cast<void *>(fn),prologue,sizeof prologue)) {
        refuse(2,"vtable/prologue mismatch"); return;
    }
    table[2]=reinterpret_cast<uintptr_t>(destroy);
    table[3]=reinterpret_cast<uintptr_t>(deleteObject);
    table[2+0x38/8]=reinterpret_cast<uintptr_t>(getMeta);
    table[2+0x850/8]=reinterpret_cast<uintptr_t>(vendor);
    metaTable[2+0x88/8]=reinterpret_cast<uintptr_t>(allocate);
    rbgpu_diag_set_num("agdc_layout_ok",1);
    rbgpu_diag_set_num("agdc_stage",10);
    uint32_t why=0;
    if (!rbgpu_nvram_armed("rbgpu-agdc",&why)) {
        rbgpu_diag_set_num("agdc_oneshot",why);
        refuse(3,"UNARMED: no class or service created"); return;
    }
    rbgpu_diag_set_num("agdc_oneshot",why);
    rbgpu_diag_set_num("agdc_stage",20);
    // Defined in AGDC; first displaced instructions contain no branch.
    // Grepped across the whole plugin: no existing route (rules 1/2/3/5).
    KernelPatcher::RouteRequest route(
        "__ZN26AppleGraphicsDeviceControl26filtered_doDeviceAttributeENS_19agdc_filtered_api_tEjPmmS1_S1_P17AGDCClientState_t",
        filter,originalFilter);
    if (!p.routeMultiple(id,&route,1,base,size)) {
        p.clearError(); refuse(4,"filtered route failed"); return;
    }
    armed=true;
    if (wrWant) {   /* 3bnd-ck: the bridge's route is the recorder's route (one route, rule 3) */
        wrOn=true;
        rb_wr_set_route(&wr,RB_WR_ROUTE_AGDC);
    }
    rbgpu_diag_set_num("agdc_stage",30);
    rbgpu_diag_set_num("agdc_filter_routed",1);
    rbgpu_diag_set_str("agdc_say","ARMED: waiting for AppleGPUWrangler");
    rbgpu_diag_set_num("agdc_t_armed_ms",rbgpuAgdcUptimeMs());
    // 2rr: allocate the worker HERE so the notification handler only ever has
    // to enter it. AGDC must load before AppleGPUWrangler (the wrangler IS an
    // AGDC subclass, 2r5), and 2rw measured that load at <= +5128 ms against a
    // deadline of +5452 ms - so arming here is inside the window by
    // construction, and agdc_t_armed_ms / agdc_t_note_ms measure it rather
    // than leaving it argued.
    if (!work) work=thread_call_allocate(run,nullptr);
    if (!work) { refuse(7,"worker allocation"); return; }
    // 2s9: allocated unconditionally, entered only on the early path. A
    // failure here is reported and is not fatal - it costs the re-sample, not
    // the publish.
    if (!resample) resample=thread_call_allocate(resampleRun,nullptr);
    rbgpu_diag_set_num("agdc_resample_alloc",resample ? 1u : 0u);
    early=checkKernelArgument("-rbgpuagdcearly");
    rbgpu_diag_set_num("agdc_early",early ? 1u : 0u);
    extcapAll=rbgpu_arg("-rbgpuagdccaps");
    rbgpu_diag_set_num("agdc_extcap_all",extcapAll ? 1u : 0u);
    // 3bnd-cq: opt-in. Without it no ext key is published and the reply is the
    // panel alone, byte for byte what the boots before it booted.
    extMode=rbgpu_arg("-rbgpuagdcext");
    extListed=1;
    if (extActive()) { agdcExtOnPub=1u; rbgpu_diag_set_num("agdc_ext_on",1); }
    if (!early) {
        // 2rz: the pre-2rx shape, which is the one boot 163 booted clean. The
        // framebuffer hook is then the ONLY trigger, so the publish lands
        // after enableController and misses WindowServer's question - which
        // 2rw measured as 1732 ms late and which boot 164 proved is the only
        // reason that boot kept its desktop. Not a fix for the race; a
        // deliberate choice not to win a race we cannot yet survive winning.
        // 2t8: and WAIT FOR IT PROPERLY. The old shape relied on 2pa's
        // IONDRVFramebuffer route, which our own framebuffer displaced.
        if (!fbNote) {
            auto m=IOService::serviceMatching("RBAMDFramebuffer");
            if (m) {
                fbNote=IOService::addMatchingNotification(
                    gIOMatchedNotification,m,fbArrived,nullptr,nullptr,0);
                m->release();
            }
            rbgpu_diag_set_num("agdc_fbnote_armed",fbNote?1u:0u);
        }
        rbgpu_diag_set_str("agdc_say",fbNote
            ? "ARMED (late): watching for RBAMDFramebuffer"
            : "ARMED (late): NO framebuffer notification - trigger is 2pa only");
        return;
    }
    if (!wranglerNote) {
        auto matching=IOService::serviceMatching("AppleGPUWrangler");
        if (matching) {
            wranglerNote=IOService::addMatchingNotification(
                gIOMatchedNotification,matching,wranglerArrived,nullptr,nullptr,0);
            matching->release();
        }
        rbgpu_diag_set_num("agdc_note_armed",wranglerNote?1u:0u);
    }
    // If the wrangler is already up, addMatchingNotification has just fired the
    // handler synchronously and the worker is queued; this covers the case
    // where it is not, and the framebuffer-first ordering as well. run()'s
    // single-entry claim makes the duplicate harmless.
    thread_call_enter(work);
}

void rbgpu_agdc_timing_source(RbNdrvCurrentMode cur,RbNdrvTimingInfo info) {
    if (!rbgpu_arg("-rbgpuagdc")) return;
    ndrvCurrentMode=cur; ndrvTimingInfo=info;
    rbgpu_diag_set_num("agdc_tim_src",(cur?1u:0u)|(info?2u:0u)); // 3 required
}

// 2t8: which classes count as "the framebuffer driving this panel". Until our
// own kext existed this was IONDRVFramebuffer alone, and the check was a bare
// strcmp against it. Boot 175 measured what that costs now: RBAMDFramebuffer
// DISPLACES IONDRVFramebuffer (same provider, name and IOMatchCategory, higher
// score - 2sm), so the old name never appears and the old trigger never fires.
// Both are listed rather than the check being dropped, because rule 19's point
// stands: a refusal path has to be able to say what it refused, and a bridge
// that accepts any IOService would publish against the wrong provider.
static bool rbgpuAgdcIsFramebufferClass(const char *name) {
    return !strcmp(name,"RBAMDFramebuffer") || !strcmp(name,"IONDRVFramebuffer");
}

void rbgpu_agdc_framebuffer(IOService *fb) {
    if (!rbgpu_arg("-rbgpuagdc") || framebuffer) return;
    if (reinterpret_cast<uintptr_t>(fb)<0xffffff8000000000ULL ||
        !fb->getMetaClass() || !fb->getMetaClass()->getClassName() ||
        !rbgpuAgdcIsFramebufferClass(fb->getMetaClass()->getClassName())) {
        refuse(5,"unexpected framebuffer"); return;
    }
    // 2rr: do NOT clobber a device resolvePci() already took and retained -
    // that would drop a retain and could replace a good pointer. The
    // notification path normally wins; this is the fallback, and the source of
    // the NDRV timing path, which needs the framebuffer itself.
    // 2rx also fixes a latent bug here: the old form assigned the global `pci`
    // BEFORE validating the identity, so a non-matching device was left in it
    // unretained. Harmless while run() gated on `framebuffer`; not harmless
    // now that it gates on `pci`.
    if (!pci) {
        auto dev=OSDynamicCast(IOPCIDevice,fb->getProvider());
        if (!dev || dev->configRead16(kIOPCIConfigVendorID)!=0x1002 ||
            dev->configRead16(kIOPCIConfigDeviceID)!=0x1681) {
            refuse(6,"framebuffer PCI identity"); return;
        }
        pci=dev; pci->retain();
        rbgpu_diag_set_num("agdc_pci_seen",1);   // 1 = framebuffer, 2 = peer
    }
    framebuffer=fb; framebuffer->retain();
    rbgpu_diag_set_num("agdc_fb_seen",1);
    rbgpu_diag_set_num("agdc_t_fb_ms",rbgpuAgdcUptimeMs());
    // 2s9: the early path published without a timing and will never sample
    // again on its own. Scoped to `early` so the default configuration is
    // byte-for-byte what boots 165-167 booted clean, and to `finished` so it
    // cannot race the registration's own sample.
    if (early && finished && !timingValid) {
        if (resample) { rbgpu_diag_set_num("agdc_resample",4); thread_call_enter(resample); }
        else rbgpu_diag_set_num("agdc_resample",5);
    }
    // The worker is allocated at kext-load time now; if AGDC never loaded there
    // is nothing to enter and agdc_wait_load already says so.
    if (work && !finished) thread_call_enter(work);
}

void rbgpu_agdc_pipetry_stats(uint32_t *extOn, uint32_t *listed,
                              uint32_t *capCalls, uint32_t *extReq) {
    if (extOn)    *extOn    = extActive() ? 1u : 0u;
    if (listed)   *listed   = static_cast<uint32_t>(extListed);
    if (capCalls) *capCalls = static_cast<uint32_t>(agdcCapCalls);
    if (extReq)   *extReq   = static_cast<uint32_t>(agdcExtReq);
}
