#include "fs/kPartition.h"
#include "fs/kVfs.h"
#include "lib/kStdIO.h"
#include "base/cstring.h"

namespace {
    using namespace kernel::fs;

    // A part of a disk that looks like a disk of its own.
    class Partition final : public BlockDevice {
    public:
        Partition(BlockDevice& disk, uint64_t first, uint64_t count)
            : m_disk(disk), m_first(first), m_count(count) {}

        uint32_t sector_size() const override { return m_disk.sector_size(); }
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

    // The type byte is only a hint: the drivers look at what is in the partition.
    // These hold nothing to look at: free, or tables of more partitions (unsupported).
    bool is_skipped(uint8_t type) { return type == 0x00 || type == 0x05 || type == 0x0F || type == 0x85; }
}

namespace kernel::fs {
    bool mount_partition(BlockDevice& disk, const char* at) {
        // The table is in the first 512 bytes; its numbers count the disk's sectors.
        uint8_t* sector = new uint8_t[disk.sector_size()];
        bool found = disk.read(0, 1, sector) && sector[510] == 0x55 && sector[511] == 0xAA;
        TableEntry entries[4];
        memcpy(entries, sector + kTableOffset, sizeof(entries));
        delete[] sector;
        if (!found)
            return false;
        uint64_t sectors_per_mib = 1024 * 1024 / disk.sector_size();
        for (int i = 0; i < 4; i++) {
            const TableEntry& e = entries[i];
            if (is_skipped(e.type) || e.sector_count == 0 ||
                (uint64_t)e.first_sector + e.sector_count > disk.sector_count())
                continue;
            debug::SerialPrinter p;
            p.print("Partition %d: type %x, sector %u, %lu MiB\n", i + 1, e.type, e.first_sector,
                    e.sector_count / sectors_per_mib);
            Partition* partition = new Partition(disk, e.first_sector, e.sector_count);
            if (mount_device(*partition, at))
                return true;
            delete partition;
        }
        return false;
    }
}
