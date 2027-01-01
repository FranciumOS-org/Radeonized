# vashim: shadow AMDRadeonVADriver2 shim. Artifacts stay in build/vashim/.
# Native architecture only: the shared-cache VA2 offsets are measured on this
# machine's x86_64 image.
#
# VASHIM_FORCE_ID selects the device-id injected into identify()'s 7-byte
# load. The default 0x73ff maps to class 10; per-class variants are built by
# the `variants` target into build/vashim/classN/.

ROOT    := ../..
VASHIM_FORCE_ID ?= 0x73ff
VASHIM_CLASS_ID ?= 10
VASHIM_IDENT    ?= com.rembrandtgpu.vashim
VASHIM_OUT      ?= $(ROOT)/build/vashim
BUILD   := $(VASHIM_OUT)
BUNDLE  := $(BUILD)/AMDRadeonVADriver2.bundle
BIN     := $(BUNDLE)/Contents/MacOS/AMDRadeonVADriver2
SDK     := $(shell xcrun --show-sdk-path 2>/dev/null)
CC      := xcrun clang

CFLAGS  := -arch x86_64 -mmacosx-version-min=13.0 -O2 -Wall -Wextra -Werror \
           -isysroot $(SDK) -DVASHIM_FORCE_ID=$(VASHIM_FORCE_ID) \
           -DVASHIM_CLASS_ID=$(VASHIM_CLASS_ID)
LDFLAGS := -dynamiclib -Wl,-install_name,/Library/GPUBundles/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2 \
           -Wl,-compatibility_version,1.0 -Wl,-current_version,1.0

# class:device-id:class-index (representative ids from vcn-p2i identify table)
CLASS_VARIANTS := class5:0x731f:5 class6:0x7360:6 class7:0x7347:7 \
                  class8:0x73bf:8 class9:0x73df:9 class10:0x73ff:10

.PHONY: all variants test clean
all: $(BIN) $(BUNDLE)/Contents/Info.plist
	@codesign --force --sign - --identifier $(VASHIM_IDENT) $(BUNDLE)
	@codesign --verify --deep --strict $(BUNDLE) && echo "codesign ok"

$(BIN): shim.c | $(BUNDLE)/Contents/MacOS
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ shim.c

$(BUNDLE)/Contents/Info.plist: Info.plist | $(BUNDLE)/Contents/MacOS
	cp Info.plist $@
	plutil -replace CFBundleIdentifier -string $(VASHIM_IDENT) $@

$(BUNDLE)/Contents/MacOS:
	mkdir -p $@

variants:
	@for v in $(CLASS_VARIANTS); do \
	  cls=$${v%%:*}; rest=$${v#*:}; id=$${rest%%:*}; cid=$${rest#*:}; \
	  echo "=== building $$cls (device-id $$id) ==="; \
	  $(MAKE) VASHIM_OUT=$(ROOT)/build/vashim/$$cls \
	    VASHIM_FORCE_ID=$$id VASHIM_CLASS_ID=$$cid \
	    VASHIM_IDENT=com.rembrandtgpu.vashim.$$cls all || exit 1; \
	done

test: all variants
	$(CC) $(CFLAGS) -o $(BUILD)/vashim_test vashim_test.c
	env -u DYLD_INSERT_LIBRARIES $(BUILD)/vashim_test $(abspath $(BIN)) $(VASHIM_FORCE_ID)
	@for v in $(CLASS_VARIANTS); do \
	  cls=$${v%%:*}; rest=$${v#*:}; id=$${rest%%:*}; \
	  echo "=== testing $$cls (device-id $$id) ==="; \
	  env -u DYLD_INSERT_LIBRARIES $(BUILD)/vashim_test \
	    $(abspath $(ROOT)/build/vashim/$$cls/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2) $$id \
	    || exit 1; \
	done

clean:
	rm -rf $(BUILD)
