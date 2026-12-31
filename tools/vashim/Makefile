# vashim: shadow AMDRadeonVADriver2 shim. Artifacts stay in build/vashim/.
# Native architecture only: the shared-cache VA2 offsets are measured on this
# machine's x86_64 image.

ROOT    := ../..
BUILD   := $(ROOT)/build/vashim
BUNDLE  := $(BUILD)/AMDRadeonVADriver2.bundle
BIN     := $(BUNDLE)/Contents/MacOS/AMDRadeonVADriver2
SDK     := $(shell xcrun --show-sdk-path 2>/dev/null)
CC      := xcrun clang

CFLAGS  := -arch x86_64 -mmacosx-version-min=13.0 -O2 -Wall -Wextra -Werror -isysroot $(SDK)
LDFLAGS := -dynamiclib -Wl,-install_name,/Library/GPUBundles/AMDRadeonVADriver2.bundle/Contents/MacOS/AMDRadeonVADriver2 \
           -Wl,-compatibility_version,1.0 -Wl,-current_version,1.0

.PHONY: all test clean
all: $(BIN) $(BUNDLE)/Contents/Info.plist
	@codesign --force --sign - --identifier com.rembrandtgpu.vashim $(BUNDLE)
	@codesign --verify --deep --strict $(BUNDLE) && echo "codesign ok"

$(BIN): shim.c | $(BUNDLE)/Contents/MacOS
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ shim.c

$(BUNDLE)/Contents/Info.plist: Info.plist | $(BUNDLE)/Contents/MacOS
	cp Info.plist $@

$(BUNDLE)/Contents/MacOS:
	mkdir -p $@

test: all
	$(CC) $(CFLAGS) -o $(BUILD)/vashim_test vashim_test.c
	env -u DYLD_INSERT_LIBRARIES $(BUILD)/vashim_test $(abspath $(BIN))

clean:
	rm -rf $(BUILD)
