#include "fs/kRamDisk.h"
#include "base/cstring.h"

namespace kernel::fs {
    bool RamDisk::read(uint64_t sector, uint32_t count, void* out) {
        if (sector >= m_sectors || count > m_sectors - sector)
            return false;
        memcpy(out, m_data + sector * m_sector_size, (size_t)count * m_sector_size);
        return true;
    }

    bool RamDisk::write(uint64_t sector, uint32_t count, const void* data) {
        if (sector >= m_sectors || count > m_sectors - sector)
            return false;
        memcpy(m_data + sector * m_sector_size, data, (size_t)count * m_sector_size);
        return true;
    }
}
