#!/bin/sh
set -ex

ROOT_DIR="/home/anb/bos"
BUILD_DIR="$ROOT_DIR/_build"
ISO_ROOT="iso_root"
BUILD_DIR_ISO_ROOT="$ROOT_DIR/_build/iso_root"
LIMINE_ROOT_DIR="$ROOT_DIR/bootloader/limine"
BOOT_DIR="$BUILD_DIR_ISO_ROOT/boot"

qemu-system-x86_64 -M q35 -m 512M -cdrom "$BUILD_DIR/binkOS.iso" -serial stdio