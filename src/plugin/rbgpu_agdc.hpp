#ifndef RBGPU_AGDC_HPP
#define RBGPU_AGDC_HPP
#include <Headers/kern_patcher.hpp>
#include <IOKit/IOService.h>

// 3bnd-ck: AppleGPUWrangler reply recorder (src/common/rb_wrangler.h). rbgpu_wrangler_arm
// is called once at plugin start; the publish and diag run on the refresh thread.
void rbgpu_wrangler_arm(bool);
void rbgpu_wrangler_publish(void);
void rbgpu_wrangler_diag(void);
void rbgpu_agdc_load(KernelPatcher &, size_t, mach_vm_address_t, size_t);
void rbgpu_agdc_framebuffer(IOService *);
// 3bnd-fe: lock-free AGDC counters for rbgpu-pipetry-log.
void rbgpu_agdc_pipetry_stats(uint32_t *extOn, uint32_t *listed, uint32_t *capCalls, uint32_t *extReq);

// 2rd: the real boot-link timing for attribute 0x921. AGDCLinkConfig_t embeds
// the PUBLIC IODetailedTimingInformationV2, which is exactly what
// IONDRVFramebuffer::getTimingInfoForDisplayMode produces, so the honest
// source for every timing field is the boot framebuffer's own current mode -
// read-only, no DCN register access, nothing invented. Both symbols are
// DEFINED in IONDRVSupport (rule 1, checked with nm), and neither is routed
// anywhere, so this only resolves and CALLS them (rule 3 untouched).
// Without them the bridge refuses 0x921 instead of inventing a reply.
using RbNdrvCurrentMode = IOReturn (*)(IOService *, int32_t *, int32_t *);
using RbNdrvTimingInfo  = IOReturn (*)(IOService *, int32_t, void *);
void rbgpu_agdc_timing_source(RbNdrvCurrentMode, RbNdrvTimingInfo);

// 2rm: boot 159 measured that the NDRV has NO detailed timing to give - its
// one mode carries nominal geometry and a refresh rate, kIODetailedTimingValid
// is clear (agdc_tim_err 3) and there is no IODisplayEDID anywhere in the
// registry. The firmware did program DCN 3.1.2 and OTG0 is scanning, so the
// panel's real timing is in OTG0's registers. This is the fallback source:
// READS only, no DCN register is written, and a failed read refuses 0x921
// exactly as a failed NDRV read does.
struct rb_otg_timing;
class IOPCIDevice;
// 2ry: always available, maps BAR5 read-only for this sample. No dependency
// on processNDRV binding a callback or on AMD initializing g_hw first.
bool rbgpu_agdc_sample_otg(IOPCIDevice *, struct rb_otg_timing *);
#endif
