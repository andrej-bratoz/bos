#pragma once
#include <stdint.h>

namespace kernel::fs {
    constexpr uint32_t kSectorSize = 512;

    // Anything that stores numbered 512-byte sectors. The filesystem only
    // sees this, so it works the same on a RAM disk and a real one.
    class BlockDevice {
    public:
        virtual uint64_t sector_count() const = 0;
        virtual bool read(uint64_t sector, uint32_t count, void* out) = 0;
        virtual bool write(uint64_t sector, uint32_t count, const void* data) = 0;
        // Returns once everything written so far would survive a power failure.
        virtual bool flush() = 0;
    };
}
