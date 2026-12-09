#include "fs/kPartition.h"
#include "fs/kFat.h"
#include "lib/kStdIO.h"
#include "base/cstring.h"

namespace {
    using namespace kernel::fs;

    // A part of a disk that looks like a disk of its own.
    class Partition final : public BlockDevice {
    public:
        Partition(BlockDevice& disk, uint64_t first, uint64_t count)
            : m_disk(disk), m_first(first), m_count(count) {}

        uint64_t sector_count() const override { return m_count; }
        bool read(uint64_t sector, uint32_t count, void* out) override {
            return in_range(sector, count) && m_disk.read(m_first + sector, count, out);
        }
        bool write(uint64_t sector, uint32_t count, const void* data) override {
            return in_range(sector, count) && m_disk.write(m_first + sector, count, data);
        }
        bool flush() override { return m_disk.flush(); }

    private:
        bool in_range(uint64_t sector, uint32_t count) const {
            return sector <= m_count && count <= m_count - sector;
        }

        BlockDevice& m_disk;
        uint64_t     m_first, m_count;
    };

    struct __attribute__((packed)) TableEntry {
        uint8_t  bootable;
        uint8_t  first_chs[3];
        uint8_t  type;
        uint8_t  last_chs[3];
        uint32_t first_sector;
        uint32_t sector_count;
    };
    static_assert(sizeof(TableEntry) == 16);

    constexpr uint32_t kTableOffset = 446;      // in sector 0, after the boot code

    bool is_fat16(uint8_t type) { return type == 0x04 || type == 0x06 || type == 0x0E; }
}

namespace kernel::fs {
    bool mount_partition(BlockDevice& disk) {
        uint8_t sector[kSectorSize];
        if (!disk.read(0, 1, sector) || sector[510] != 0x55 || sector[511] != 0xAA)
            return false;
        TableEntry entries[4];
        memcpy(entries, sector + kTableOffset, sizeof(entries));
        for (int i = 0; i < 4; i++) {
            const TableEntry& e = entries[i];
            if (!is_fat16(e.type) || (uint64_t)e.first_sector + e.sector_count > disk.sector_count())
                continue;
            debug::SerialPrinter p;
            p.print("Partition %d: sector %u, %u MiB\n", i + 1, e.first_sector,
                    e.sector_count / (1024 * 1024 / kSectorSize));
            Partition* partition = new Partition(disk, e.first_sector, e.sector_count);
            if (mount(*partition))
                return true;
            delete partition;
        }
        return false;
    }
}
