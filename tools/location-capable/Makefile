KEXT_NAME       := LocationCapable
BUILD_DIR       := build
KEXT_BUNDLE     := $(BUILD_DIR)/$(KEXT_NAME).kext
MACOS_DIR       := $(KEXT_BUNDLE)/Contents/MacOS
BIN             := $(MACOS_DIR)/$(KEXT_NAME)
OBJ             := $(BUILD_DIR)/$(KEXT_NAME).o
START_OBJ       := $(BUILD_DIR)/plugin_start.o
KMOD_OBJ        := $(BUILD_DIR)/kmod_info.o

SDK_DIR         := /Users/mou7s/WhateverXe/MacKernelSDK
HEADERS         := $(SDK_DIR)/Headers
LIBKMOD         := $(SDK_DIR)/Library/x86_64/libkmod.a
LILU_RES        := /Users/mou7s/WhateverXe/Lilu.kext/Contents/Resources

CLANG           := /usr/bin/clang
CLANGXX         := /usr/bin/clang++

ARCH_FLAGS      := -arch x86_64 -mmacosx-version-min=11.0
COMMON_FLAGS    := $(ARCH_FLAGS) -mkernel -nostdinc -fno-builtin \
                   -fno-common -DKERNEL -DKERNEL_PRIVATE \
                   -DDRIVER_PRIVATE -DAPPLE -DNeXT \
                   -DPRODUCT_NAME=$(KEXT_NAME) -DMODULE_VERSION=1.0.0 \
                   -DLILU_KEXTPATCH_SUPPORT=1 -DLILU_USERPATCH_SUPPORT=1 \
                   -isystem $(HEADERS) -isystem $(LILU_RES) -O2 -Wall -Wextra -Werror

CXXFLAGS        := $(COMMON_FLAGS) -fapple-kext -std=c++17 -fno-exceptions -fno-rtti \
                   -fno-threadsafe-statics

.PHONY: all clean

all: $(KEXT_BUNDLE)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR) $(MACOS_DIR)

$(OBJ): LocationCapable.cpp | $(BUILD_DIR)
	$(CLANGXX) $(CXXFLAGS) -c $< -o $@

$(START_OBJ): $(LILU_RES)/Library/plugin_start.cpp | $(BUILD_DIR)
	$(CLANGXX) $(CXXFLAGS) -c $< -o $@

$(KMOD_OBJ): | $(BUILD_DIR)
	@printf '%s\n' \
	  '#include <mach/mach_types.h>' \
	  'extern kern_return_t LocationCapable_kern_start(kmod_info_t *, void *);' \
	  'extern kern_return_t LocationCapable_kern_stop(kmod_info_t *, void *);' \
	  'KMOD_EXPLICIT_DECL(org.redmibook.LocationCapable, "1.0.0", LocationCapable_kern_start, LocationCapable_kern_stop)' \
	  '__private_extern__ kmod_start_func_t *_realmain = 0;' \
	  '__private_extern__ kmod_stop_func_t *_antimain = 0;' \
	  '__private_extern__ int _kext_apple_cc = __APPLE_CC__;' \
	  > $(BUILD_DIR)/kmod_info.c
	$(CLANG) $(COMMON_FLAGS) -c $(BUILD_DIR)/kmod_info.c -o $@

$(BIN): $(OBJ) $(START_OBJ) $(KMOD_OBJ)
	$(CLANGXX) $(ARCH_FLAGS) -Xlinker -kext -nostdlib -o $@ $(OBJ) $(START_OBJ) $(KMOD_OBJ) $(LIBKMOD)

$(KEXT_BUNDLE): $(BIN) Info.plist
	cp Info.plist $(KEXT_BUNDLE)/Contents/Info.plist
	chmod 755 $(KEXT_BUNDLE) $(KEXT_BUNDLE)/Contents $(MACOS_DIR) $(BIN)
	chmod 644 $(KEXT_BUNDLE)/Contents/Info.plist

clean:
	rm -rf $(BUILD_DIR)
