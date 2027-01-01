# RembrandtGPU: Radeon 680M (Rembrandt, 1002:1681) bring-up on macOS.
#
#   make hosttest   # src/common against a simulated chip, ASan/UBSan
#   make kext       # build/out/RembrandtProbe.kext (runs hosttest first)
#   make kext LEVEL=2   # same, probe level 2 (1 default, 2 + display, 3 + graphics core)
#   make kext SMU=1     # same, plus the SMU queries (src/common/rb_smu.h)
#   make tools      # build/out/rbdump
#   make plugin     # build/out/RembrandtGPU.kext, the Lilu plugin (src/plugin)
#
# Loading the kext is never done from here; see docs/RULES.md.

PROJ_ROOT := .
MKSDK     := $(PROJ_ROOT)/third_party/MacKernelSDK
COMMON    := $(PROJ_ROOT)/src/common
KEXT_SRC  := $(PROJ_ROOT)/src/kext
# 3fw: RELEASE=1 builds the plugin with neither the yellow_carp firmware
# images nor a baked-in VBIOS, so the only bytes in the artifact are ours.
# It builds into its own tree, because the objects differ: a shared one would
# hand a release a RembrandtGPUPeer.o that still carries the development ROM.
RELEASE   ?= 0
ifeq ($(RELEASE),1)
BUILD_DIR := $(PROJ_ROOT)/build-release
else
BUILD_DIR := $(PROJ_ROOT)/build
endif
OUT       := $(BUILD_DIR)/out

SDK   := $(shell xcrun --show-sdk-path 2>/dev/null)
ARCH  := -arch x86_64
MINOS := -mmacosx-version-min=13.0
CC    := xcrun clang
CXX   := xcrun clang++

