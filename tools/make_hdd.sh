#!/bin/sh
# Creates the hard disk of the virtual machine, or updates BinkOS on it.
#
#   tools/make_hdd.sh <build dir> <image>         create it if there is none, else update it
#   tools/make_hdd.sh --new <build dir> <image>   start over: EVERYTHING on it is lost
#
# An update replaces the kernel, the boot loader's files and the programs. Files from
# disk/ are only added if they are missing. Everything else on the disk is left alone.
set -e
PATH="$PATH:/usr/sbin:/sbin"

NEW=
if [ "$1" = --new ]; then NEW=1; shift; fi
BUILD=$1
IMAGE=$2
ROOT=$(cd "$(dirname "$0")/.." && pwd)
LIMINE=$ROOT/boot/limine

SIZE_MB=64
START=2048                                  # first sector of the partition; Limine uses the gap
SECTORS=$((SIZE_MB * 2048 - START))

# QEMU locks the image. Two writers at once would destroy the file system.
if [ -e "$IMAGE" ] && ! qemu-io -f raw -c quit "$IMAGE" > /dev/null; then
    echo "Can't change $IMAGE. If BinkOS is running, close it first." >&2
    exit 1
fi

# Work on a new image under another name, so that a failure never leaves half a disk.
WORK=$IMAGE
if [ -n "$NEW" ] || [ ! -e "$IMAGE" ]; then
    WORK=$IMAGE.tmp
    trap 'rm -f "$WORK"' EXIT
    rm -f "$WORK"
    truncate -s ${SIZE_MB}M "$WORK"
    echo "$START,$SECTORS,0e,*" | sfdisk --quiet --label dos "$WORK"
    mformat -i "$WORK@@1M" -T $SECTORS -H $START -h 16 -s 63 -c 4 -v BINKOS ::
    "$LIMINE/limine" bios-install --quiet "$WORK"
    mmd -i "$WORK@@1M" ::/boot ::/boot/limine ::/EFI ::/EFI/BOOT
    echo "Created a new disk: $IMAGE"
fi

copy() { mcopy -i "$WORK@@1M" "$@"; }

# The hard disk is found by the kernel itself: no disk image to load.
sed '/module_path/d' "$ROOT/boot/limine.conf" > "$BUILD/limine-hdd.conf"
copy -D o "$BUILD/limine-hdd.conf" ::/boot/limine/limine.conf
copy -D o "$LIMINE/limine-bios.sys" ::/boot/limine/
copy -D o "$LIMINE/BOOTX64.EFI" ::/EFI/BOOT/
copy -D o "$BUILD/kernel" ::/boot/
for app in "$ROOT"/user/apps/*/; do            # not *.ELF: deleted programs may still be in _build
    copy -D o "$BUILD/user/$(basename "$app" | tr a-z A-Z).ELF" ::/
done
(cd "$ROOT/disk" && find . -mindepth 1) | sort | while read -r f; do
    if mdir -b -i "$WORK@@1M" "::/$f" > /dev/null 2>&1; then
        continue
    elif [ -d "$ROOT/disk/$f" ]; then
        mmd -i "$WORK@@1M" "::/$f"
    else
        copy "$ROOT/disk/$f" "::/$f"
    fi
done

[ "$WORK" = "$IMAGE" ] || mv "$WORK" "$IMAGE"
