#pragma once
#include "fs/kBlockDevice.h"

namespace kernel::fs {
    // A disk image that the bootloader put in memory. Changes are lost at power-off.
    class RamDisk : public BlockDevice {
    public:
        RamDisk(void* data, uint64_t size) : m_data((uint8_t*)data), m_sectors(size / kSectorSize) {}
        uint64_t sector_count() const override { return m_sectors; }
        bool read(uint64_t sector, uint32_t count, void* out) override;
        bool write(uint64_t sector, uint32_t count, const void* data) override;
        bool flush() override { return true; }

    private:
        uint8_t* m_data;
        uint64_t m_sectors;
    };
}
