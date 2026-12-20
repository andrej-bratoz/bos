# Builds every folder in user/apps into $(BUILD_DIR)/user/<NAME>.ELF.
# The name is that of the folder, unless its app.mk gives another one.
# Invoked from the top-level Makefile, which exports CC, CXX, ROOT_DIR, BUILD_DIR.

OUT  := $(BUILD_DIR)/user
OBJ  := $(BUILD_DIR)/obj/user
include apps.mk

# -nostdinc keeps Linux's own headers out; only the compiler's freestanding
# ones (stdint.h, stddef.h, stdarg.h, ...) are added back.
GCC_INCLUDE := $(shell $(CC) -print-file-name=include)

COMMON_FLAGS = -ffreestanding -nostdinc -fno-stack-protector -fcf-protection=none \
               -fno-PIC -fno-PIE -m64 -march=x86-64 -O2 -g -Wall -Wextra -MMD -MP \
               -I$(CURDIR)/libc/include -I$(ROOT_DIR)/common -I$(ROOT_DIR)/include \
               -isystem $(GCC_INCLUDE)
CFLAGS   = -std=gnu11 $(COMMON_FLAGS)
CXXFLAGS = -std=c++20 $(COMMON_FLAGS) -fno-exceptions -fno-rtti \
           -fno-threadsafe-statics -fno-use-cxa-atexit
ASFLAGS  = -m64 -g -MMD -MP
LDFLAGS  = -nostdlib -static -no-pie -Wl,-T,$(CURDIR)/user.ld -Wl,--build-id=none \
           -Wl,-z,max-page-size=0x1000

LIB_SRCS := $(wildcard crt/*.S libc/*.c libc/*.cpp)
LIB_OBJS := $(LIB_SRCS:%=$(OBJ)/%.o)
# Code shared with the kernel, compiled here with the user flags. An archive, so
# only programs that draw get the graphics code and the font.
COMMON_SRCS := $(shell cd $(ROOT_DIR) && find common -name '*.c' -o -name '*.cpp') $(wildcard libcommon/*.cpp)
COMMON_OBJS := $(COMMON_SRCS:%=$(OBJ)/%.o)
COMMON_LIB  := $(OBJ)/libcommon.a
# Stop gcc from compiling e.g. the loop inside strlen() into a call to strlen().
$(OBJ)/libc/% $(OBJ)/common/base/cstring.c.o: COMMON_FLAGS += -fno-tree-loop-distribute-patterns

# Names must work on a FAT disk, and two programs can't share one.
$(foreach app,$(APP_FOLDERS),$(if $(shell echo '$($(app)_NAME)' | grep -xE '[A-Z0-9_-]{1,8}'),,\
    $(error user/apps/$(app): the name "$($(app)_NAME)" must be 1 to 8 letters, digits, - or _. Set APP_NAME in its app.mk)))
$(foreach app,$(APP_FOLDERS),$(if $(word 2,$(filter $($(app)_NAME),$(APP_NAMES))),\
    $(error user/apps/$(app): there is another program called $($(app)_NAME))))

lower = $(shell echo '$(1)' | tr A-Z a-z)

.PHONY: all
.SECONDARY:
all:

# One set of rules per app: link with debug info, then strip for the disk.
# $(1) = folder, $(2) = name in lower case.
define APP_RULES
$(1)_SRCS  := $$(shell find apps/$(1) -name '*.c' -o -name '*.cpp' -o -name '*.S')
$(1)_SRCS  := $$(sort $$(filter-out $$($(1)_EXCLUDE:%=apps/$(1)/%),$$($(1)_SRCS)))
$(1)_OBJS  := $$($(1)_SRCS:%=$(OBJ)/%.o)
$(1)_FLAGS := $$($(1)_INCLUDE:%=-I$(CURDIR)/apps/$(1)/%) $$($(1)_FLAGS)
ifeq ($$($(1)_SRCS),)
$$(error user/apps/$(1) has no .c, .cpp or .S file: add one, or delete the folder)
endif

# Holds the name, the flags and the list of files. Only written when they differ from last time,
# and everything depends on it, so any change in app.mk rebuilds the app.
$(1)_STAMP := $(OBJ)/apps/$(1)/settings
$(1)_SETTINGS := $$(strip $(2) : $$($(1)_FLAGS) : $$($(1)_SRCS))
ifneq ($$(strip $$(file <$$($(1)_STAMP))),$$($(1)_SETTINGS))
$$(shell mkdir -p $(OBJ)/apps/$(1))
$$(file >$$($(1)_STAMP),$$($(1)_SETTINGS))
endif

$(OBJ)/apps/$(1)/%: COMMON_FLAGS += $$($(1)_FLAGS)
$$($(1)_OBJS): $$($(1)_STAMP)
DEPS += $$($(1)_OBJS:.o=.d)
$(OUT)/debug/$(2).elf: $$($(1)_OBJS) $$($(1)_STAMP) $(LIB_OBJS) $(COMMON_LIB) user.ld Makefile
	@mkdir -p $$(dir $$@)
	$(CC) $(LDFLAGS) -o $$@ $$($(1)_OBJS) $(LIB_OBJS) $(COMMON_LIB) -lgcc
$(OUT)/$($(1)_NAME).ELF: $(OUT)/debug/$(2).elf
	objcopy --strip-all $$< $$@
all: $(OUT)/$($(1)_NAME).ELF
endef
$(foreach app,$(APP_FOLDERS),$(eval $(call APP_RULES,$(app),$(call lower,$($(app)_NAME)))))

$(COMMON_LIB): $(COMMON_OBJS)
	rm -f $@
	ar rcs $@ $^

$(OBJ)/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/%.cpp.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ)/common/%.c.o: $(ROOT_DIR)/common/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/common/%.cpp.o: $(ROOT_DIR)/common/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ)/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

-include $(DEPS) $(LIB_OBJS:.o=.d) $(COMMON_OBJS:.o=.d)
