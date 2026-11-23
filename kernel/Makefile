
CFLAGS = -std=gnu11 -ffreestanding -fno-stack-protector -fno-stack-check     	\
  	-fno-PIC -fno-PIE -m64 -march=x86-64 -mno-80387 -mno-mmx                  	\
  	-mno-sse -mno-sse2 -mno-red-zone -mcmodel=kernel -O2 -g -Wall -Wextra

TARGET 	= $(BUILD_DIR)/kernel
SRCS 	= $(wildcard *.c drivers/*.c)
OBJS   	= $(SRCS:.c=.o)

.PHONY: all clean
all: $(TARGET)

$(TARGET): $(OBJS) $(LINKER_FILE) 
	@mkdir -p $(dir $@)
	$(LD) -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -T $(LINKER_FILE) -o $@ $(OBJS)
	rm -f $(OBJS)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
	