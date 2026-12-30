# SPDX-License-Identifier: MPL-2.0
# Diagnostics for NBT Manager. Targets:
#   host              build/nbt-diagnostics-host (Linux, X11)
#   test              the Python tests (the host build started as NBT Manager
#                     starts it, the package, the notices)
#   test-asan         the launches under AddressSanitizer and UBSan
#   check-static-init nothing of ours runs before main
#   notice            legal/NOTICE.txt (notice-check: it is current)
#   text              src/text.* and src/fonts from text/ (the SDK's ui_text.py,
#                     make_ui_fonts.py; NOTO_CJK); `make test` checks both
#   title-fonts       src/fault_fonts: the fault titles' characters (NOTO_CJK)
# For the head unit, with the NBT toolchain, in the form FORM names:
#   module            build/nbt-diagnostics.so, loaded into NBT Manager's nbt-runner
#   guest             build/nbt-diagnostics.guest, nbt-runner's child process: the
#                     form GPL or LGPL code needs
#   native            build/nbt-diagnostics-native, a program of its own, without
#                     the runner; native-check: its imports exist on the car
#   vm-test           FORM's payload in the SDK's VM
#   package           FORM's signed package (APP_KEY; APP_VERSION, APP_SEQ)
# QNX_CPU=x86 BUILD_DIR=build/x86 builds them for the NBT (the same
# sources; its package is diagnostics-<version>-x86.nbt, platform qnx6.5-x86).
#   fault-assets      the fault title assets (data/fault_text/assets, git LFS)
#   format, clean
SHELL := /bin/bash

# The application's id, as in release/package.args.
APP := diagnostics
# The form the package carries: module, guest or native (README, "The form").
FORM ?= module

BUILD_DIR ?= build
OBJ_DIR := $(BUILD_DIR)/obj

APP_VERSION ?= 0.0.1
APP_SEQ ?= 1
APP_KEY ?=
# Sibling NBTFoundry checkouts; override as needed. The SDK is built into
# $(BUILD_DIR)/sdk; the manager is only needed for packaging.
NBT_SDK_DIR ?= ../sdk
NBT_MGR_DIR ?= ../manager
CC ?= gcc
CXX ?= g++
PYTHON ?= python3

NBT_SDK_BUILD_DIR := $(abspath $(BUILD_DIR))/sdk
include $(NBT_SDK_DIR)/nbt-sdk.mk
# Each kind of object rebuilds when its compile command changes (the SDK's
# nbt-stamp.mk; the stamps are written at the end of this file).
stamp = $(OBJ_DIR)/$(1).stamp
ifeq ($(value nbt_stamp),)
$(error $(NBT_SDK_ROOT) has no nbt-stamp.mk: update that SDK checkout)
endif

# --- Our sources: the screens, the texts (text/, generated), the fonts of
# their Chinese, Japanese and Korean characters and of the fault titles (generated,
# C). The UI kit, its fonts and LVGL come from the SDK (NBT_SDK_UI_*). ---
APP_SRC := src/main.cpp src/i18n.cpp src/text.cpp src/units.cpp src/choice.cpp src/scanner.cpp \
	src/phone_page.cpp src/screen.cpp src/fault_fonts.cpp src/obd.cpp src/fault_text.cpp src/generated/obd_text.cpp
