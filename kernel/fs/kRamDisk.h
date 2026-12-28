#pragma once
#include "fs/kBlockDevice.h"

namespace kernel::fs {
    // A disk image that the bootloader put in memory. Changes are lost at power-off.
    class RamDisk : public BlockDevice {
    public:
        RamDisk(void* data, uint64_t size, uint32_t sector_size = kSectorSize)
            : m_data((uint8_t*)data), m_sector_size(sector_size), m_sectors(size / sector_size) {}
        uint32_t sector_size() const override { return m_sector_size; }
        uint64_t sector_count() const override { return m_sectors; }
        bool read(uint64_t sector, uint32_t count, void* out) override;
        bool write(uint64_t sector, uint32_t count, const void* data) override;
        bool flush() override { return true; }

    private:
        uint8_t* m_data;
        uint32_t m_sector_size;
        uint64_t m_sectors;
    };
}
