#include "fs/kRamDisk.h"
#include "lib/kString.h"

namespace kernel::fs {
    bool RamDisk::read(uint64_t sector, uint32_t count, void* out) {
        if (sector >= m_sectors || count > m_sectors - sector)
            return false;
        memcpy(out, m_data + sector * kSectorSize, (size_t)count * kSectorSize);
        return true;
    }
}
