# Invoked from the top-level Makefile, which exports CC, CXX, LD,
# ROOT_DIR, BUILD_DIR and LINKER_FILE.

COMMON_FLAGS = -ffreestanding -fno-stack-protector -fno-stack-check \
               -fno-PIC -fno-PIE -m64 -march=x86-64 -mno-80387 -mno-mmx \
               -mno-sse -mno-sse2 -mno-red-zone -mcmodel=kernel -O2 -g -Wall -Wextra \
               -MMD -MP \
               -I$(CURDIR) -I$(ROOT_DIR)/common -I$(ROOT_DIR)/include

CFLAGS   = -std=gnu11 $(COMMON_FLAGS)
CXXFLAGS = -std=c++20 $(COMMON_FLAGS) -fno-exceptions -fno-rtti \
           -fno-threadsafe-statics -fno-use-cxa-atexit
ASFLAGS  = -m64 -g -MMD -MP
LDFLAGS  = -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -T $(LINKER_FILE)

TARGET  = $(BUILD_DIR)/kernel
OBJ_DIR = $(BUILD_DIR)/obj/kernel

# Pick up every .c/.cpp/.S under kernel/, any depth.
C_SRCS   = $(shell find . -name '*.c'   | sed 's|^\./||')
CXX_SRCS = $(shell find . -name '*.cpp' | sed 's|^\./||')
ASM_SRCS = $(shell find . -name '*.S'   | sed 's|^\./||')

# Code shared with user space, compiled here with the kernel's flags.
COMMON_SRCS = $(shell cd $(ROOT_DIR) && find common -name '*.c' -o -name '*.cpp')

OBJS = $(patsubst %.c,   $(OBJ_DIR)/%.c.o,   $(C_SRCS)) \
       $(patsubst %.cpp, $(OBJ_DIR)/%.cpp.o, $(CXX_SRCS)) \
       $(patsubst %.S,   $(OBJ_DIR)/%.S.o,   $(ASM_SRCS)) \
       $(patsubst %, $(OBJ_DIR)/%.o, $(COMMON_SRCS))
DEPS = $(OBJS:.o=.d)

.PHONY: all clean
all: $(TARGET)

$(TARGET): $(OBJS) $(LINKER_FILE)
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(OBJ_DIR)/%.c.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/%.cpp.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Stop gcc from compiling the loop inside strlen() into a call to strlen().
$(OBJ_DIR)/common/base/cstring.c.o: COMMON_FLAGS += -fno-tree-loop-distribute-patterns

$(OBJ_DIR)/common/%.c.o: $(ROOT_DIR)/common/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/common/%.cpp.o: $(ROOT_DIR)/common/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/%.S.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJ_DIR) $(TARGET)

-include $(DEPS)
