# Builds every folder in user/apps into $(BUILD_DIR)/user/<NAME>.ELF.
# Invoked from the top-level Makefile, which exports CC, CXX, ROOT_DIR, BUILD_DIR.

OUT  := $(BUILD_DIR)/user
OBJ  := $(BUILD_DIR)/obj/user
APPS := $(notdir $(patsubst %/,%,$(wildcard apps/*/)))

# -nostdinc keeps Linux's own headers out; only the compiler's freestanding
# ones (stdint.h, stddef.h, stdarg.h, ...) are added back.
GCC_INCLUDE := $(shell $(CC) -print-file-name=include)

COMMON_FLAGS = -ffreestanding -nostdinc -fno-stack-protector -fcf-protection=none \
               -fno-PIC -fno-PIE -m64 -march=x86-64 -O2 -g -Wall -Wextra -MMD -MP \
               -I$(CURDIR)/libc/include -I$(ROOT_DIR)/include -isystem $(GCC_INCLUDE)
CFLAGS   = -std=gnu11 $(COMMON_FLAGS)
CXXFLAGS = -std=c++20 $(COMMON_FLAGS) -fno-exceptions -fno-rtti \
           -fno-threadsafe-statics -fno-use-cxa-atexit
ASFLAGS  = -m64 -g -MMD -MP
LDFLAGS  = -nostdlib -static -no-pie -Wl,-T,$(CURDIR)/user.ld -Wl,--build-id=none \
           -Wl,-z,max-page-size=0x1000

LIB_SRCS := $(wildcard crt/*.S libc/*.c libc/*.cpp)
LIB_OBJS := $(LIB_SRCS:%=$(OBJ)/%.o)
# Stop gcc from compiling e.g. the loop inside strlen() into a call to strlen().
$(OBJ)/libc/%: COMMON_FLAGS += -fno-tree-loop-distribute-patterns

upper = $(shell echo '$(1)' | tr a-z A-Z)

.PHONY: all
.SECONDARY:
all:

# One set of rules per app: link with debug info, then strip for the disk.
define APP_RULES
$(1)_OBJS := $$(patsubst %,$(OBJ)/%.o,$$(shell find apps/$(1) -name '*.c' -o -name '*.cpp' -o -name '*.S'))
DEPS += $$($(1)_OBJS:.o=.d)
$(OUT)/debug/$(1).elf: $$($(1)_OBJS) $(LIB_OBJS) user.ld Makefile apps/$(1)
	@mkdir -p $$(dir $$@)
	$(CC) $(LDFLAGS) -o $$@ $$($(1)_OBJS) $(LIB_OBJS) -lgcc
$(OUT)/$(call upper,$(1)).ELF: $(OUT)/debug/$(1).elf
	objcopy --strip-all $$< $$@
all: $(OUT)/$(call upper,$(1)).ELF
endef
$(foreach app,$(APPS),$(eval $(call APP_RULES,$(app))))

$(OBJ)/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ)/%.cpp.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ)/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

-include $(DEPS) $(LIB_OBJS:.o=.d)
