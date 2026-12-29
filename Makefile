# ---- Toolchain -------------------------------------------------------------
export CC  := gcc
export CXX := g++
export LD  := ld

# ---- Paths -----------------------------------------------------------------
export ROOT_DIR    := $(CURDIR)
export BUILD_DIR   := $(ROOT_DIR)/_build
export LINKER_FILE := $(ROOT_DIR)/kernel/linker.ld

LIMINE_DIR := $(ROOT_DIR)/boot/limine
ISO_ROOT   := $(BUILD_DIR)/iso_root
KERNEL     := $(BUILD_DIR)/kernel
ISO        := $(BUILD_DIR)/binkOS.iso
DISK       := $(BUILD_DIR)/disk.img
DISK_MB    := 16

# user/apps/hello/ -> _build/user/hello.exe, unless its app.mk gives another name;
# user/libex/gui/ -> _build/user/gui.lib, unless its lib.mk does
include user/apps.mk
APPS       := $(APP_NAMES:%=$(BUILD_DIR)/user/%.exe)
LIBS       := $(LIB_NAMES:%=$(BUILD_DIR)/user/%.lib)

# The virtual machine's hard disk. Not in $(BUILD_DIR): `make clean` must not delete it.
HDD        := $(ROOT_DIR)/hdd.img

LIMINE_FILES := $(LIMINE_DIR)/limine-bios.sys \
                $(LIMINE_DIR)/limine-bios-cd.bin \
                $(LIMINE_DIR)/limine-uefi-cd.bin

# ---- Targets ---------------------------------------------------------------
.PHONY: all kernel user iso hdd new-hdd run run-cd test clean FORCE

all: iso

kernel: $(KERNEL)

# Always recurse; kernel/Makefile decides whether anything needs rebuilding.
# The ISO is only rebuilt if that actually produced a newer kernel binary.
$(KERNEL): FORCE
	$(MAKE) -C kernel

user: $(APPS) $(LIBS)

# One recursive make builds all programs and libraries ("&:" = the targets belong together).
$(APPS) $(LIBS) &: FORCE
	$(MAKE) -C user

# A FAT16 image with the programs plus everything in disk/. The folders are
# prerequisites too, so removing a file or an app also rebuilds it.
$(DISK): $(APPS) user/apps $(wildcard user/apps/*/ user/apps/*/app.mk) Makefile $(shell find disk | sed 's/ /\\ /g')
	rm -f $@
	mformat -C -i $@ -T $$(( $(DISK_MB) * 2048 )) -h 16 -s 32 -c 4 -v BINKOS ::
	mcopy -i $@ $(APPS) ::
	for f in disk/*; do [ ! -e "$$f" ] || mcopy -s -i $@ "$$f" :: || exit 1; done

iso: $(ISO)

$(ISO): $(KERNEL) $(DISK) $(ROOT_DIR)/boot/limine.conf $(LIMINE_FILES) $(LIMINE_DIR)/BOOTX64.EFI
	rm -rf $(ISO_ROOT)
	mkdir -p $(ISO_ROOT)/boot/limine $(ISO_ROOT)/EFI/BOOT
	cp $(KERNEL) $(DISK) $(ISO_ROOT)/boot/
	cp $(ROOT_DIR)/boot/limine.conf $(LIMINE_FILES) $(ISO_ROOT)/boot/limine/
	cp $(LIMINE_DIR)/BOOTX64.EFI $(ISO_ROOT)/EFI/BOOT/
	xorriso -as mkisofs -R -r -J -b boot/limine/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table -hfsplus \
		-apm-block-size 2048 --efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		$(ISO_ROOT) -o $@
	$(LIMINE_DIR)/limine bios-install $@

# Create the hard disk, or update BinkOS on it. Your own files on it stay.
hdd: $(KERNEL) $(APPS)
	tools/make_hdd.sh $(BUILD_DIR) $(HDD) $(APPS)

# Start over with a new disk. Everything on the old one is lost.
new-hdd: $(KERNEL) $(APPS)
	tools/make_hdd.sh --new $(BUILD_DIR) $(HDD) $(APPS)

# `make run NEW_DISK=1` does the same before it starts.
run:
	./run_qemu.sh $(if $(NEW_DISK),--new-disk)

run-cd:
	./run_qemu.sh --cd

# Unit tests, run on this machine: `make test`, `make test T=fat`, `make test T=fat F=rename`.
# See docs/TESTING.md.
test:
	$(MAKE) -C test

clean:
	$(MAKE) -C kernel clean
	rm -rf $(BUILD_DIR)
