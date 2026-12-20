#pragma once
#include "fs/kBlockDevice.h"

namespace kernel::fs {
    // Mounts the first FAT16 partition in a disk's partition table (MBR).
    bool mount_partition(BlockDevice& disk);
}
