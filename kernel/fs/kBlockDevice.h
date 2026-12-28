#pragma once
#include <stdint.h>

namespace kernel::fs {
    // The sector size of almost every disk, and the one the partition table and
    // FAT's boot sector are laid out for. Disks may have bigger ones (4096).
    constexpr uint32_t kSectorSize = 512;

    // Anything that stores numbered sectors of a fixed size. Filesystems only
    // see this, so they work the same on a RAM disk and a real one, and usually
    // through a BlockCache (fs/kBlockCache.h) rather than directly.
    class BlockDevice {
    public:
        virtual uint32_t sector_size() const { return kSectorSize; }   // a power of two, >= 512
        virtual uint64_t sector_count() const = 0;
        virtual bool read(uint64_t sector, uint32_t count, void* out) = 0;
        virtual bool write(uint64_t sector, uint32_t count, const void* data) = 0;
        // Returns once everything written so far would survive a power failure.
        virtual bool flush() = 0;
    };
}
