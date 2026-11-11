#!/bin/sh
set -ex

ROOT_DIR="/home/anb/bos"
BUILD_DIR="$ROOT_DIR/_build"
ISO_ROOT="iso_root"
BUILD_DIR_ISO_ROOT="$ROOT_DIR/_build/iso_root"
LIMINE_ROOT_DIR="$ROOT_DIR/bootloader/limine"

BOOT_DIR="$BUILD_DIR_ISO_ROOT/boot"

rm -rf "$BUILD_DIR"

# create structure
mkdir -p "$BUILD_DIR"
mkdir -p "$BUILD_DIR_ISO_ROOT"
chdir "$BUILD_DIR"

# 1. Build the 'limine' host tool (only needed once)
# make -C limine

# 2. Compile and link the kernel
gcc -c "$ROOT_DIR/kernel/main.c" -o "$BUILD_DIR/main.o"                 \
    -std=gnu11 -ffreestanding -fno-stack-protector -fno-stack-check     \
    -fno-PIC -fno-PIE -m64 -march=x86-64 -mno-80387 -mno-mmx            \
    -mno-sse -mno-sse2 -mno-red-zone -mcmodel=kernel -O2 -g -Wall

gcc -c "$ROOT_DIR/drivers/screen.c" -o "$BUILD_DIR/screen.o"                 \
    -std=gnu11 -ffreestanding -fno-stack-protector -fno-stack-check     \
    -fno-PIC -fno-PIE -m64 -march=x86-64 -mno-80387 -mno-mmx            \
    -mno-sse -mno-sse2 -mno-red-zone -mcmodel=kernel -O2 -g -Wall

ld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -T "$ROOT_DIR/linker.ld" "$BUILD_DIR/main.o" "$BUILD_DIR/screen.o" -o "$BUILD_DIR/kernel"

# 3. Lay out the ISO filesystem
rm -rf "$BUILD_DIR_ISO_ROOT"
mkdir -p "$BUILD_DIR_ISO_ROOT/boot/limine" "$BUILD_DIR_ISO_ROOT/EFI/BOOT"
cp "$BUILD_DIR/kernel" "$BUILD_DIR_ISO_ROOT/boot/"
cp "$ROOT_DIR/limine.conf" "$BUILD_DIR_ISO_ROOT/boot/limine/"
cp "$LIMINE_ROOT_DIR/limine-bios.sys" "$LIMINE_ROOT_DIR/limine-bios-cd.bin" "$LIMINE_ROOT_DIR/limine-uefi-cd.bin" "$BUILD_DIR_ISO_ROOT/boot/limine/"
cp "$LIMINE_ROOT_DIR/BOOTX64.EFI" "$BUILD_DIR_ISO_ROOT/EFI/BOOT/"

xorriso -as mkisofs -R -r -J -b boot/limine/limine-bios-cd.bin      \
    -no-emul-boot -boot-load-size 4 -boot-info-table -hfsplus       \
    -apm-block-size 2048 --efi-boot boot/limine/limine-uefi-cd.bin  \
    -efi-boot-part --efi-boot-image --protective-msdos-label        \
    $ISO_ROOT -o bos.iso

"$LIMINE_ROOT_DIR/limine" bios-install bos.iso