# Freestanding C shared by the kext and the host tools.
COMMON_SRCS := $(COMMON)/rb_discovery.c $(COMMON)/rb_probe.c $(COMMON)/rb_smu.c $(COMMON)/rb_smu13.c
COMMON_HDRS := $(wildcard $(COMMON)/*.h)

KEXT_CFLAGS := $(ARCH) $(MINOS) -isysroot $(SDK) -nostdinc \
               -std=gnu11 -O2 -fno-strict-aliasing -fwrapv -mkernel \
               -fno-builtin -fno-common -fno-stack-protector -fno-omit-frame-pointer \
               -Wframe-larger-than=1024 \
               -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT \
               -I$(MKSDK)/Headers -I$(COMMON) -Wall -Wextra -Werror -MMD -MP
KEXT_CXXFLAGS := $(ARCH) $(MINOS) -isysroot $(SDK) -nostdinc \
               -std=gnu++17 -O2 -fno-strict-aliasing -mkernel -fapple-kext -fno-rtti \
               -fno-exceptions -fno-builtin -fno-common -fno-stack-protector \
               -Wframe-larger-than=1024 \
               -DKERNEL -DKERNEL_PRIVATE -DDRIVER_PRIVATE -DAPPLE -DNeXT \
               -I$(MKSDK)/Headers -I$(COMMON) -Wall -Werror -MMD -MP

# 2xt: the sanitizers are ON whenever they WORK, and they have caught real
# parser bugs, so they are never turned off to make a build pass. But a
# sanitizer is an INSTRUMENT (rule 16), and on macOS 26.7.2 with
# CommandLineTools 16.4 the ASan RUNTIME is broken on this machine: a
# two-line program that only calls printf dies with SIGILL when built with
# -fsanitize=address, while the same program built plain runs fine. That made
# every entry point - `make plugin`, `tools/efi.sh install`, `fbload.sh` -
# fail with a bare "Illegal instruction: 4", which looks exactly like the
# hosttest failing when in fact every assertion in it passes.
#
# So the runtime is PROBED rather than assumed, and a broken one degrades
# loudly instead of blocking the build. SAN=1 forces it on (and the build
# then fails if it is broken, which is what you want when checking whether an
# OS or CLT update fixed it); SAN=0 forces it off. The probe is cached in
# $(BUILD_DIR)/.san_ok, keyed by the compiler version so a CLT update
# re-probes by itself; `make clean` drops it.
SAN ?= auto
SAN_KEY := $(shell $(CC) --version 2>/dev/null | head -1 | tr -cd 'A-Za-z0-9.')
ifeq ($(SAN),auto)
SAN_OK := $(shell \
  c="$(BUILD_DIR)/.san_ok"; \
  if [ -f "$$c" ] && [ "$$(head -1 "$$c")" = "$(SAN_KEY)" ]; then \
    tail -1 "$$c"; \
  else \
    mkdir -p "$(BUILD_DIR)" 2>/dev/null; \
    t="$(BUILD_DIR)/.santest"; \
    printf 'int main(void){return 0;}\n' > "$$t.c" 2>/dev/null; \
    if $(CC) -fsanitize=address,undefined "$$t.c" -o "$$t" >/dev/null 2>&1 \
       && env -u DYLD_INSERT_LIBRARIES "$$t" >/dev/null 2>&1; then r=1; else r=0; fi; \
    printf '%s\n%s\n' "$(SAN_KEY)" "$$r" > "$$c" 2>/dev/null; \
    echo "$$r"; \
  fi)
else
SAN_OK := $(SAN)
endif

ifeq ($(SAN_OK),1)
HOST_SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
else
HOST_SAN :=
ifeq ($(SAN),auto)
$(info *** ASan/UBSan runtime is BROKEN on this toolchain ($(SAN_KEY)) - the)
$(info *** host tests are running UNSANITIZED. They still all have to pass.)
$(info *** Fix by updating CommandLineTools, then re-check with `make SAN=1`.)
endif
endif
HOST_CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Werror -I$(COMMON) $(HOST_SAN)

KEXT_OBJS := $(BUILD_DIR)/kext/rb_discovery.o $(BUILD_DIR)/kext/rb_probe.o $(BUILD_DIR)/kext/rb_smu.o \
             $(BUILD_DIR)/kext/RembrandtProbe.o $(BUILD_DIR)/kext/kmod_info.o
KEXT_BUNDLE := $(OUT)/RembrandtProbe.kext
KEXT_BIN    := $(KEXT_BUNDLE)/Contents/MacOS/RembrandtProbe

.PHONY: all hosttest kext fbkext tools plugin mipprobe subret fbperf fbpresent blset mtlcave osrange iosurftex texprobe blitprobe xprobe screenprobe decodescreen permute bitfit surfdump surfwatch mtllinear mtlswizzle usageprobe cavecheck dispclk vramtest accelport slquery skyshaders cdchain useiop ioptest agdcinfo agdcdump vramprobe lawtest noop ownership-test clean

all: kext tools

# rb_smu13_test.c checks rb_smu13's table layouts against Linux's header in
# docs/linux-ref. rb_smu13.o (kernel flags) is built only to prove it compiles
# freestanding; nothing links it yet.
# 3fw: the one GPL-2.0 kernel header the hosttest includes unmodified. It is
# not redistributed here; tools/fetch_linux_ref.sh fetches it into
# third_party/. A checkout from before the split still has docs/linux-ref.
LINUX_REF := $(firstword $(wildcard third_party/linux-ref) $(wildcard docs/linux-ref) third_party/linux-ref)

# 3fxe: the AMD firmware containers the plugin embeds whole. Fetched by
# tools/fetch_amd_fw.sh, never committed - see third_party/LICENSE.amdgpu.
AMD_FW := third_party/amd-fw

HOSTTEST_SRCS := tools/hosttest/hosttest.c tools/hosttest/hardening_ec_test.c tools/hosttest/drr_test.c tools/hosttest/fbmode_test.c tools/hosttest/hidpi_test.c tools/hosttest/vblsrc_test.c tools/hosttest/ddc_test.c tools/hosttest/panel_test.c tools/hosttest/timing_test.c tools/hosttest/b3_test.c tools/hosttest/dcn_addr_test.c tools/hosttest/smu13_test.c tools/hosttest/agdc_test.c tools/hosttest/otg_test.c tools/hosttest/hubp_test.c tools/hosttest/hpd_test.c tools/hosttest/pg_test.c tools/hosttest/dig_test.c tools/hosttest/enc_test.c tools/hosttest/digbe_test.c tools/hosttest/dpaltq_test.c tools/hosttest/aux_test.c tools/hosttest/dpcd_test.c tools/hosttest/dpalt_test.c tools/hosttest/dio_test.c tools/hosttest/dpcspipe_test.c tools/hosttest/strenc_test.c tools/hosttest/strprog_test.c tools/hosttest/phy_test.c tools/hosttest/phyfsm_test.c tools/hosttest/fbstubs_test.c tools/hosttest/csvstages_test.c tools/hosttest/clfilter_test.c tools/hosttest/dmubscr_test.c tools/hosttest/dcio_test.c tools/hosttest/backlight_test.c tools/hosttest/defaults_test.c tools/hosttest/dmub_test.c tools/hosttest/osver_test.c tools/hosttest/retire_test.c tools/hosttest/gpuname_test.c tools/hosttest/dpdto_test.c tools/hosttest/dptx_test.c tools/hosttest/otgprog_test.c tools/hosttest/fwhdr_test.c tools/hosttest/vcn_fw_test.c tools/hosttest/vcn_stat_test.c tools/hosttest/pspstat_test.c tools/hosttest/vahw_test.c tools/hosttest/atombios_test.c tools/hosttest/vfct_test.c tools/hosttest/dalring_test.c tools/hosttest/smufast_test.c tools/hosttest/nowait_test.c tools/hosttest/dalregress_test.c tools/hosttest/pcicfg_test.c tools/hosttest/vhs_test.c tools/hosttest/dalphy_test.c tools/hosttest/dalwrite_test.c tools/hosttest/dalbind_test.c tools/hosttest/dmubwin_test.c tools/hosttest/dmubwsub_test.c tools/hosttest/dmubfilter_test.c tools/hosttest/dig2_test.c tools/hosttest/pipe_test.c tools/hosttest/aux2rec_test.c tools/hosttest/trainlog_test.c tools/hosttest/digen_test.c tools/hosttest/digfe_test.c tools/hosttest/tps3_test.c tools/hosttest/physnap_test.c tools/hosttest/pend_test.c tools/hosttest/dallink_test.c tools/hosttest/dplinkset_test.c tools/hosttest/dlpref_test.c tools/hosttest/dmubopt_test.c tools/hosttest/modelog_test.c tools/hosttest/modeallow_test.c tools/hosttest/npz_test.c tools/hosttest/pipesnap_test.c tools/hosttest/dprefclk_test.c tools/hosttest/fields_test.c tools/hosttest/poke_test.c tools/hosttest/novsc_test.c tools/hosttest/dalpg_test.c tools/hosttest/vramdump_test.c tools/hosttest/flipraw_test.c tools/hosttest/surfinfo_test.c tools/hosttest/linear_test.c tools/hosttest/proccache_test.c tools/hosttest/cursor_test.c tools/hosttest/h1addr_test.c tools/hosttest/wrangler_test.c tools/hosttest/agdcext_test.c tools/hosttest/pipelog_test.c tools/hosttest/txlog_test.c tools/hosttest/fbadopt_test.c tools/hosttest/dalsolo_test.c tools/hosttest/pipe1_test.c tools/hosttest/sws_test.c tools/hosttest/surfrec_test.c tools/hosttest/surfres_test.c tools/hosttest/extflip_test.c tools/hosttest/follow_test.c tools/hosttest/dpstream_test.c tools/hosttest/authz_test.c tools/hosttest/fbsleep_test.c tools/hosttest/board_test.c tools/hosttest/boardid_test.c tools/hosttest/blhist_test.c tools/hosttest/rangelog_test.c tools/hosttest/layers_test.c tools/hosttest/pipetry_test.c tools/hosttest/portpick_test.c

hosttest: $(COMMON_SRCS) $(COMMON_HDRS) $(HOSTTEST_SRCS) $(BUILD_DIR)/kext/rb_smu13.o tools/hosttest/agdc_lookup_test.cpp src/plugin/rbgpu_agdc_lookup.hpp tools/hosttest/otg_kernel_test.cpp tools/hosttest/otg_kernel_shim.hpp src/plugin/rbgpu_agdc_otg.cpp
hosttest: tools/hosttest/fb_vbl_test.cpp tools/hosttest/fb_vbl_shim.hpp src/fbkext/RBAMDFramebufferVBL.cpp
	@mkdir -p $(OUT)
	@test -f $(LINUX_REF)/smu13_driver_if_yellow_carp.h || \
	    { echo "missing third_party/linux-ref: run 'sh tools/fetch_linux_ref.sh'" >&2; exit 1; }
	@$(CC) $(HOST_CFLAGS) -I$(LINUX_REF) -Isrc/plugin -DRB_FWHDR_DIR='"$(AMD_FW)"' -DRB_ATOMBIOS_ROM='"firmware/680m-vbios.rom"' -DRB_VFCT_AML='"firmware/VFCT.aml"' $(HOSTTEST_SRCS) $(COMMON_SRCS) -o $(OUT)/hosttest
	@$(OUT)/hosttest $(wildcard tests/data/*.bin)
	@$(CXX) $(filter-out -std=gnu11,$(HOST_CFLAGS)) -std=c++17 -Isrc/plugin tools/hosttest/agdc_lookup_test.cpp -o $(OUT)/agdc_lookup_test
	@$(OUT)/agdc_lookup_test
	@$(CXX) $(filter-out -std=gnu11,$(HOST_CFLAGS)) -std=c++17 -DRBGPU_OTG_HOSTTEST -Itools/hosttest tools/hosttest/otg_kernel_test.cpp src/plugin/rbgpu_agdc_otg.cpp -o $(OUT)/otg_kernel_test
	@$(OUT)/otg_kernel_test
	@$(CXX) $(filter-out -std=gnu11,$(HOST_CFLAGS)) -std=c++17 -DRBGPU_FB_VBL_HOSTTEST -Itools/hosttest tools/hosttest/fb_vbl_test.cpp src/fbkext/RBAMDFramebufferVBL.cpp -o $(OUT)/fb_vbl_test
	@$(OUT)/fb_vbl_test

tools: $(OUT)/rbdump $(OUT)/rbvram $(OUT)/msipattern $(OUT)/agdcdump

.PHONY: fbvbl
fbvbl: $(OUT)/fbvbl
$(OUT)/fbvbl: tools/fbvbl.c | $(OUT)
	$(CC) -O2 -Wall -Wextra -Werror $< -o $@ -framework IOKit -framework CoreFoundation

# iosurftex (2mo/2mp): backs the textures Apple's driver lays out wrongly with
# IOSurfaces, in the client process. Not part of `all` - it is a userspace
# workaround, loaded per process with DYLD_INSERT_LIBRARIES, and needs no kext.
iosurftex: $(OUT)/iosurftex.dylib
$(OUT)/iosurftex.dylib: tools/iosurftex.m | $(OUT)
	clang -dynamiclib -O2 -fno-objc-arc -o $@ $< \
	      -framework Metal -framework IOSurface -framework Foundation

# 3mip: every tool below is `| $(OUT)` and nothing made it, so in a fresh
# checkout or worktree `make mtlswizzle` died with "No rule to make target
# build/out". It only ever worked after `make hosttest` had made the directory.
$(OUT):
	@mkdir -p $@

# lawtest (2mn): the law in one fast instrument - six geometries, n=12, ~1.5 s.
lawtest: $(OUT)/lawtest
$(OUT)/lawtest: tools/lawtest.swift | $(OUT)
	swiftc -O $< -o $@ -framework Metal

# mipprobe (3mip): does every mip level of a texture hold what was put there?
# The C half restores the driver's original prologue in-process, for an in-boot
# A/B against the kext's swizzle detour.
mipprobe: $(OUT)/mipprobe
$(OUT)/mipprobe: tools/mipprobe.swift tools/mipprobe_unpatch.c tools/mipprobe_unpatch.h src/plugin/rbgpu_mtlcave.h | $(OUT)
	clang -O2 -Wall -Isrc/plugin -c tools/mipprobe_unpatch.c -o $(OUT)/mipprobe_unpatch.o
	swiftc -O tools/mipprobe.swift $(OUT)/mipprobe_unpatch.o -import-objc-header tools/mipprobe_unpatch.h -o $@ -framework Metal

# ownership-test (2mr): crashes if the interposers break Metal's +1 ownership.
# Run it before inserting the dylib into anything.
ownership-test: $(OUT)/iosurftex.dylib $(OUT)/ownership-test
	@echo "  control (no dylib):" && $(OUT)/ownership-test
	@echo "  with iosurftex:" && \
	  DYLD_INSERT_LIBRARIES=$(OUT)/iosurftex.dylib $(OUT)/ownership-test
	@echo "  with iosurftex disabled:" && \
	  DYLD_INSERT_LIBRARIES=$(OUT)/iosurftex.dylib RBGPU_IOSURFTEX=0 $(OUT)/ownership-test
$(OUT)/ownership-test: tools/ownership-test.m | $(OUT)
	clang -O1 -fobjc-arc -o $@ $< -framework Metal -framework Foundation

# noop-insert (2mr): an inserted dylib that does nothing, as the control for
# "does this app refuse ANY insertion, or only ours?"
noop: $(OUT)/noop-insert.dylib
$(OUT)/noop-insert.dylib: tools/noop-insert.c | $(OUT)
	clang -dynamiclib -O2 -o $@ $<

# blitprobe (2mx): is a GPU blit into a 64 KB-TILED PRIVATE texture correct?
# texprobe's private-blit paths only ever ran at sizes that land untiled.
blitprobe: $(OUT)/blitprobe
$(OUT)/blitprobe: tools/blitprobe.swift | $(OUT)
	swiftc -O $< -o $@ -framework Metal

# xprobe (2mx): cross-consumer reads - does a surface the GPU wrote read the
# same through a SECOND view of it? Every earlier probe used one view only.
xprobe: $(OUT)/xprobe
$(OUT)/xprobe: tools/xprobe.swift | $(OUT)
	swiftc -O $< -o $@ -framework Metal -framework IOSurface

# screenprobe (2mx): the same pattern on the real screen, CPU-drawn beside
# GPU-drawn. Run it with tools/screenprobe.sh from a Terminal that has Screen
# Recording permission.
screenprobe: $(OUT)/screenprobe
$(OUT)/screenprobe: tools/screenprobe.swift | $(OUT)
	swiftc -O $< -o $@ -framework Cocoa -framework Metal -framework QuartzCore

# decodescreen (2mx): read a screenprobe capture and say what happened to it.
decodescreen: $(OUT)/decodescreen
$(OUT)/decodescreen: tools/decodescreen.swift | $(OUT)
	swiftc -O $< -o $@

# vramprobe (2my): do two surfaces ever land on the same memory?
vramprobe: $(OUT)/vramprobe
$(OUT)/vramprobe: tools/vramprobe.swift | $(OUT)
	swiftc -O $< -o $@ -framework Metal

# permute (2mz): read the exact address permutation out of a scrambled window.
permute: $(OUT)/permute
$(OUT)/permute: tools/permute.swift | $(OUT)
	swiftc -O $< -o $@

# bitfit (2na): is the observed permutation an XOR-linear address map?
bitfit: $(OUT)/bitfit
$(OUT)/bitfit: tools/bitfit.swift | $(OUT)
	swiftc -O $< -o $@

# mtllinear (2nc): force DetermineSwizzleMode to LINEAR in ONE process, with
# no kext and no reboot. Injected per process (rule 21), never via launchd.
mtllinear: $(OUT)/mtllinear.dylib
$(OUT)/mtllinear.dylib: tools/mtllinear.c | $(OUT)
	clang -dynamiclib -O2 -Wall -o $@ $<

# mtlswizzle (2nq): a TRAMPOLINE hook on DetermineSwizzleMode, so the original
# can be called and the override made selective. mtllinear's constant stub
# crashed IntelliJ's Metal pipeline because it made render targets linear too.
mtlswizzle: $(OUT)/mtlswizzle.dylib
$(OUT)/mtlswizzle.dylib: tools/mtlswizzle.c | $(OUT)
	clang -dynamiclib -O2 -Wall -o $@ $<

# glswizzle (3gl): the GL driver's own chooser,
# glrAMD_GFX10_DetermineSwizzleMode, which lives in a bundle OUTSIDE the dyld
# shared cache and which nothing in this tree has ever patched. Log only.
glswizzle: $(OUT)/glswizzle.dylib
$(OUT)/glswizzle.dylib: tools/glswizzle.c | $(OUT)
	clang -dynamiclib -O2 -Wall -o $@ $<

# usageprobe (2nq): which descriptor field is Metal's `usage`?
usageprobe: $(OUT)/usageprobe
$(OUT)/usageprobe: tools/usageprobe.m | $(OUT)
	clang -O2 -Wall -o $@ $< -framework Metal -framework Foundation

# 2r9: observe the backing resource independently of the Metal texture layout.
.PHONY: resourcewatch texturepath
resourcewatch: $(OUT)/resourcewatch.dylib
$(OUT)/resourcewatch.dylib: tools/resourcewatch.c | $(OUT)
	clang -dynamiclib -O2 -Wall -Wextra -Werror -undefined dynamic_lookup -o $@ $<

texturepath: $(OUT)/texturepath
$(OUT)/texturepath: tools/texturepath.m | $(OUT)
	clang -O2 -Wall -Wextra -Werror -o $@ $< -framework Metal -framework Foundation -framework IOSurface

# cavecheck (2oa): did Lilu's page patch actually land in the shared cache?
cavecheck: $(OUT)/cavecheck
$(OUT)/cavecheck: tools/cavecheck.m src/plugin/rbgpu_mtlcave.h | $(OUT)
	clang -O2 -Wall -o $@ $< -framework Metal -framework Foundation

# dispclk (2ot): the ORACLE for the vblank step - what frame clock does macOS
# actually have? Boot 133: 30.00 Hz against a 144 Hz panel. Run it before and
# after publishing a framebuffer with a real vblank.
dispclk: $(OUT)/dispclk
$(OUT)/dispclk: tools/dispclk.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation -framework CoreGraphics \
	      -framework CoreVideo

# vramtest (2ot): the falsifier for "it is running out of the 7 MB VRAM".
# Allocates and reads back 1 GB plus an 8K texture. Run it when idle.
vramtest: $(OUT)/vramtest
$(OUT)/vramtest: tools/vramtest.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation -framework Metal

# accelport (2py): the ORACLE for "why software compositing?" - reproduces
# CoreDisplay::FindAcceleratorWithMTLDevice(), whose return IS
# mpPriv->accelerator, which SkyLight routes to CompositorSW when it is 0.
# Prints its own precondition: an unarmed boot has no accelerator and every
# number is 0 for an unrelated reason.
metal_probe: $(OUT)/metal_probe
$(OUT)/metal_probe: tools/metal_probe.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation -framework Metal

accelport: $(OUT)/accelport
$(OUT)/accelport: tools/accelport.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation -framework Metal \
	      -framework IOKit

# skyshaders (2qb): the ORACLE for 2qa's survivor - can this GPU build the
# things CompositorMetal::new_compositor needs?  Public Metal APIs only, on
# the selectors and CFStrings decoded from that function's own slide-info
# slots.  A failure is the answer; a success does NOT clear WindowServer.
skyshaders: $(OUT)/skyshaders
$(OUT)/skyshaders: tools/skyshaders.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation -framework Metal \
	      -framework IOKit

# useiop (2ql): the ORACLE for the gate that picks between CoreDisplay's two
# surface worlds.  Display::GetNextSurface calls UseIOPresentment() and falls
# back to the legacy CGXAcquireDisplayDeviceSurface path - the one 2qk proved
# dead - whenever it is false.  Reproduces that function exactly, including
# the IOObjectCopyClass vendor classifier, and calls Apple's own if it is
# exported so the two can be compared (rule 14).
useiop: $(OUT)/useiop
$(OUT)/useiop: tools/useiop.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation -framework IOKit

# ioptest (2qm): the de-risking experiment for 2ql's lever - can an
# IOPresentment display pipe be created for OUR IONDRVFramebuffer and OUR AMD
# accelerator?  Arity of CreateForRegistryService was read from its
# disassembly.  A NULL is INCONCLUSIVE (entitlements), pre-stated in the tool.
ioptest: $(OUT)/ioptest
$(OUT)/ioptest: tools/ioptest.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation -framework IOKit

# agdcinfo (2r5): the ORACLE for the last link in the display chain - it
# reproduces ioPresentmentFindAGDCMatch's own query byte for byte, including
# the exact 17-byte "AppleGPUWrangler" name test that decides whether the
# association map gets any entries at all, and it checks the measured
# 0x10000003 against IOServiceOpen on a null port.  Needs no root for the two
# questions that matter; selector 1 on the wrangler may answer NotPermitted
# unprivileged (2qm), which is pre-stated in the tool as INCONCLUSIVE.
agdcinfo: $(OUT)/agdcinfo
$(OUT)/agdcinfo: tools/agdcinfo.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation -framework IOKit

# agdcdump (3bnd-ci): replays the two queries CoreDisplay's association builder
# makes (selectors 0xa0000001, 0xa0000002) on the AppleGPUWrangler user client it
# opens (type 0), dumps the reply per node, and matches the reply IDs against
# every IOFramebuffer and IOAccelerator. User space; no root. Raw reply -> logs/.
agdcdump: $(OUT)/agdcdump
$(OUT)/agdcdump: tools/agdcdump.m | $(OUT)
	clang -fobjc-arc -O2 -Wall -o $@ $< -framework Foundation -framework IOKit

# cdchain (2qc): CALL the ops-table thunks the compositor decision calls,
# rather than reading a field out of a state dump. Arity of each was read
# from its disassembly first. An empty device list in a client process is the
# expected outcome and is reported as INCONCLUSIVE.
cdchain: $(OUT)/cdchain
$(OUT)/cdchain: tools/cdchain.m | $(OUT)
	clang -fobjc-arc -O2 -o $@ $< -framework Foundation

# slquery (2pz): what SkyLight itself says about THIS display - whether its
# accelerator id resolves and whether it hands back a Metal device. Arity of
# each export was read from its disassembly before it was called.
slquery: $(OUT)/slquery
$(OUT)/slquery: tools/slquery.m | $(OUT)
	clang -O2 -o $@ $< -framework Metal -framework ApplicationServices

# surfdump (2ni): what does a CoreAnimation backing store carry that a
# hand-allocated IOSurface does not?
surfdump: $(OUT)/surfdump
$(OUT)/surfdump: tools/surfdump.c | $(OUT)
	clang -O2 -Wall -o $@ $< -framework IOSurface -framework CoreFoundation

# surfwatch (2nj): watch IOSurfaceCreate in-process to see what CoreAnimation
# asks for when it makes a layer backing store.
surfwatch: $(OUT)/surfwatch.dylib
$(OUT)/surfwatch.dylib: tools/surfwatch.c | $(OUT)
	clang -dynamiclib -O2 -Wall -o $@ $< -framework IOSurface -framework CoreFoundation

# texprobe: the userspace texture-upload probe the text work is measured with.
texprobe: $(OUT)/texprobe
$(OUT)/texprobe: tools/texprobe.swift | $(OUT)
	swiftc -O $< -o $@ -framework Metal -framework IOSurface

$(OUT)/rbdump: tools/rbdump.c $(COMMON)/rb_discovery.c $(COMMON_HDRS)
	@mkdir -p $(OUT)
	@$(CC) -std=gnu11 -O2 -Wall -Wextra -Werror -I$(COMMON) tools/rbdump.c $(COMMON)/rb_discovery.c -o $@
	@echo "  TOOL $@"

$(BUILD_DIR)/kext/%.o: $(COMMON)/%.c
	@mkdir -p $(dir $@)
	@echo "  CC   common/$*.c"
	@$(CC) $(KEXT_CFLAGS) -c $< -o $@

$(BUILD_DIR)/kext/%.o: $(KEXT_SRC)/%.cpp
	@mkdir -p $(dir $@)
	@echo "  CXX  kext/$*.cpp"
	@$(CXX) $(KEXT_CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/kext/%.o: $(KEXT_SRC)/%.c
	@mkdir -p $(dir $@)
	@echo "  CC   kext/$*.c"
	@$(CC) $(KEXT_CFLAGS) -c $< -o $@

kext: hosttest $(KEXT_OBJS) $(KEXT_SRC)/Info.plist
	@rm -rf $(KEXT_BUNDLE)
	@mkdir -p $(dir $(KEXT_BIN))
	@cp $(KEXT_SRC)/Info.plist $(KEXT_BUNDLE)/Contents/Info.plist
	@if [ -n "$(LEVEL)" ]; then plutil -replace IOKitPersonalities.RembrandtProbe.RBProbeLevel \
	    -integer $(LEVEL) $(KEXT_BUNDLE)/Contents/Info.plist && echo "  LEVEL $(LEVEL)"; fi
	@if [ "$(SMU)" = 1 ]; then plutil -replace IOKitPersonalities.RembrandtProbe.RBSMUQuery \
	    -bool true $(KEXT_BUNDLE)/Contents/Info.plist && echo "  SMU queries on"; fi
	@$(CXX) $(ARCH) $(MINOS) -isysroot $(SDK) -nostdlib -Xlinker -kext \
	    -L$(MKSDK)/Library/x86_64 $(KEXT_OBJS) -lkmod -o $(KEXT_BIN)
	@codesign --force --sign - $(KEXT_BUNDLE) 2>/dev/null || true
	@echo "  KEXT $(KEXT_BUNDLE)"
	@python3 tools/check_imports.py $(KEXT_BUNDLE)

# The framebuffer kext (src/fbkext): an IOFramebuffer subclass whose CLASS NAME
# carries "AMD", which is the one thing that opens CoreDisplay's IOPresentment
# gate (2ql). It is a SEPARATE kext from the Lilu plugin on purpose: the plugin
# is injected by OpenCore into BootKernelExtensions.kc, where a dependency on
# IOGraphicsFamily cannot bind (the 2oz trap), while this one is loaded at
# runtime or from the auxiliary collection, where it can (2sl, measured with
# kmutil libraries). So `make kext` must NOT build it into the plugin and
# check_imports.py's 0-from-SystemKernelExtensions rule does NOT apply here -
# this kext is REQUIRED to resolve against the system collection.
FBKEXT_SRC    := $(PROJ_ROOT)/src/fbkext
FBKEXT_OBJS   := $(BUILD_DIR)/fbkext/RBAMDFramebuffer.o $(BUILD_DIR)/fbkext/RBAMDFramebufferVBL.o $(BUILD_DIR)/fbkext/RBAMDFramebufferHUBP.o $(BUILD_DIR)/fbkext/RBAMDFramebufferCursor.o $(BUILD_DIR)/fbkext/RBAMDFramebufferBacklight.o $(BUILD_DIR)/fbkext/RBAMDBacklightParams.o $(BUILD_DIR)/fbkext/RBAMDFramebufferDRR.o $(BUILD_DIR)/fbkext/RBAMDFramebufferModes.o $(BUILD_DIR)/fbkext/RBAMDFramebufferB3.o $(BUILD_DIR)/fbkext/RBAMDFramebufferDMUB.o $(BUILD_DIR)/fbkext/RBAMDFramebufferAux.o $(BUILD_DIR)/fbkext/RBAMDFramebufferDpTx.o $(BUILD_DIR)/fbkext/RBAMDFramebufferStrm.o $(BUILD_DIR)/fbkext/RBAMDFramebufferPhy.o $(BUILD_DIR)/fbkext/RBAMDFramebufferPhyFsm.o $(BUILD_DIR)/fbkext/kmod_info.o
FBKEXT_BUNDLE := $(OUT)/RBAMDFramebuffer.kext
FBKEXT_BIN    := $(FBKEXT_BUNDLE)/Contents/MacOS/RBAMDFramebuffer

$(BUILD_DIR)/fbkext/%.o: $(FBKEXT_SRC)/%.cpp $(FBKEXT_SRC)/RBAMDFramebuffer.hpp
	@mkdir -p $(dir $@)
	@echo "  CXX  fbkext/$*.cpp"
	@$(CXX) $(KEXT_CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/fbkext/%.o: $(FBKEXT_SRC)/%.c
	@mkdir -p $(dir $@)
	@echo "  CC   fbkext/$*.c"
	@$(CC) $(KEXT_CFLAGS) -c $< -o $@

fbkext: hosttest $(FBKEXT_OBJS) $(FBKEXT_SRC)/Info.plist
	@rm -rf $(FBKEXT_BUNDLE)
	@mkdir -p $(dir $(FBKEXT_BIN))
	@cp $(FBKEXT_SRC)/Info.plist $(FBKEXT_BUNDLE)/Contents/Info.plist
	@$(CXX) $(ARCH) $(MINOS) -isysroot $(SDK) -nostdlib -Xlinker -kext \
	    -L$(MKSDK)/Library/x86_64 $(FBKEXT_OBJS) -lkmod -o $(FBKEXT_BIN)
	@codesign --force --sign - $(FBKEXT_BUNDLE) 2>/dev/null || true
	@echo "  KEXT $(FBKEXT_BUNDLE)"
	@# Every import must resolve, and the IOGraphicsFamily ones must come from
	@# the SYSTEM collection - the opposite of the plugin's requirement. Fail
	@# the build if IOFramebuffer does not resolve, so a broken dependency is
	@# never discovered on hardware.
	@kmutil libraries -p $(FBKEXT_BUNDLE) > $(BUILD_DIR)/fbkext/libraries.txt 2>&1 || \
	    { echo "  FAIL kmutil libraries refused the bundle:"; cat $(BUILD_DIR)/fbkext/libraries.txt; exit 1; }
	@grep -q 'IOFramebuffer.*SystemKernelExtensions.kc.*IOGraphicsFamily' \
	    $(BUILD_DIR)/fbkext/libraries.txt || \
	    { echo "  FAIL no IOFramebuffer symbol resolved from SystemKernelExtensions.kc"; \
	      cat $(BUILD_DIR)/fbkext/libraries.txt; exit 1; }
	@echo "  LINK $$(grep -c SystemKernelExtensions.kc $(BUILD_DIR)/fbkext/libraries.txt) symbols from the system collection, $$(grep -c BootKernelExtensions.kc $(BUILD_DIR)/fbkext/libraries.txt) from boot"

# The Lilu plugin. Built against Lilu's source (third_party/Lilu, the version
# loaded on this machine) the way Lilu's own plugins are: plugin_start.cpp
# supplies the IOService class and the kern_start/kern_stop entry points.
LILU        := $(PROJ_ROOT)/third_party/Lilu/Lilu
PLUGIN_SRC  := $(PROJ_ROOT)/src/plugin
PLUGIN_VER  := 2.0.1
# 3fwc: the yellow_carp images stay in the RELEASE build.
#
# Taking them out shrank the plugin from 1818032 bytes to 455088 and moved a
# race inside Apple's own stack by ~70 ms: HWServices spawns HWLibs (by IOKit
# matching on AMDRadeonX6000_AMDRadeonHWServicesInterface) and the accelerator
# (internally) as two asynchronous children, and our HWLibs deviceTypeTable
# patch has to land before the accelerator reaches createHWInterface. Three
# 3fxc ORDERED THE RACE, so the images are no longer holding it together: boot
# 542 withheld LoadAccelerator until our HWLibs patches applied and came up
# accelerated with the gate held 6225 ms. They are still FUNCTIONALLY required
# though - boot 542 measured `yc_swapped 12` - so NOFW=1 is not a shipping
# configuration and is not expected to accelerate.
#
# 3fxe: they go in as the WHOLE upstream .bin files, embedded with .incbin by
# src/plugin/fw_blobs.S and sliced at runtime by src/common/rb_fwhdr.h. The
# previous form - 8 MB of hex text in src/plugin/fw_yellow_carp*.cpp, now
# deleted, carrying
# each payload with its container header stripped - is gone: AMD's licence
# grants distribution of "copies, in binary form only" and grants no right to
# excerpt, so a verbatim file copy needs no interpretation. The files are
# fetched by tools/fetch_amd_fw.sh and are NOT in this repository.
NOFW ?= 0
ifeq ($(NOFW),1)
PLUGIN_FW_OBJS :=
PLUGIN_FW_DEFS := -DRB_FW_YC=0
else
PLUGIN_FW_OBJS := $(BUILD_DIR)/plugin/fw_blobs.o
PLUGIN_FW_DEFS := -DRB_FW_YC=1
endif
ifeq ($(RELEASE),1)
PLUGIN_FW_DEFS += -DRB_VBIOS_BAKED=0
else
PLUGIN_FW_DEFS += -DRB_VBIOS_BAKED=1
endif
# 3bnd-h: the DMCUB image is OPTIONAL. It is NOT fetched by tools/fetch_amd_fw.sh:
# tools/fetch_dmcub.sh pins it by linux-firmware TAG and digest and puts it in
# the gitignored firmware/linux/, because it is needed only by -rbgpudmubfw.
# Present: RB_FW_DMCUB=1 and fw_blobs.S embeds it. Absent, or NOFW=1: RB_FW_DMCUB=0,
# the kext refuses the swap by name (reason 2) and id 35 is skipped as before.
DMCUB_FW_BIN := firmware/linux/yellow_carp_dmcub.bin
ifeq ($(NOFW),1)
PLUGIN_FW_DEFS += -DRB_FW_DMCUB=0
else ifneq ($(wildcard $(DMCUB_FW_BIN)),)
PLUGIN_FW_DEFS += -DRB_FW_DMCUB=1
PLUGIN_DMCUB_DEP := $(DMCUB_FW_BIN)
else
PLUGIN_FW_DEFS += -DRB_FW_DMCUB=0
endif
# vcn-p1: the VCN 3.1 PSP image is generated at build time from the upstream
# container into a C array under build/.  A missing file is NOT a build error:
# the generator writes an empty stub and the plugin refuses the injection with
# a logged code.  Never commit the binary or the generated file.
VCN_FW_BIN  := $(AMD_FW)/yellow_carp_vcn.bin
VCN_FW_DATA := $(BUILD_DIR)/plugin/gen/rb_vcn_fw_data.c
PLUGIN_DEFS := -DPRODUCT_NAME=RembrandtGPU -DMODULE_VERSION=$(PLUGIN_VER) -DPLUGIN_VERSION='"$(PLUGIN_VER)"' $(PLUGIN_FW_DEFS)
PLUGIN_OBJS := $(BUILD_DIR)/plugin/kern_start.o $(BUILD_DIR)/plugin/RembrandtGPUPeer.o \
               $(BUILD_DIR)/plugin/rbgpu_agdc.o $(BUILD_DIR)/plugin/rbgpu_agdc_otg.o \
               $(BUILD_DIR)/plugin/plugin_start.o $(BUILD_DIR)/plugin/kmod_info.o \
               $(BUILD_DIR)/plugin/rb_smu13.o $(BUILD_DIR)/plugin/rb_discovery.o \
               $(BUILD_DIR)/plugin/rb_vcn_fw_data.o \
               $(PLUGIN_FW_OBJS)
VBIOS_ROM   := firmware/680m-vbios.rom
VBIOS_HDR   := $(BUILD_DIR)/plugin/gen/vbios_data.h
PLUGIN_BUNDLE := $(OUT)/RembrandtGPU.kext
PLUGIN_BIN    := $(PLUGIN_BUNDLE)/Contents/MacOS/RembrandtGPU
PLUGIN_CXXFLAGS := $(filter-out -Werror -I$(COMMON),$(KEXT_CXXFLAGS)) -isystem $(LILU) $(PLUGIN_DEFS) -I$(BUILD_DIR)/plugin/gen -I$(COMMON)

$(BUILD_DIR)/plugin/%.o: $(PLUGIN_SRC)/%.cpp
	@mkdir -p $(dir $@)
	@echo "  CXX  plugin/$*.cpp"
	@$(CXX) $(PLUGIN_CXXFLAGS) -Werror -c $< -o $@

# vcn-p1: always regenerate so a file appearing/vanishing between builds is
# picked up; the generator never fails the build.
.PHONY: FORCE
$(VCN_FW_DATA): tools/vcn_fw_gen.py FORCE
	@mkdir -p $(dir $@)
	@python3 tools/vcn_fw_gen.py "$(VCN_FW_BIN)" "$@" $(if $(filter 1,$(NOFW)),--nofw,)

$(BUILD_DIR)/plugin/rb_vcn_fw_data.o: $(VCN_FW_DATA)
	@mkdir -p $(dir $@)
	@echo "  CC   plugin/rb_vcn_fw_data.c (generated)"
	@$(CC) $(KEXT_CFLAGS) -c $< -o $@

# 3fxe: the firmware blobs. .incbin looks on the assembler include path, which
# is why the directory is passed with -I rather than pasted into the source.
# An absent file is named here rather than reported as a cryptic assembler
# error, with the one command that fixes it.
AMD_FW_BINS := $(addprefix $(AMD_FW)/yellow_carp_,ce.bin pfp.bin me.bin mec.bin rlc.bin sdma.bin toc.bin)

$(BUILD_DIR)/plugin/fw_blobs.o: $(PLUGIN_SRC)/fw_blobs.S $(AMD_FW_BINS) $(PLUGIN_DMCUB_DEP)
	@mkdir -p $(dir $@)
	@for f in $(AMD_FW_BINS); do \
	    if [ ! -f "$$f" ]; then \
	        echo "missing $$f: run 'sh tools/fetch_amd_fw.sh'" >&2; exit 1; \
	    fi; \
	done
	@echo "  ASM  plugin/fw_blobs.S (7 AMD containers, whole$(if $(PLUGIN_DMCUB_DEP), + DMCUB))"
	@$(CC) $(ARCH) $(MINOS) -isysroot $(SDK) -x assembler-with-cpp $(PLUGIN_FW_DEFS) -I$(AMD_FW) $(if $(PLUGIN_DMCUB_DEP),-Ifirmware/linux) -c $< -o $@

# The VBIOS (B0) goes in as a generated header; firmware/ and build/ are not committed.
$(VBIOS_HDR): $(VBIOS_ROM) tools/vbios_header.py
	@python3 tools/vbios_header.py $< $@

ifneq ($(RELEASE),1)
$(BUILD_DIR)/plugin/RembrandtGPUPeer.o: $(VBIOS_HDR)
endif

$(BUILD_DIR)/plugin/plugin_start.o: $(LILU)/Library/plugin_start.cpp
	@mkdir -p $(dir $@)
	@echo "  CXX  Lilu/Library/plugin_start.cpp"
	@$(CXX) $(PLUGIN_CXXFLAGS) -c $< -o $@

# The shared, host-tested libraries the plugin uses (src/common).
$(BUILD_DIR)/plugin/%.o: $(COMMON)/%.c
	@mkdir -p $(dir $@)
	@echo "  CC   common/$*.c (plugin)"
	@$(CC) $(KEXT_CFLAGS) -c $< -o $@

$(BUILD_DIR)/plugin/kmod_info.o: $(PLUGIN_SRC)/kmod_info.c
	@mkdir -p $(dir $@)
	@$(CC) $(filter-out -I$(COMMON),$(KEXT_CFLAGS)) $(PLUGIN_DEFS) -c $< -o $@

# 2xz: the Lilu version range and the support matrix must agree. They are in
# two files that nothing links together - the range is an argument to a Lilu
# struct, the matrix is a freestanding header the hosttest owns - so this check
# is the only thing that would catch them drifting apart. It drifted once
# already: the range said Monterey..Sequoia while the machine ran Tahoe, and
# the plugin loaded only because `-lilubetaall` was in boot-args. Rule 26: the
# grep is anchored on the enumerator name, and it is checked against a
# known-present case by requiring EXACTLY one hit for each.
# blset (2xs/2xy): the ORACLE for "can we actually CHANGE the brightness?".
# Boot 249 proved the mechanism (written field read back bit-identical) but
# only ever wrote the value the firmware already had, so the EFFECT is
# unproven. This asks for the change through the documented userspace entry
# point, which is the same chain the System Settings slider uses - so the
# effect can be settled with no boot.
blset: $(OUT)/blset
$(OUT)/blset: tools/blset.m | $(OUT)
	clang -fobjc-arc -O2 -Wall -o $@ $< -framework IOKit -framework CoreFoundation

.PHONY: mtlcave
# 2xz: derive this machine's AMDRadeonX6000MTLDriver cave row. Reads the
# running shared cache, writes src/plugin/mtlcave/darwin<N>.h, and tells you
# the two edits that are deliberately left by hand. Safe to run any time: it
# only reads the cache, and a row it rewrites it also re-verifies.
mtlcave:
	@env -u DYLD_INSERT_LIBRARIES python3 tools/gen_cavepatch.py

# glcave (3gl-d): the OpenGL cave, derived from the GL driver bundle on this
# machine and written to src/common/rb_glcave.h.
glcave:
	@env -u DYLD_INSERT_LIBRARIES python3 tools/gen_glcave.py

.PHONY: osrange
osrange:
	@minname=$$(awk '/#define RB_OS_MIN_DARWIN/ {print $$3}' src/common/rb_osver.h | sed 's/RB_OS_//'); 	 maxname=$$(awk '/#define RB_OS_MAX_DARWIN/ {print $$3}' src/common/rb_osver.h | sed 's/RB_OS_//'); 	 minw=$$(python3 -c "print('$$minname'.capitalize())"); 	 maxw=$$(python3 -c "print('$$maxname'.capitalize())"); 	 n=$$(grep -c "KernelVersion::$$minw,"  src/plugin/kern_start.cpp); 	 m=$$(grep -c "KernelVersion::$$maxw,"  src/plugin/kern_start.cpp); 	 if [ "$$n" != 1 ] || [ "$$m" != 1 ]; then 	   echo "  FAIL rb_osver.h declares $$minw..$$maxw but kern_start.cpp's PluginConfiguration"; 	   echo "       has $$n KernelVersion::$$minw and $$m KernelVersion::$$maxw (want 1 each)."; 	   echo "       The two must agree or the kext's declared range is a fiction."; 	   exit 1; 	 fi; 	 echo "  OSVER declared range $$minw..$$maxw, matrix and PluginConfiguration agree"

plugin: hosttest osrange $(PLUGIN_OBJS) $(PLUGIN_SRC)/Info.plist
	@rm -rf $(PLUGIN_BUNDLE)
	@mkdir -p $(dir $(PLUGIN_BIN))
	@sed -e 's/$$(EXECUTABLE_NAME)/RembrandtGPU/g' -e 's/$$(PRODUCT_NAME)/RembrandtGPU/g' \
	    -e 's/$$(PRODUCT_BUNDLE_IDENTIFIER)/com.rembrandtgpu.plugin/g' \
	    -e 's/$$(MODULE_VERSION)/$(PLUGIN_VER)/g' $(PLUGIN_SRC)/Info.plist > $(PLUGIN_BUNDLE)/Contents/Info.plist
	@plutil -lint -s $(PLUGIN_BUNDLE)/Contents/Info.plist
	@! grep -n '\$$(' $(PLUGIN_BUNDLE)/Contents/Info.plist
	@$(CXX) $(ARCH) $(MINOS) -isysroot $(SDK) -nostdlib -Xlinker -kext \
	    -L$(MKSDK)/Library/x86_64 $(PLUGIN_OBJS) -lkmod -o $(PLUGIN_BIN)
	@# 3fxf: refuse a kext that still references one of OUR OWN symbols as
	@# undefined. `-Xlinker -kext` leaves every undefined symbol for the
	@# kernel linker by design, which is correct for the KPI and silently
	@# fatal for ours: 3fxe deleted `yc_rlc_img` and left a stale `extern`
	@# behind, the link succeeded, `kmutil libraries -p` listed no problem,
	@# and the GOT slot came up holding a wild pointer that page-faulted
	@# 19.4 s into every accelerated boot. The KPI names never match these
	@# patterns, so a hit here is always a dangling reference of ours.
	@if env -u DYLD_INSERT_LIBRARIES nm -u $(PLUGIN_BIN) \
	    | grep -E 'yc_|rbgpu|_rb_|Rembrandt|RBAMD|RBGPU'; then \
	    echo "  FAIL undefined symbol(s) of OUR OWN above - dangling extern"; \
	    rm -f $(PLUGIN_BIN); exit 1; \
	fi
ifneq ($(NOFW),1)
	@# 3fxe: AMD's licence requires its notices to be reproduced in the
	@# materials provided WITH the microcode. A README in the repository does
	@# not travel with a release zip, so the licence goes inside the bundle,
	@# where it survives repackaging by anyone downstream.
	@mkdir -p $(PLUGIN_BUNDLE)/Contents/Resources
	@cp third_party/LICENSE.amdgpu $(PLUGIN_BUNDLE)/Contents/Resources/LICENSE.amdgpu
	@test -s $(PLUGIN_BUNDLE)/Contents/Resources/LICENSE.amdgpu
endif
	@codesign --force --sign - $(PLUGIN_BUNDLE) 2>/dev/null || true
	@echo "  KEXT $(PLUGIN_BUNDLE)"

clean:
	rm -rf $(BUILD_DIR)

# 2y2: FBKEXT_OBJS was missing here, and the compiler had been writing its
# depfiles all along - `-MMD -MP` is in the same CXXFLAGS. So src/fbkext
# objects rebuilt only on the one prerequisite hardcoded into their rule
# ($(FBKEXT_SRC)/RBAMDFramebuffer.hpp) and a change to rb_defaults.h,
# rb_backlight.h, rb_regs.h or any other src/common header silently rebuilt
# NOTHING. Every 2y1/2y2 build happened to touch RBAMDFramebuffer.hpp, which
# is why it never showed; making the three brightness tokens default-on did
# not, and `make fbkext` reported KEXT over a binary whose UUID had not moved.
# Caught only by the UUID check, which is why that check is a hard rule.
-include $(KEXT_OBJS:.o=.d) $(PLUGIN_OBJS:.o=.d) $(FBKEXT_OBJS:.o=.d)

# 2pb: where the display time actually goes. fbperf compares a GPU-side blit
# (the control) against the scanout read path; fbpresent measures the real
# full-screen present path, serialised and pipelined, with CPU-vs-wall so a
# copy can be told apart from a wait. Neither touches hardware.
fbperf:
	@clang -fobjc-arc -O2 -Wall -framework Foundation -framework Metal \
	    -framework CoreGraphics tools/fbperf.m -o $(OUT)/fbperf
	@echo "  OBJC $(OUT)/fbperf"

fbpresent:
	@clang -fobjc-arc -O2 -Wall -framework Cocoa -framework Metal \
	    -framework QuartzCore tools/fbpresent.m -o $(OUT)/fbpresent
	@echo "  OBJC $(OUT)/fbpresent"

# dstream (2xb): the BRIDGE. 2xa measured that an active display stream takes
# RBFBAmtrSets from 0.05-0.08 to 71.30 sets/s, reversibly, with two controls -
# the same rate a connected AnyDesk session gives. This holds such a stream
# open and discards every frame.
#
# CGDisplayStream is marked `unavailable: obsoleted in macOS 15.0` by the SDK,
# so the calls will not compile at all and -Wno-deprecated-declarations does
# not help - but every symbol RESOLVES at runtime here (checked with
# CGMainDisplayID as a positive control and a made-up name as a negative one),
# and AnyDesk requires the same ones. So dstream.m binds them with dlsym.
#
# The .app bundle exists only for TCC: Screen Recording is keyed to a code
# identity, and a bare CLI binary inherits whichever terminal launched it. The
# bundle is ad-hoc signed with a FIXED identifier so the grant survives a
# rebuild of the executable inside it. **A rebuild still rewrites the bundle,
# so re-sign is part of the target, not a manual step** (2x5 lost framepump's
# grant to exactly this).
.PHONY: dstream animtest modeset pubms dmubbl ftbudget holdset tripleset drainset tickset irqtry ihring dmubwdial followdial linkset rbpoke rbvram msipattern mtlname dpcdread dpcdwrite dptrain edidread otgprog strencprog
# 2zn: the DMCUB inbox oracle - reads the locate and the bring-up scan, and
# sends ONE ABM command by name. See tools/dmubbl.m for why it is a tool and
# not the slider.
dmubbl: $(OUT)/dmubbl
$(OUT)/dmubbl: tools/dmubbl.m src/common/rb_phyfsm.h src/common/rb_dmub.h | $(OUT)
	@$(CC) -Wall -Wextra -O2 -fobjc-arc -Isrc/common -framework Foundation -framework IOKit $< -o $@
	@echo "  TOOL  $@"

# 2A2: the 2xo hold as a runtime dial, so the A/B costs no reboot.
holdset: $(OUT)/holdset
$(OUT)/holdset: tools/holdset.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

# 2A0: the frame-time budget - the decomposition that replaces an eighth dial.
tripleset: $(OUT)/tripleset
$(OUT)/tripleset: tools/tripleset.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation

# 2C2: the retire-drain dial - how many times one vblank polls the GPU
# retirement. The instrument for it is metal_probe's queue ladder.
drainset: $(OUT)/drainset
$(OUT)/drainset: tools/drainset.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

# 2C4: the retire-TICK dial. 2C2 attributed the queue ladder to the vblank;
# boot 413 at 60 Hz has the same ladder with a 2.4x longer vblank, so the
# quantum is the retire occasion and when the timer drives, this is its
# period. Same instrument: metal_probe's queue ladder.
subret: $(OUT)/subret
$(OUT)/subret: tools/subret.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

# 3dls: the -rbgpudallinkset runtime dials. Built only; run by the user (root).
linkset: $(OUT)/linkset
$(OUT)/linkset: tools/linkset.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

# 3dpk: the -rbgpudalpoke runtime register dial. Built only; run by the user (root).
# The header path is baked in so the tool resolves names against the 3.1.2 offsets.
rbpoke: $(OUT)/rbpoke
$(OUT)/rbpoke: tools/rbpoke.m third_party/linux-ref/dcn_3_1_2_offset.h | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc \
	      -DRBPOKE_HDR=\"$(CURDIR)/third_party/linux-ref/dcn_3_1_2_offset.h\" \
	      -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

# 3bnd-bz: rbvram, the read-only VRAM dump through RembrandtGPUPeer (-rbgpudalpoke).
# Built by `make tools`; run by the user (root). Packs with src/common/rb_vramdump.h.
rbvram: $(OUT)/rbvram
$(OUT)/rbvram: tools/rbvram.m src/common/rb_vramdump.h src/common/rb_dmubwsub.h | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -Isrc/common -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

# 3bnd-bz: msipattern, the 1:1 device-pixel test pattern on the first external display.
# Built by `make tools`; run by the user. Stays up until Ctrl-C.
msipattern: $(OUT)/msipattern
$(OUT)/msipattern: tools/msipattern.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework Cocoa -framework QuartzCore -framework CoreGraphics
	@echo "  TOOL  $@"

# 3bnd-o: the -rbgpudmubwin runtime dials. Built only; run by the user (root).
followdial: $(OUT)/followdial
$(OUT)/followdial: tools/followdial.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

dmubwdial: $(OUT)/dmubwdial
$(OUT)/dmubwdial: tools/dmubwdial.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

tickset: $(OUT)/tickset
$(OUT)/tickset: tools/tickset.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

irqtry: $(OUT)/irqtry
$(OUT)/irqtry: tools/irqtry.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

ihring: $(OUT)/ihring
$(OUT)/ihring: tools/ihring.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

mtlname: $(OUT)/mtlname
$(OUT)/mtlname: tools/mtlname.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework Metal -framework IOKit -framework CoreFoundation \
	      -framework Foundation
	@echo "  TOOL  $@"

dpcdread: $(OUT)/dpcdread
$(OUT)/dpcdread: tools/dpcdread.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

dptrain: $(OUT)/dptrain
$(OUT)/dptrain: tools/dptrain.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

strencprog: $(OUT)/strencprog
$(OUT)/strencprog: tools/strencprog.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -Isrc/common -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

otgprog: $(OUT)/otgprog
$(OUT)/otgprog: tools/otgprog.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -Isrc/common -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

dpcdwrite: $(OUT)/dpcdwrite
$(OUT)/dpcdwrite: tools/dpcdwrite.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

edidread: $(OUT)/edidread
$(OUT)/edidread: tools/edidread.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

ftbudget: $(OUT)/ftbudget
$(OUT)/ftbudget: tools/ftbudget.m src/common/rb_frametime.h | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -Isrc/common -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation
	@echo "  TOOL  $@"

pubms: $(OUT)/pubms
$(OUT)/pubms: tools/pubms.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework IOKit -framework CoreFoundation -framework Foundation

modeset: $(OUT)/modeset
$(OUT)/modeset: tools/modeset.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework ApplicationServices -framework CoreGraphics \
	      -framework CoreFoundation -framework Foundation

animtest: $(OUT)/animtest
$(OUT)/animtest: tools/animtest.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework AppKit -framework QuartzCore -framework CoreVideo \
	      -framework CoreGraphics -framework CoreFoundation -framework Foundation

vtcaps: $(OUT)/vtcaps
$(OUT)/vtcaps: tools/vtcaps.m | $(OUT)
	clang -O2 -Wall -Wextra -fobjc-arc -o $@ $< \
	      -framework Foundation -framework VideoToolbox -framework CoreMedia \
	      -framework CoreFoundation

vtdec: $(OUT)/vtdec
$(OUT)/vtdec: tools/vtdec.m | $(OUT)
	clang -O2 -Wall -Wextra -fobjc-arc -o $@ $< \
	      -framework Foundation -framework VideoToolbox -framework CoreMedia \
	      -framework CoreVideo -framework CoreFoundation

fbprobe: $(OUT)/fbprobe
$(OUT)/fbprobe: tools/fbprobe.c | $(OUT)
	clang -O2 -Wall -Werror -o $@ $< \
	      -framework IOKit -framework CoreFoundation

# vashim: shadow AMDRadeonVADriver2 bundle for the one-shot whitelist test.
# The user installs build/vashim/AMDRadeonVADriver2.bundle into /Library/GPUBundles.
.PHONY: vashim vashim-test vashim-variants
vashim:
	$(MAKE) -C tools/vashim all
vashim-variants:
	$(MAKE) -C tools/vashim variants
vashim-test:
	$(MAKE) -C tools/vashim test

dstream: $(OUT)/RBDisplayStream.app
$(OUT)/dstream: tools/dstream.m | $(OUT)
	clang -O2 -Wall -Wextra -Wno-deprecated-declarations -fobjc-arc -o $@ $< \
	      -framework CoreGraphics -framework CoreFoundation -framework IOSurface \
	      -framework Foundation -framework ScreenCaptureKit -framework CoreMedia \
	      -framework CoreVideo -framework VideoToolbox
$(OUT)/RBDisplayStream.app: $(OUT)/dstream tools/dstream-Info.plist | $(OUT)
	rm -rf $@
	mkdir -p $@/Contents/MacOS
	cp $(OUT)/dstream $@/Contents/MacOS/RBDisplayStream
	cp tools/dstream-Info.plist $@/Contents/Info.plist
	codesign --force --sign - --identifier com.rembrandtgpu.displaystream $@
	@codesign -dv $@ 2>&1 | grep -E 'Identifier|Signature' | sed 's/^/  /'

# XHCIPoke 2: its own kext, nothing to do with the GPU (src/xhcipoke).
POKE_SRC    := $(PROJ_ROOT)/src/xhcipoke
POKE_BUNDLE := $(OUT)/XHCIPoke.kext
.PHONY: xhcipoke
xhcipoke:
	@rm -rf $(POKE_BUNDLE); mkdir -p $(BUILD_DIR)/xhcipoke $(POKE_BUNDLE)/Contents/MacOS
	@$(CXX) $(KEXT_CXXFLAGS) -c $(POKE_SRC)/XHCIPoke.cpp -o $(BUILD_DIR)/xhcipoke/XHCIPoke.o
	@$(CC) $(KEXT_CFLAGS) -c $(POKE_SRC)/kmod_info.c -o $(BUILD_DIR)/xhcipoke/kmod_info.o
	@cp $(POKE_SRC)/Info.plist $(POKE_BUNDLE)/Contents/Info.plist
	@$(CXX) $(ARCH) $(MINOS) -isysroot $(SDK) -nostdlib -Xlinker -kext \
	    -L$(MKSDK)/Library/x86_64 $(BUILD_DIR)/xhcipoke/*.o -lkmod -o $(POKE_BUNDLE)/Contents/MacOS/XHCIPoke
	@codesign --force --sign - $(POKE_BUNDLE) 2>/dev/null || true
	@kmutil libraries -p $(POKE_BUNDLE) > $(BUILD_DIR)/xhcipoke/libraries.txt 2>&1 || \
	    { cat $(BUILD_DIR)/xhcipoke/libraries.txt; exit 1; }
	@echo "  KEXT $(POKE_BUNDLE)"