FONT_SRC := $(sort $(wildcard src/fonts/*.c) $(wildcard src/fault_fonts/*.c))
APP_INC := -I$(BUILD_DIR)/sqlite -Ithird_party/zstd/lib $(NBT_SDK_INC) $(NBT_SDK_UI_INC) -Isrc
APP_CXXFLAGS := -std=c++11 -O2 -Wall -Wextra -Werror -fno-exceptions -fno-rtti $(CXXFLAGS)
ASAN_FLAGS := -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
objs = $(patsubst %.cpp,$(OBJ_DIR)/$(1)/%.o,$(2))
font_objs = $(patsubst %.c,$(OBJ_DIR)/$(1)/%.o,$(FONT_SRC))

# NF_DIAGNOSTICS_TESTING: what only the tests ask of the desktop builds
# (NBT_TEST_FAULT_TITLES_HOLD, src/fault_text.cpp); no head-unit build has it.
# The C of others (SQLite, Zstandard) and the fonts' data: their warnings
# are not ours, -w.
HOST_COMPILE = $(CXX) $(APP_INC) $(APP_CXXFLAGS) -DNF_DIAGNOSTICS_TESTING
ASAN_COMPILE = $(HOST_COMPILE) $(ASAN_FLAGS)
HOST_C_COMPILE = $(CC) -std=gnu99 -O2 -w $(NBT_SDK_INC) $(NBT_SDK_UI_INC) $(CFLAGS)

HOST_APP := $(BUILD_DIR)/nbt-$(APP)-host
ASAN_APP := $(BUILD_DIR)/nbt-$(APP)-asan
# The tests name the build they start in NBT_<APP>_APP.
APP_ENV := NBT_$(shell echo $(APP) | tr a-z- A-Z_)_APP

.PHONY: all host test test-asan check-static-init format module guest native native-check vm-test package \
	text title-fonts notice notice-check fault-assets package-assets vm-languages clean

all: host test

# The fault titles' reader (SQLite, Zstandard), for every build.
include runtime.mk

# --- Host (Linux, X11) ---
$(OBJ_DIR)/host/%.o: %.cpp $(call stamp,host)
	@mkdir -p $(dir $@)
	$(HOST_COMPILE) -MMD -MP -c $< -o $@

$(OBJ_DIR)/host/%.o: %.c $(call stamp,host-c)
	@mkdir -p $(dir $@)
	@$(HOST_C_COMPILE) -MMD -MP -c $< -o $@

$(HOST_APP): $(call objs,host,$(APP_SRC)) $(call font_objs,host) $(RUNTIME_HOST) $(NBT_SDK_UI_HOST_LIBS)
	$(CXX) $^ $(LDFLAGS) $(NBT_SDK_HOST_LDLIBS) -o $@

host: $(HOST_APP)

# --- Sanitizer build ---
$(OBJ_DIR)/asan/%.o: %.cpp $(call stamp,asan)
	@mkdir -p $(dir $@)
	$(ASAN_COMPILE) -MMD -MP -c $< -o $@

# The fonts are data: one build serves the desktop and the sanitizer.
$(ASAN_APP): $(call objs,asan,$(APP_SRC)) $(call font_objs,host) $(RUNTIME_ASAN) $(NBT_SDK_UI_ASAN_LIBS)
	$(CXX) $(ASAN_FLAGS) $^ $(LDFLAGS) $(NBT_SDK_HOST_LDLIBS) -o $@

# --- Texts: text/*.txt into C++, their Chinese, Japanese and Korean characters into
# fonts on the kit's Latin ones (Noto Sans CJK: a distribution's
# fonts-noto-cjk). The fault titles' fonts come from the title databases
# (tools/make_title_fonts.py). Generated files are committed; the tests check
# them. ---
NOTO_CJK ?= /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc
UI_TEXT = $(PYTHON) $(NBT_SDK_ROOT)/tools/ui_text.py --catalog text --header src/text.hpp \
	--source src/text.cpp --namespace diagnostics --guard NF_DIAGNOSTICS_TEXT_HPP --all
UI_FONTS = $(PYTHON) $(NBT_SDK_ROOT)/tools/make_ui_fonts.py --catalog text --out src/fonts

text:
	$(UI_TEXT)
	$(UI_FONTS) --kit-latin --cjk "$(NOTO_CJK)" --prefix diagnostics_fonts

title-fonts:
	$(PYTHON) tools/make_title_fonts.py --cjk "$(NOTO_CJK)"

# --- Tests ---
SHUTDOWN_SRC := tests/shutdown_test.cpp src/scanner.cpp src/units.cpp src/i18n.cpp src/text.cpp \
	src/obd.cpp src/fault_text.cpp src/generated/obd_text.cpp
SHUTDOWN_WRAP := -Wl,--wrap=pthread_create,--wrap=pthread_cond_timedwait,--wrap=clock_gettime
$(BUILD_DIR)/shutdown-test: $(call objs,host,$(SHUTDOWN_SRC)) $(RUNTIME_HOST) $(NBT_SDK_UI_HOST_LIBS)
	$(CXX) $^ $(LDFLAGS) $(SHUTDOWN_WRAP) $(NBT_SDK_HOST_LDLIBS) -o $@

$(BUILD_DIR)/shutdown-test-asan: $(call objs,asan,$(SHUTDOWN_SRC)) $(RUNTIME_ASAN) $(NBT_SDK_UI_ASAN_LIBS)
	$(CXX) $(ASAN_FLAGS) $^ $(LDFLAGS) $(SHUTDOWN_WRAP) $(NBT_SDK_HOST_LDLIBS) -o $@

# The units Read all reads (src/choice.cpp): turning them on and off, its file.
CHOICE_SRC := tests/choice_test.cpp src/choice.cpp src/units.cpp src/i18n.cpp src/text.cpp \
	src/obd.cpp src/fault_text.cpp src/generated/obd_text.cpp
$(BUILD_DIR)/choice-test: $(call objs,host,$(CHOICE_SRC)) $(RUNTIME_HOST) $(NBT_SDK_UI_HOST_LIBS)
	$(CXX) $^ $(LDFLAGS) $(NBT_SDK_HOST_LDLIBS) -o $@

$(BUILD_DIR)/choice-test-asan: $(call objs,asan,$(CHOICE_SRC)) $(RUNTIME_ASAN) $(NBT_SDK_UI_ASAN_LIBS)
	$(CXX) $(ASAN_FLAGS) $^ $(LDFLAGS) $(NBT_SDK_HOST_LDLIBS) -o $@

test: host $(BUILD_DIR)/fault-probe $(BUILD_DIR)/ui-probe $(BUILD_DIR)/shutdown-test $(BUILD_DIR)/choice-test
	$(UI_TEXT) --check
	$(UI_FONTS) --check
	timeout 10s $(BUILD_DIR)/shutdown-test
	$(BUILD_DIR)/choice-test
	$(APP_ENV)=$(abspath $(HOST_APP)) NBT_MGR_DIR=$(abspath $(NBT_MGR_DIR)) NBT_SDK_DIR=$(NBT_SDK_ROOT) \
		NBT_APP_FORM=$(FORM) $(PYTHON) -m unittest discover -s tests -v

test-asan: $(ASAN_APP) $(BUILD_DIR)/fault-probe-asan $(BUILD_DIR)/ui-probe-asan $(BUILD_DIR)/shutdown-test-asan \
		$(BUILD_DIR)/choice-test-asan
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 timeout 10s $(BUILD_DIR)/shutdown-test-asan
	ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 $(BUILD_DIR)/choice-test-asan
	ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		$(APP_ENV)=$(abspath $(ASAN_APP)) $(PYTHON) -m unittest discover -s tests -v -k Launch -k FaultCodes -k FaultCatalogues -k Ui

# Our objects only: the fonts are C data.
check-static-init: $(call objs,host,$(APP_SRC))
	@set -e; \
	for obj in $^; do \
		ctors="$$(readelf -S "$$obj" | awk '/\.init_array|\.ctors/ {print $$2}')"; \
		if test -n "$$ctors"; then \
			echo "ERROR: static constructor section in $$obj: $$ctors"; exit 1; \
		fi; \
	done; \
	echo "OK: no .init_array/.ctors in our objects"
	+@$(NBT_SDK_MAKE) check-static-init

format:
	clang-format -i $(filter-out src/text.%,$(wildcard src/*.cpp src/*.hpp))

# --- The head unit: built with the NBT toolchain ("make -C ../sdk toolchain"
# once; sdk/docs/native-apps.md). ---

# With the runner: the same objects link as a module, loaded into NBT
# Manager's nbt-runner, or as a guest, the runner's child process.
MOD_APP := $(BUILD_DIR)/nbt-$(APP).so
GUEST_APP := $(BUILD_DIR)/nbt-$(APP).guest
# The SPDX licence of our objects: the code's, the fonts' (OFL-1.1), Zstandard's
# (BSD-3-Clause) and SQLite's (blessing); the link checks it, and refuses GPL
# or LGPL code in a module. The SDK's (the kit, LVGL, its fonts) are its own.
APP_LICENSE := MPL-2.0 AND OFL-1.1 AND BSD-3-Clause AND blessing
MOD_COMPILE = $(NBT_MOD_CXX) $(NBT_MOD_CXXFLAGS) -O2 -std=c++11 -Wall -Wextra -Werror -fno-exceptions \
	-fno-rtti $(APP_INC)
MOD_C_COMPILE = $(NBT_MOD_CC) $(NBT_MOD_CFLAGS) -std=gnu99 -O2 -w $(NBT_SDK_INC) $(NBT_SDK_UI_INC)

$(OBJ_DIR)/mod/%.o: %.cpp $(call stamp,mod) | nbt-sdk-mod
	@mkdir -p $(dir $@)
	$(MOD_COMPILE) -MMD -MP -c $< -o $@

$(OBJ_DIR)/mod/%.o: %.c $(call stamp,mod-c) | nbt-sdk-mod
	@mkdir -p $(dir $@)
	@$(MOD_C_COMPILE) -MMD -MP -c $< -o $@

MOD_OBJ := $(call objs,mod,$(APP_SRC)) $(call font_objs,mod) $(RUNTIME_MOD)

$(MOD_APP): $(MOD_OBJ) $(NBT_SDK_MOD_DEPS)
	$(call nbt_module_link,$@,$(MOD_OBJ),$(APP_LICENSE))

$(GUEST_APP): $(MOD_OBJ) $(NBT_SDK_MOD_DEPS)
	$(call nbt_guest_link,$@,$(MOD_OBJ),$(APP_LICENSE))

module: $(MOD_APP)
guest: $(GUEST_APP)

# Without the runner: the toolchain's target for the head unit's own system.
# The car's libraries come as link stubs; the program links the real ones
# when it starts.
NATIVE_APP := $(BUILD_DIR)/nbt-$(APP)-native
NATIVE_COMPILE = $(NBT_QNX_CXX) $(NBT_QNX_CXXFLAGS) $(NBT_QNX_SDK_INC) $(APP_INC) $(APP_CXXFLAGS)
NATIVE_C_COMPILE = $(NBT_QNX_CC) $(NBT_QNX_CFLAGS) -std=gnu99 -O2 -w $(NBT_SDK_INC) $(NBT_SDK_UI_INC)

$(OBJ_DIR)/native/%.o: %.cpp $(call stamp,native)
	@mkdir -p $(dir $@)
	$(NATIVE_COMPILE) -MMD -MP -c $< -o $@

$(OBJ_DIR)/native/%.o: %.c $(call stamp,native-c)
	@mkdir -p $(dir $@)
	@$(NATIVE_C_COMPILE) -MMD -MP -c $< -o $@

$(NATIVE_APP)-unstripped: $(call objs,native,$(APP_SRC)) $(call font_objs,native) $(RUNTIME_NATIVE) $(NBT_SDK_UI_QNX_LIBS)
	$(call nbt_qnx_link,$@,$(filter %.o %.a,$^),$(NBT_SDK_QNX_LDLIBS))

$(NATIVE_APP): $(NATIVE_APP)-unstripped
	$(NBT_LLVM_BIN)/llvm-strip -o $@ $<
	@size=$$(stat -c %s $@); echo "$@: $$((size / 1024)) KiB ($$size bytes; a package holds 64 MiB)"

native: $(NATIVE_APP)

# The program's imports must exist on the car (CAR_SYSROOT: a sysroot of the
# release the car runs; skipped without); its window library calls its kdMain.
# (A module or a guest was checked when it was linked.)
CAR_SYSROOT ?=
native-check: native
	@$(NBT_LLVM_BIN)/llvm-nm -D --defined-only $(NATIVE_APP)-unstripped | grep -qw kdMain \
		|| { echo "$(NATIVE_APP): kdMain is not exported"; exit 1; }
	@if test -d "$(CAR_SYSROOT)"; then \
		$(PYTHON) $(NBT_SDK_ROOT)/tools/check_qnx_imports.py --sysroot "$(CAR_SYSROOT)" \
			--readelf $(NBT_MOD_READELF) $(NATIVE_APP)-unstripped; \
	else echo "skipped: CAR_SYSROOT names no sysroot of the car's system"; fi

PAYLOAD_module := $(MOD_APP)
PAYLOAD_guest := $(GUEST_APP)
PAYLOAD_native := $(NATIVE_APP)
PAYLOAD := $(PAYLOAD_$(FORM))
ifeq ($(PAYLOAD),)
$(error FORM is module, guest or native, not "$(FORM)")
endif

# --- The payload in the SDK's VM under QEMU (no GPU, no sound;
# sdk/docs/native-apps.md for what it needs): the health check, and with the
# runner (which fakes both) a user launch that must draw frames and stop
# cleanly. ---
VM_PROGRAM := $(if $(filter native,$(FORM)),$(notdir $(PAYLOAD)),nbt-runner --nbt-payload /proc/boot/$(notdir $(PAYLOAD)))
VM_FILES := $(PAYLOAD) $(if $(filter native,$(FORM)),,$(NBT_SDK_RUNNER))
VM_SLAY := -c "slay -s TERM $(if $(filter native,$(FORM)),$(notdir $(PAYLOAD)),nbt-runner)" -c "waitfor /none 3"
VM_TITLES := data/fault_text/assets/en.sqlite.zst data/fault_text/assets/fr.sqlite.zst
VM_USER := NBT_LAUNCH=user NBT_SURFACE=5 NBT_RUNNER_FAKE_GL=1 NBT_RUNNER_FAKE_CHANNELS=1
# The pages must be the desktop's, every byte (the SDK's NEON LVGL on NBT EVO,
# its portable path on the NBT): tools/first_frame.py runs the desktop build's
# health check for their digests. The fault titles are read after ready: 6 s
# for two catalogues in the VM, so the health check gets 20 s to log them.
# With the runner, a third start is stopped 1 s in, its first catalogue half
# unpacked: longer than closing waits, so it ends on _exit. No start may
# crash, that one included (NBT EVO, 0.17.1: fflush(NULL) before _exit).
# (The x86 VM, on KVM, may unpack the catalogue in time.)
VM_LOG := $(BUILD_DIR)/vm-test.log
VM_BUSY_EXIT := $(if $(filter x86,$(QNX_CPU)),,-x 'titles: still busy while closing; finishing exit')
vm-test: $(VM_FILES) $(HOST_APP) $(VM_TITLES)
	frames="$$(NBT_LANGUAGE=fr $(PYTHON) tools/first_frame.py $(HOST_APP))" && test -n "$$frames" && \
	expect=() && while IFS= read -r line; do expect+=(-x "$$line"); done <<< "$$frames" && \
	QEMU_RUN_SECS=120 QEMU_KEEP_LOG=$(VM_LOG) $(NBT_SDK_VM_RUN) \
		-c "NBT_LAUNCH=check NBT_DATA_DIR=/dev/shmem NBT_ASSETS_DIR=/proc/boot NBT_LANGUAGE=fr $(VM_PROGRAM) &" \
		-c "waitfor /none 20" $(VM_SLAY) \
		$(if $(filter native,$(FORM)),,-c "$(VM_USER) NBT_DATA_DIR=/dev/shmem $(VM_PROGRAM) &" \
			-c "waitfor /none 10" $(VM_SLAY) -x 'fake-(gl|video): closed: [1-9][0-9]* frames' \
			-c "$(VM_USER) NBT_DATA_DIR=/dev/shmem NBT_ASSETS_DIR=/proc/boot NBT_LANGUAGE=fr $(VM_PROGRAM) &" \
			-c "waitfor /none 1" $(VM_SLAY) $(VM_BUSY_EXIT)) \
		-x 'ready, 1280x480' -x 'fault titles: fr, English available' "$${expect[@]}" \
		$(VM_FILES) $(VM_TITLES)
	@! grep -a 'FATAL sig=' $(VM_LOG) || { echo "vm-test: a start crashed"; exit 1; }

# Every language's pages, the car's against the desktop's (Chinese, Japanese
# and Korean glyphs drawn too).
vm-languages: $(VM_FILES) $(HOST_APP)
	$(PYTHON) tools/check_language_frames.py --host $(HOST_APP) --program "$(VM_PROGRAM)" \
		--sdk $(NBT_SDK_ROOT) $(VM_FILES)

# --- The fault title assets: one compressed runtime database per language,
# from data/fault_text (git LFS; --assets of the package writer takes the
# folder). ---
fault-assets:
	$(PYTHON) tools/make_fault_assets.py

# --- The signed package: release/package.args describes it for both head
# units. QNX_CPU=x86: the NBT's, platform qnx6.5-x86. ---
PACKAGE_INPUT ?= $(PAYLOAD)
PACKAGE := $(BUILD_DIR)/$(APP)-$(APP_VERSION)$(if $(filter x86,$(QNX_CPU)),-x86).nbt
PACKAGE_ARGS := @release/package.args $(if $(filter x86,$(QNX_CPU)),--platform qnx6.5-x86)

package-assets:
	$(PYTHON) tools/prepare_fault_assets.py --out $(BUILD_DIR)/fault-assets

package: $(PACKAGE_INPUT) package-assets
	@test -f "$(APP_KEY)" || { echo "APP_KEY must name the RSA signing key"; exit 1; }
	@test -f "$(NBT_MGR_DIR)/tools/package.py" || { echo "NBT_MGR_DIR=$(NBT_MGR_DIR) has no tools/package.py"; exit 1; }
	rm -f $(PACKAGE)
	$(PYTHON) $(NBT_MGR_DIR)/tools/package.py $(PACKAGE_ARGS) \
		--version "$(APP_VERSION)" \
		--assets $(BUILD_DIR)/fault-assets \
		--sequence "$(APP_SEQ)" \
		--key "$(APP_KEY)" \
		--output $(PACKAGE) \
		$(PACKAGE_INPUT)

# legal/NOTICE.txt (tools/make_notice.py): again when a dependency, the SDK
# or the toolchain changes; `make test` fails until then.
notice:
	NBT_SDK_DIR=$(NBT_SDK_ROOT) NBT_TOOLCHAIN=$(NBT_TOOLCHAIN) $(PYTHON) tools/make_notice.py

notice-check:
	NBT_SDK_DIR=$(NBT_SDK_ROOT) NBT_TOOLCHAIN=$(NBT_TOOLCHAIN) $(PYTHON) tools/make_notice.py --check

clean:
	rm -rf $(BUILD_DIR)

DEPS := $(shell find $(OBJ_DIR) -name '*.d' 2>/dev/null)
-include $(DEPS)

$(call nbt_stamp,$(call stamp,host),$(HOST_COMPILE),$(CXX))
$(call nbt_stamp,$(call stamp,asan),$(ASAN_COMPILE),$(CXX))
$(call nbt_stamp,$(call stamp,host-c),$(HOST_C_COMPILE),$(CC))
$(call nbt_stamp,$(call stamp,mod),$(MOD_COMPILE),,$(NBT_TOOLCHAIN)/VERSION)
$(call nbt_stamp,$(call stamp,mod-c),$(MOD_C_COMPILE),,$(NBT_TOOLCHAIN)/VERSION)
$(call nbt_stamp,$(call stamp,native),$(NATIVE_COMPILE),,$(NBT_TOOLCHAIN)/VERSION)
$(call nbt_stamp,$(call stamp,native-c),$(NATIVE_C_COMPILE),,$(NBT_TOOLCHAIN)/VERSION)
