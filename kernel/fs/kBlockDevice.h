#pragma once
#include <stdint.h>

namespace kernel::fs {
    constexpr uint32_t kSectorSize = 512;

    // Anything that stores numbered 512-byte sectors. The filesystem only
    // sees this, so a real disk driver can replace the RAM disk later.
    class BlockDevice {
    public:
        virtual uint64_t sector_count() const = 0;
        virtual bool read(uint64_t sector, uint32_t count, void* out) = 0;
    };
}
