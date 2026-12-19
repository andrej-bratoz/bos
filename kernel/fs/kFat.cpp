#include "fs/kFat.h"
#include <bos/error.h>
#include "lib/kStdIO.h"
#include "lib/kString.h"

namespace {
    using namespace kernel::fs;

    // First sector of the volume, up to the fields we use.
    struct __attribute__((packed)) BootSector {
        uint8_t  jump[3];
        char     oem[8];
        uint16_t bytes_per_sector;
        uint8_t  sectors_per_cluster;
        uint16_t reserved_sectors;
        uint8_t  fat_count;
        uint16_t root_entries;
        uint16_t total_sectors16;       // 0 if it doesn't fit: use total_sectors32
        uint8_t  media;
        uint16_t sectors_per_fat;
        uint16_t sectors_per_track;
        uint16_t heads;
        uint32_t hidden_sectors;
        uint32_t total_sectors32;
    };
    static_assert(sizeof(BootSector) == 36);

    struct __attribute__((packed)) DirEntry {
        char     name[8];
        char     extension[3];
        uint8_t  attributes;
        uint8_t  unused[14];
        uint16_t first_cluster;
        uint32_t size;
    };
    static_assert(sizeof(DirEntry) == 32);

    constexpr uint8_t  kAttrVolumeLabel  = 0x08;    // long-name entries have this set too
    constexpr uint8_t  kAttrDirectory    = 0x10;
    constexpr uint8_t  kEntryEnd         = 0x00;
    constexpr uint8_t  kEntryDeleted     = 0xE5;
    constexpr uint32_t kEntriesPerSector = kSectorSize / sizeof(DirEntry);

    // Disk layout: reserved | FAT copies | root directory | clusters 2, 3, ...
    BlockDevice* g_device;
    uint32_t g_cluster_sectors, g_cluster_bytes;
    uint32_t g_fat_start, g_root_start, g_root_sectors, g_data_start;
    uint32_t g_cluster_end;             // first invalid cluster number

    bool valid_cluster(uint32_t c) { return c >= 2 && c < g_cluster_end; }
    uint64_t cluster_sector(uint32_t c) { return g_data_start + (uint64_t)(c - 2) * g_cluster_sectors; }

    // The FAT is an array of 16-bit "next cluster" numbers. 0 = chain ends or is broken.
    uint16_t next_cluster(uint16_t cluster) {
        uint16_t entries[kSectorSize / 2];
        if (!g_device->read(g_fat_start + cluster / (kSectorSize / 2), 1, entries))
            return 0;
        uint16_t next = entries[cluster % (kSectorSize / 2)];
        return valid_cluster(next) ? next : 0;
    }

    char upper(char c) { return c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c; }

    // "HELLO   ELF" -> "HELLO.ELF"
    void to_info(const DirEntry& e, FileInfo* out) {
        char* p = out->name;
        for (int i = 0; i < 8 && e.name[i] != ' '; i++)
            *p++ = e.name[i];
        if (e.extension[0] != ' ') {
            *p++ = '.';
            for (int i = 0; i < 3 && e.extension[i] != ' '; i++)
                *p++ = e.extension[i];
        }
        *p = '\0';
        out->directory = e.attributes & kAttrDirectory;
        out->size = out->directory ? 0 : e.size;
        out->first_cluster = e.first_cluster;
    }

    // Calls visit(FileInfo) for each entry until it returns true.
    template <typename Visit>
    int walk_directory(const FileInfo& dir, Visit visit) {
        bool root = dir.first_cluster == 0;     // fixed area instead of a cluster chain
        uint16_t cluster = dir.first_cluster;
        if (!root && !valid_cluster(cluster))
            return -BOS_EIO;

        // The bound stops a damaged, circular chain.
        for (uint32_t hops = 0; hops < g_cluster_end; hops++) {
            uint64_t first = root ? g_root_start : cluster_sector(cluster);
            uint32_t count = root ? g_root_sectors : g_cluster_sectors;
            for (uint32_t s = 0; s < count; s++) {
                DirEntry entries[kEntriesPerSector];
                if (!g_device->read(first + s, 1, entries))
                    return -BOS_EIO;
                for (const DirEntry& e : entries) {
                    if ((uint8_t)e.name[0] == kEntryEnd)
                        return 0;
                    if ((uint8_t)e.name[0] == kEntryDeleted || (e.attributes & kAttrVolumeLabel))
                        continue;
                    FileInfo info;
                    to_info(e, &info);
                    if (visit(info))
                        return 0;
                }
            }
            if (root || !(cluster = next_cluster(cluster)))
                return 0;
        }
        return -BOS_EIO;
    }

