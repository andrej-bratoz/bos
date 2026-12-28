#pragma once
#include "fs/kBlockDevice.h"

namespace kernel::fs {
    // Mounts the first partition of a disk's partition table (MBR) that a
    // filesystem driver knows, at `at` (see fs::mount). False if there is none.
    bool mount_partition(BlockDevice& disk, const char* at);
}
