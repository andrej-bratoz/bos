# Builds every folder in user/apps into $(BUILD_DIR)/user/<name>.exe, and every
# folder in user/libex into $(BUILD_DIR)/user/<name>.lib, a static library.
# The name is that of the folder, unless its app.mk or lib.mk gives another one.
# Invoked from the top-level Makefile, which exports CC, CXX, ROOT_DIR, BUILD_DIR.

OUT  := $(BUILD_DIR)/user
OBJ  := $(BUILD_DIR)/obj/user
include apps.mk

# -nostdinc keeps Linux's own headers out; only the compiler's freestanding
# ones (stdint.h, stddef.h, stdarg.h, ...) are added back.
GCC_INCLUDE := $(shell $(CC) -print-file-name=include)

COMMON_FLAGS = -ffreestanding -nostdinc -fno-stack-protector -fcf-protection=none \
               -fno-PIC -fno-PIE -m64 -march=x86-64 -O2 -g -Wall -Wextra -MMD -MP \
               -I$(CURDIR)/libc/include -I$(CURDIR)/libex -I$(ROOT_DIR)/common -I$(ROOT_DIR)/include \
               -isystem $(GCC_INCLUDE)
CFLAGS   = -std=gnu11 $(COMMON_FLAGS)
CXXFLAGS = -std=c++20 $(COMMON_FLAGS) -fno-exceptions -fno-rtti \
           -fno-threadsafe-statics -fno-use-cxa-atexit
ASFLAGS  = -m64 -g -MMD -MP
LDFLAGS  = -nostdlib -static -no-pie -Wl,-T,$(CURDIR)/user.ld -Wl,--build-id=none \
           -Wl,-z,max-page-size=0x1000