    bool is_separator(char c) { return c == '/' || c == '\\'; }

    // Does the path component [s, s+length) name this entry?
    bool matches(const char* name, const char* s, size_t length) {
        for (size_t i = 0; i < length; i++)
            if (upper(s[i]) != upper(name[i]))      // also stops at name's '\0'
                return false;
        return name[length] == '\0';
    }
}

namespace kernel::fs {
    bool mount(BlockDevice& device) {
        debug::SerialPrinter p;
        uint8_t sector[kSectorSize];
        g_device = nullptr;
        if (!device.read(0, 1, sector))
            return false;
        BootSector b;
        memcpy(&b, sector, sizeof(b));

        uint32_t total = b.total_sectors16 ? b.total_sectors16 : b.total_sectors32;
        if (sector[510] != 0x55 || sector[511] != 0xAA || b.bytes_per_sector != kSectorSize ||
            b.sectors_per_cluster == 0 || b.fat_count == 0 || b.sectors_per_fat == 0 ||
            total > device.sector_count()) {
            p.print("FAT: not a FAT12/16 volume\n");
            return false;
        }

        g_cluster_sectors = b.sectors_per_cluster;
        g_cluster_bytes = g_cluster_sectors * kSectorSize;
        g_fat_start = b.reserved_sectors;
        g_root_start = g_fat_start + (uint32_t)b.fat_count * b.sectors_per_fat;
        g_root_sectors = (b.root_entries + kEntriesPerSector - 1) / kEntriesPerSector;
        g_data_start = g_root_start + g_root_sectors;
        uint32_t clusters = total > g_data_start ? (total - g_data_start) / g_cluster_sectors : 0;
        g_cluster_end = clusters + 2;

        // By definition, the number of clusters alone decides the FAT type.
        if (clusters < 4085 || clusters >= 65525 ||
            g_cluster_end > b.sectors_per_fat * (kSectorSize / 2)) {
            p.print("FAT: %u clusters, so not FAT16\n", clusters);
            return false;
        }
        g_device = &device;
        p.print("FAT: FAT16, %u clusters of %u bytes\n", clusters, g_cluster_bytes);
        return true;
    }

    int find(const char* path, FileInfo* out) {
        if (!g_device)
            return -BOS_ENOENT;
        FileInfo current = { "", true, 0, 0 };      // the root
        for (;;) {
            while (is_separator(*path))
                path++;
            if (!*path) {
                *out = current;
                return 0;
            }
            size_t length = 0;
            while (path[length] && !is_separator(path[length]))
                length++;
            if (!current.directory)
                return -BOS_ENOENT;
            bool found = false;
            FileInfo next;
            int error = walk_directory(current, [&](const FileInfo& entry) {
                if (!matches(entry.name, path, length))
                    return false;
                next = entry;
                return found = true;
            });
            if (error)
                return error;
            if (!found)
                return -BOS_ENOENT;
            current = next;
            path += length;
        }
    }

    int list(const FileInfo& directory, void (*visit)(const FileInfo&)) {
        return walk_directory(directory, [&](const FileInfo& entry) {
            visit(entry);
            return false;
        });
    }

    int open(const char* path, File* out) {
        int error = find(path, &out->info);
        if (error)
            return error;
        if (out->info.directory)
            return -BOS_EISDIR;
        out->position = 0;
        out->cluster = out->info.first_cluster;
        return 0;
    }

    int64_t read(File* file, void* out, size_t size) {
        uint32_t left = file->info.size - file->position;
        if (size > left)
            size = left;
        size_t done = 0;
        while (done < size) {
            if (!valid_cluster(file->cluster))
                return -BOS_EIO;
            uint32_t in_cluster = file->position % g_cluster_bytes;
            uint32_t in_sector  = file->position % kSectorSize;
            uint8_t sector[kSectorSize];
            if (!g_device->read(cluster_sector(file->cluster) + in_cluster / kSectorSize, 1, sector))
                return -BOS_EIO;
            size_t n = kSectorSize - in_sector;
            if (n > size - done)
                n = size - done;
            memcpy((uint8_t*)out + done, sector + in_sector, n);
            done += n;
            file->position += n;
            if (file->position % g_cluster_bytes == 0 && file->position < file->info.size)
                file->cluster = next_cluster(file->cluster);
        }
        return done;
    }
}
