#!/bin/sh
# Builds BinkOS and runs it in QEMU from a hard disk that keeps its files.
#
#   ./run_qemu.sh               use hdd.img; created the first time
#   ./run_qemu.sh --new-disk    start with a new disk: EVERYTHING on the old one is lost
#   ./run_qemu.sh --cd          boot the CD image instead; changes are lost at power-off
#
# More arguments go to QEMU, e.g. ./run_qemu.sh -display none
set -e
cd "$(dirname "$0")"

TARGET=hdd
DRIVE="-drive file=hdd.img,format=raw,if=none,id=hdd -device ide-hd,drive=hdd"
case "$1" in
--new-disk) TARGET=new-hdd; shift ;;
--cd)       TARGET=iso; DRIVE="-cdrom _build/binkOS.iso"; shift ;;
esac

make "$TARGET"
exec qemu-system-x86_64 -M q35 -m 512M -serial stdio -rtc base=localtime $DRIVE "$@"