LIBC_SRCS := $(wildcard crt/*.S libc/*.c libc/*.cpp)
LIBC_OBJS := $(LIBC_SRCS:%=$(OBJ)/%.o)
# Code shared with the kernel, compiled here with the user flags. An archive, so
# only programs that draw get the graphics code and the font.
COMMON_SRCS := $(shell cd $(ROOT_DIR) && find common -name '*.c' -o -name '*.cpp') $(wildcard libcxx/*.cpp)
COMMON_OBJS := $(COMMON_SRCS:%=$(OBJ)/%.o)
COMMON_LIB  := $(OBJ)/common.lib
# Stop gcc from compiling e.g. the loop inside strlen() into a call to strlen().
$(OBJ)/libc/% $(OBJ)/common/base/cstring.c.o: COMMON_FLAGS += -fno-tree-loop-distribute-patterns

# Names: no spaces, because the prompt splits words there. Dots are fine ("nu.sql" ->
# nu.sql.exe), except at the ends. Two programs, or two libraries, can't share one.
check_names = $(foreach f,$($(1)_FOLDERS),\
    $(if $(shell echo '$($(2)_$(f)_NAME)' | grep -xE '[a-z0-9_-]([a-z0-9._-]{0,62}[a-z0-9_-])?'),,\
        $(error user/$(3)/$(f): the name "$($(2)_$(f)_NAME)" must be 1 to 64 letters, digits, -, _ or dots, and not start or end with a dot. Set $(1)_NAME in its $(2).mk))\
    $(if $(word 2,$(filter $($(2)_$(f)_NAME),$($(1)_NAMES))),\
        $(error user/$(3)/$(f): there is another one called $($(2)_$(f)_NAME))))
$(call check_names,APP,app,apps)
$(call check_names,LIB,lib,libex)
$(foreach f,$(APP_FOLDERS),$(foreach l,$(app_$(f)_LIBS),$(if $(filter $(l),$(LIB_NAMES)),,\
    $(error user/apps/$(f)/app.mk: there is no library $(l) in user/libex))))

lower = $(shell echo '$(1)' | tr A-Z a-z)

.PHONY: all
.SECONDARY:
all:

# Sources, flags and settings stamp of one program or library.
# $(1) = apps or libex, $(2) = app or lib, $(3) = folder. Sets $(2)_$(3)_OBJS and _STAMP.
define SOURCE_RULES
$(2)_$(3)_SRCS  := $$(shell find $(1)/$(3) -name '*.c' -o -name '*.cpp' -o -name '*.S')
$(2)_$(3)_SRCS  := $$(sort $$(filter-out $$($(2)_$(3)_EXCLUDE:%=$(1)/$(3)/%),$$($(2)_$(3)_SRCS)))
$(2)_$(3)_OBJS  := $$($(2)_$(3)_SRCS:%=$(OBJ)/%.o)
$(2)_$(3)_FLAGS := $$($(2)_$(3)_INCLUDE:%=-I$(CURDIR)/$(1)/$(3)/%) $$($(2)_$(3)_FLAGS)
ifeq ($$($(2)_$(3)_SRCS),)
$$(error user/$(1)/$(3) has no .c, .cpp or .S file: add one, or delete the folder)
endif

# Holds the name, the flags, the libraries and the list of files. Only written when they differ
# from last time, and everything depends on it, so any change in app.mk/lib.mk rebuilds it.
$(2)_$(3)_STAMP := $(OBJ)/$(1)/$(3)/settings
$(2)_$(3)_SETTINGS := $$(strip $$($(2)_$(3)_NAME) : $$($(2)_$(3)_FLAGS) : $$($(2)_$(3)_LIBS) : $$($(2)_$(3)_SRCS))
ifneq ($$(strip $$(file <$$($(2)_$(3)_STAMP))),$$($(2)_$(3)_SETTINGS))
$$(shell mkdir -p $(OBJ)/$(1)/$(3))
$$(file >$$($(2)_$(3)_STAMP),$$($(2)_$(3)_SETTINGS))
endif

$(OBJ)/$(1)/$(3)/%: COMMON_FLAGS += $$($(2)_$(3)_FLAGS)
$$($(2)_$(3)_OBJS): $$($(2)_$(3)_STAMP)
DEPS += $$($(2)_$(3)_OBJS:.o=.d)
endef

# A library: its objects in an archive. $(1) = folder.
define LIB_RULES
$(call SOURCE_RULES,libex,lib,$(1))
$(OUT)/$(lib_$(1)_NAME).lib: $$(lib_$(1)_OBJS) $$(lib_$(1)_STAMP) Makefile
	@mkdir -p $$(dir $$@)
	rm -f $$@
	ar rcs $$@ $$(lib_$(1)_OBJS)
all: $(OUT)/$(lib_$(1)_NAME).lib
endef
$(foreach f,$(LIB_FOLDERS),$(eval $(call LIB_RULES,$(f))))

# A program: link with debug info, then strip for the disk. $(1) = folder, $(2) = name in lower case.
# The libraries form a group with libcxx, so they may use each other in any order.
define APP_RULES
$(call SOURCE_RULES,apps,app,$(1))
app_$(1)_LIBFILES := $$(app_$(1)_LIBS:%=$(OUT)/%.lib)
$(OUT)/debug/$(2).exe: $$(app_$(1)_OBJS) $$(app_$(1)_STAMP) $$(app_$(1)_LIBFILES) $(LIBC_OBJS) $(COMMON_LIB) user.ld Makefile
	@mkdir -p $$(dir $$@)
	$(CC) $(LDFLAGS) -o $$@ $$(app_$(1)_OBJS) $(LIBC_OBJS) \
		-Wl,--start-group $$(app_$(1)_LIBFILES) $(COMMON_LIB) -Wl,--end-group -lgcc
$(OUT)/$(app_$(1)_NAME).exe: $(OUT)/debug/$(2).exe
	objcopy --strip-all $$< $$@
all: $(OUT)/$(app_$(1)_NAME).exe
endef
$(foreach f,$(APP_FOLDERS),$(eval $(call APP_RULES,$(f),$(call lower,$(app_$(f)_NAME)))))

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

-include $(DEPS) $(LIBC_OBJS:.o=.d) $(COMMON_OBJS:.o=.d)
