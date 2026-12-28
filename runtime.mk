# SPDX-License-Identifier: MPL-2.0
# SQLite is generated from the pinned upstream tree, then linked with its
# memory-only VFS and the Zstandard decoder: the fault titles' reader.
SQLITE_DIR := $(abspath $(BUILD_DIR)/sqlite)
SQLITE_FLAGS := -DSQLITE_OS_OTHER=1 -DSQLITE_THREADSAFE=0 -DSQLITE_TEMP_STORE=3 \
  -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_OMIT_WAL -DSQLITE_OMIT_PROGRESS_CALLBACK \
  -DSQLITE_DEFAULT_MEMSTATUS=0 -DSQLITE_DQS=0 -DSQLITE_MAX_MMAP_SIZE=0
ZSTD_DIR := third_party/zstd/lib
ZSTD_SRC := $(addprefix $(ZSTD_DIR)/,common/debug.c common/entropy_common.c common/error_private.c \
  common/fse_decompress.c common/xxhash.c common/zstd_common.c decompress/huf_decompress.c \
  decompress/zstd_ddict.c decompress/zstd_decompress.c decompress/zstd_decompress_block.c)
RUNTIME_SRC := src/sqlite_memory.c $(ZSTD_SRC)
RUNTIME_FLAGS := -I$(SQLITE_DIR) -I$(ZSTD_DIR) $(SQLITE_FLAGS) -DZSTD_DISABLE_ASM=1 -DZSTD_LEGACY_SUPPORT=0 -DZSTD_NO_TRACE \
  -DDYNAMIC_BMI2=0 -DXXH_NAMESPACE=NBT_DIAG_

$(SQLITE_DIR)/sqlite3.c:
	@mkdir -p $(SQLITE_DIR)
	cd $(SQLITE_DIR) && $(abspath third_party/sqlite)/configure --disable-shared --disable-readline >configure.log
	+$(MAKE) -C $(SQLITE_DIR) sqlite3.c >$(SQLITE_DIR)/generate.log

$(SQLITE_DIR)/sqlite3.h: $(SQLITE_DIR)/sqlite3.c
	@test -f $@

# The compilers are set below in the main Makefile; expansion stays deferred.
define runtime_rules
RUNTIME_$(1) := $$(patsubst %.c,$$(OBJ_DIR)/$(2)/runtime/%.o,$$(RUNTIME_SRC)) $$(OBJ_DIR)/$(2)/runtime/sqlite3.o
$$(OBJ_DIR)/$(2)/runtime/%.o: %.c $$(SQLITE_DIR)/sqlite3.h $$(call stamp,$(3)) runtime.mk
	@mkdir -p $$(dir $$@)
	$$(strip $$($(4))) $$(RUNTIME_FLAGS) -MMD -MP -c $$< -o $$@
$$(OBJ_DIR)/$(2)/runtime/sqlite3.o: $$(SQLITE_DIR)/sqlite3.c $$(SQLITE_DIR)/sqlite3.h $$(call stamp,$(3)) runtime.mk
	@mkdir -p $$(dir $$@)
	$$(strip $$($(4))) $$(RUNTIME_FLAGS) -MMD -MP -c $$< -o $$@
$$(OBJ_DIR)/$(2)/src/fault_text.o: $$(SQLITE_DIR)/sqlite3.h
endef
RUNTIME_ASAN_COMPILE = $(HOST_C_COMPILE) $(ASAN_FLAGS)
$(eval $(call runtime_rules,HOST,host,host-c,HOST_C_COMPILE))
$(eval $(call runtime_rules,ASAN,asan,asan,RUNTIME_ASAN_COMPILE))
$(eval $(call runtime_rules,NATIVE,native,native-c,NATIVE_C_COMPILE))
$(eval $(call runtime_rules,MOD,mod,mod-c,MOD_C_COMPILE))

# With the SDK: the reader's thread ends on its nbt::app::Completion.
$(BUILD_DIR)/fault-probe: tests/fault_probe.cpp $(OBJ_DIR)/host/src/fault_text.o $(RUNTIME_HOST) $(NBT_SDK_HOST_LIBS)
	$(HOST_COMPILE) $^ $(NBT_SDK_HOST_LDLIBS) -o $@
$(BUILD_DIR)/fault-probe-asan: tests/fault_probe.cpp $(OBJ_DIR)/asan/src/fault_text.o $(RUNTIME_ASAN) $(NBT_SDK_ASAN_LIBS)
	$(ASAN_COMPILE) $^ $(NBT_SDK_HOST_LDLIBS) -o $@

$(BUILD_DIR)/ui-probe: tests/ui_probe.cpp $(OBJ_DIR)/host/src/i18n.o $(OBJ_DIR)/host/src/text.o $(NBT_SDK_UI_HOST_LIBS)
	$(HOST_COMPILE) $^ $(NBT_SDK_HOST_LDLIBS) -o $@
$(BUILD_DIR)/ui-probe-asan: tests/ui_probe.cpp $(OBJ_DIR)/asan/src/i18n.o $(OBJ_DIR)/asan/src/text.o $(NBT_SDK_UI_ASAN_LIBS)
	$(ASAN_COMPILE) $^ $(NBT_SDK_HOST_LDLIBS) -o $@
