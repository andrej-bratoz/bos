#include "fs/kFat.h"
#include <bos/error.h>
#include "drivers/timer/kRtc.h"
#include "lib/kStdIO.h"
#include "base/cstring.h"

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
        uint8_t  unused[10];
        uint16_t modified_time;
        uint16_t modified_date;
        uint16_t first_cluster;
        uint32_t size;
    };
    static_assert(sizeof(DirEntry) == 32);

    constexpr uint8_t  kAttrReadOnly     = 0x01;
    constexpr uint8_t  kAttrVolumeLabel  = 0x08;    // long-name entries have this set too
    constexpr uint8_t  kAttrLongName     = 0x0F;    // part of the name of the entry after it
    constexpr uint8_t  kAttrDirectory    = 0x10;
    constexpr uint8_t  kAttrArchive      = 0x20;    // "changed since the last backup"
    constexpr uint8_t  kEntryEnd         = 0x00;
    constexpr uint8_t  kEntryDeleted     = 0xE5;
    constexpr uint16_t kDate1980         = 0x0021;  // January 1st, if there is no clock
    constexpr uint16_t kFatFree          = 0x0000;
    constexpr uint16_t kFatEnd           = 0xFFFF;
    constexpr uint32_t kEntriesPerSector = kSectorSize / sizeof(DirEntry);

    // Disk layout: reserved | FAT copies | root directory | clusters 2, 3, ...
    BlockDevice* g_device;
    uint32_t g_cluster_sectors, g_cluster_bytes;
    uint32_t g_fat_sectors, g_fat_count;
    uint32_t g_fat_start, g_root_start, g_root_sectors, g_data_start;
    uint32_t g_cluster_end;             // first invalid cluster number
    uint32_t g_free_hint;               // where to start looking for a free cluster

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

    bool set_fat(uint16_t cluster, uint16_t value) {
        uint16_t entries[kSectorSize / 2];
        uint32_t sector = g_fat_start + cluster / (kSectorSize / 2);
        if (!g_device->read(sector, 1, entries))
            return false;
        entries[cluster % (kSectorSize / 2)] = value;
        for (uint32_t copy = 0; copy < g_fat_count; copy++)
            if (!g_device->write(sector + copy * g_fat_sectors, 1, entries))
                return false;
        return true;
    }

    // Takes a free cluster, marked as the end of a chain. Returns it or -BOS_E...
    int allocate_cluster() {
        uint16_t entries[kSectorSize / 2];
        uint32_t loaded = ~0u;              // which FAT sector is in `entries`
        uint32_t count = g_cluster_end - 2;
        for (uint32_t i = 0; i < count; i++) {
            uint32_t c = 2 + (g_free_hint - 2 + i) % count;
            uint32_t sector = c / (kSectorSize / 2);
            if (sector != loaded && !g_device->read(g_fat_start + sector, 1, entries))
                return -BOS_EIO;
            loaded = sector;
            if (entries[c % (kSectorSize / 2)] != kFatFree)
                continue;
            if (!set_fat(c, kFatEnd))
                return -BOS_EIO;
            g_free_hint = c + 1 < g_cluster_end ? c + 1 : 2;
            return c;
        }
        return -BOS_ENOSPC;
    }

    // Gives back a cluster and all that follow it.
    int free_chain(uint16_t cluster) {
        while (valid_cluster(cluster)) {    // ends in a circle too: freed entries are 0
            uint16_t next = next_cluster(cluster);
            if (!set_fat(cluster, kFatFree))
                return -BOS_EIO;
            cluster = next;
        }
        return 0;
    }

    bool clear_cluster(uint16_t cluster) {
        const uint8_t zeros[kSectorSize] = {};
        for (uint32_t s = 0; s < g_cluster_sectors; s++)
            if (!g_device->write(cluster_sector(cluster) + s, 1, zeros))
                return false;
        return true;
    }

    char upper(char c) { return c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c; }

    // "HELLO   ELF" -> "HELLO.ELF"
    void to_info(const DirEntry& e, uint32_t sector, uint32_t index, FileInfo* out) {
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
        out->read_only = e.attributes & kAttrReadOnly;
        out->entry_sector = sector;
        out->entry_index = index;
        out->modified_date = e.modified_date;
        out->modified_time = e.modified_time;
    }

    // Calls visit(entry, sector, index) for every entry until it returns true:
    // also for deleted ones, long names and the one that marks the end.
    template <typename Visit>
    int walk_entries(const FileInfo& dir, Visit visit) {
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
                for (uint32_t i = 0; i < kEntriesPerSector; i++)
                    if (visit(entries[i], (uint32_t)(first + s), i) || (uint8_t)entries[i].name[0] == kEntryEnd)
                        return 0;
            }
            if (root || !(cluster = next_cluster(cluster)))
                return 0;
        }
        return -BOS_EIO;
    }

    // Calls visit(FileInfo) for each file and directory until it returns true.
    template <typename Visit>
    int walk_directory(const FileInfo& dir, Visit visit) {
        return walk_entries(dir, [&](const DirEntry& e, uint32_t sector, uint32_t index) {
            if ((uint8_t)e.name[0] == kEntryEnd || (uint8_t)e.name[0] == kEntryDeleted ||
                (e.attributes & kAttrVolumeLabel))
                return false;
            FileInfo info;
            to_info(e, sector, index, &info);
            return (bool)visit(info);
        });
    }

    bool is_separator(char c) { return c == '/' || c == '\\'; }

    // Does the path component [s, s+length) name this entry?
    bool matches(const char* name, const char* s, size_t length) {
        for (size_t i = 0; i < length; i++)
            if (upper(s[i]) != upper(name[i]))      // also stops at name's '\0'
                return false;
        return name[length] == '\0';
    }

    int lookup(const FileInfo& directory, const char* name, size_t length, FileInfo* out) {
        bool found = false;
        int error = walk_directory(directory, [&](const FileInfo& entry) {
            if (!matches(entry.name, name, length))
                return false;
            *out = entry;
            return found = true;
        });
        return error ? error : found ? 0 : -BOS_ENOENT;
    }

    // Splits a path into the directory, which must exist, and the last name,
    // which may not. -BOS_EINVAL if there is no name: the path is the root.
    int find_parent(const char* path, FileInfo* parent, const char** name, size_t* length) {
        if (!g_device)
            return -BOS_ENOENT;
        *parent = { "", true, 0, 0 };           // the root
        while (is_separator(*path))
            path++;
        for (;;) {
            size_t n = 0;
            while (path[n] && !is_separator(path[n]))
                n++;
            if (n == 0)
                return -BOS_EINVAL;
            const char* rest = path + n;
            while (is_separator(*rest))
                rest++;
            if (!*rest) {
                *name = path;
                *length = n;
                return 0;
            }
            FileInfo next;
            int error = lookup(*parent, path, n, &next);
            if (error)
                return error;
            if (!next.directory)
                return -BOS_ENOENT;
            *parent = next;
            path = rest;
        }
    }

    // "hello.elf" -> "HELLO   ELF". False if it isn't a valid 8.3 name.
    bool to_entry_name(const char* s, size_t length, DirEntry* e) {
        memset(e->name, ' ', sizeof(e->name));
        memset(e->extension, ' ', sizeof(e->extension));
        size_t dot = 0;
        while (dot < length && s[dot] != '.')
            dot++;
        if (dot == 0 || dot > sizeof(e->name))
            return false;
        if (dot < length && (length - dot - 1 == 0 || length - dot - 1 > sizeof(e->extension)))
            return false;
        for (size_t i = 0; i < length; i++) {
            if (i == dot)
                continue;
            if (s[i] <= ' ' || s[i] > '~')
                return false;
            for (const char* bad = "\"*+,./:;<=>?[\\]|"; *bad; bad++)
                if (s[i] == *bad)
                    return false;
            (i < dot ? e->name[i] : e->extension[i - dot - 1]) = upper(s[i]);
        }
        return true;
    }

    void set_modified_now(DirEntry* e) {
        bos_date now;
        if (kernel::rtc::read(&now)) {
            e->modified_date = (now.year - 1980) << 9 | now.month << 5 | now.day;
            e->modified_time = now.hour << 11 | now.minute << 5 | now.second / 2;
        } else {
            e->modified_date = kDate1980;
            e->modified_time = 0;
        }
    }

    // Changes a directory entry on the disk: change(DirEntry&).
    template <typename Change>
    int change_entry(uint32_t sector, uint32_t index, Change change) {
        DirEntry entries[kEntriesPerSector];
        if (!g_device->read(sector, 1, entries))
            return -BOS_EIO;
        change(entries[index]);
        return g_device->write(sector, 1, entries) ? 0 : -BOS_EIO;
    }

    // Puts an entry into the first free place of a directory, which grows if it is full.
    int add_entry(const FileInfo& directory, const DirEntry& entry, FileInfo* out) {
        uint32_t sector = 0, index = 0;
        int error = walk_entries(directory, [&](const DirEntry& e, uint32_t s, uint32_t i) {
            if ((uint8_t)e.name[0] != kEntryEnd && (uint8_t)e.name[0] != kEntryDeleted)
                return false;
            sector = s;
            index = i;
            return true;
        });
        if (error)
            return error;
        if (sector == 0) {
            if (directory.first_cluster == 0)
                return -BOS_ENOSPC;             // the root has a fixed size
            uint16_t last = directory.first_cluster;
            while (uint16_t next = next_cluster(last))
                last = next;
            int cluster = allocate_cluster();
            if (cluster < 0)
                return cluster;
            // Cleared before it is linked: zeros mean "no more entries".
            if (!clear_cluster(cluster) || !set_fat(last, cluster))
                return -BOS_EIO;
            sector = (uint32_t)cluster_sector(cluster);
        }
        to_info(entry, sector, index, out);
        return change_entry(sector, index, [&](DirEntry& e) { e = entry; });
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
        g_fat_sectors = b.sectors_per_fat;
        g_fat_count = b.fat_count;
        g_free_hint = 2;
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
        FileInfo parent;
        const char* name;
        size_t length;
        int error = find_parent(path, &parent, &name, &length);
        if (error == -BOS_EINVAL) {
            *out = parent;                  // the root
            return 0;
        }
        return error ? error : lookup(parent, name, length, out);
    }

    int list(const FileInfo& directory, void (*visit)(const FileInfo&)) {
        return walk_directory(directory, [&](const FileInfo& entry) {
            visit(entry);
            return false;
        });
    }

    int entry_at(const FileInfo& directory, uint32_t index, FileInfo* out) {
        if (!directory.directory)
            return -BOS_ENOTDIR;
        bool found = false;
        int error = walk_directory(directory, [&](const FileInfo& entry) {
            if (index-- == 0) {
                *out = entry;
                found = true;
            }
            return found;
        });
        return error ? error : found;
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

    int seek_end(File* file) {
        // Walk on from where we are: the end can only be further along the chain.
        while (file->position < file->info.size) {
            uint32_t left = file->info.size - file->position;
            uint32_t to_next = g_cluster_bytes - file->position % g_cluster_bytes;
            file->position += left < to_next ? left : to_next;
            if (file->position < file->info.size && !(file->cluster = next_cluster(file->cluster)))
                return -BOS_EIO;
        }
        return 0;
    }

    int create(const char* path, File* out) {
        FileInfo parent;
        const char* name;
        size_t length;
        int error = find_parent(path, &parent, &name, &length);
        if (error)
            return error;

        error = lookup(parent, name, length, &out->info);
        if (error == -BOS_ENOENT) {
            DirEntry entry = {};
            if (!to_entry_name(name, length, &entry))
                return -BOS_EINVAL;
            entry.attributes = kAttrArchive;
            set_modified_now(&entry);
            error = add_entry(parent, entry, &out->info);
        } else if (!error) {
            if (out->info.directory)
                return -BOS_EISDIR;
            if (out->info.read_only)
                return -BOS_EACCES;
            // First the entry, then the clusters: if only half of this reaches the
            // disk, space is lost, but no file points to clusters of another one.
            uint16_t old = out->info.first_cluster;
            out->info.first_cluster = 0;
            out->info.size = 0;
            error = change_entry(out->info.entry_sector, out->info.entry_index, [](DirEntry& e) {
                e.first_cluster = 0;
                e.size = 0;
                set_modified_now(&e);
            });
            if (!error)
                error = free_chain(old);
        }
        out->position = 0;
        out->cluster = 0;
        return error;
    }

    int64_t write(File* file, const void* data, size_t size) {
        FileInfo& info = file->info;
        if (info.read_only)
            return -BOS_EACCES;
        if (size > UINT32_MAX - file->position)     // sizes have 32 bits
            size = UINT32_MAX - file->position;
        const uint16_t old_first = info.first_cluster;

        int error = 0;
        size_t done = 0;
        while (done < size) {
            uint32_t in_cluster = file->position % g_cluster_bytes;
            uint32_t in_sector  = file->position % kSectorSize;
            if (in_cluster == 0 && file->position == info.size) {
                // At the end, and the last cluster is full (or there is none yet).
                int next = allocate_cluster();
                if (next < 0) {
                    error = next;
                    break;
                }
                if (info.size == 0) {
                    info.first_cluster = next;
                } else if (!set_fat(file->cluster, next)) {
                    error = -BOS_EIO;
                    break;
                }
                file->cluster = next;
            }
            if (!valid_cluster(file->cluster)) {
                error = -BOS_EIO;
                break;
            }
            size_t n = kSectorSize - in_sector;
            if (n > size - done)
                n = size - done;
            uint64_t where = cluster_sector(file->cluster) + in_cluster / kSectorSize;
            uint8_t sector[kSectorSize];
            if (n < kSectorSize && !g_device->read(where, 1, sector)) {
                error = -BOS_EIO;
                break;
            }
            memcpy(sector + in_sector, (const uint8_t*)data + done, n);
            if (!g_device->write(where, 1, sector)) {
                error = -BOS_EIO;
                break;
            }
            done += n;
            file->position += n;
            if (file->position > info.size)
                info.size = file->position;
            if (file->position % g_cluster_bytes == 0 && file->position < info.size)
                file->cluster = next_cluster(file->cluster);
        }

        if (done || info.first_cluster != old_first) {
            int failed = change_entry(info.entry_sector, info.entry_index, [&](DirEntry& e) {
                e.first_cluster = info.first_cluster;
                e.size = info.size;
                e.attributes |= kAttrArchive;
                set_modified_now(&e);
            });
            if (failed)
                return failed;
        }
        return done ? (int64_t)done : error;
    }

    int make_directory(const char* path) {
        FileInfo parent, info;
        const char* name;
        size_t length;
        int error = find_parent(path, &parent, &name, &length);
        if (error)
            return error == -BOS_EINVAL ? -BOS_EEXIST : error;      // the root
        error = lookup(parent, name, length, &info);
        if (error != -BOS_ENOENT)
            return error ? error : -BOS_EEXIST;

        DirEntry entry = {};
        if (!to_entry_name(name, length, &entry))
            return -BOS_EINVAL;
        int cluster = allocate_cluster();
        if (cluster < 0)
            return cluster;
        entry.attributes = kAttrDirectory;
        set_modified_now(&entry);
        entry.first_cluster = cluster;

        // Every directory but the root starts with "." (itself) and ".." (its parent).
        DirEntry dots[kEntriesPerSector] = {};
        dots[0] = dots[1] = entry;
        memcpy(dots[0].name, ".          ", 11);
        memcpy(dots[1].name, "..         ", 11);
        dots[1].first_cluster = parent.first_cluster;
        if (!clear_cluster(cluster) || !g_device->write(cluster_sector(cluster), 1, dots))
            error = -BOS_EIO;
        else
            error = add_entry(parent, entry, &info);
        if (error)
            free_chain(cluster);
        return error;
    }

    int remove(const char* path) {
        FileInfo parent, info;
        const char* name;
        size_t length;
        int error = find_parent(path, &parent, &name, &length);
        if (error)
            return error;
        if (name[0] == '.')                 // "." and ".."
            return -BOS_EINVAL;
        error = lookup(parent, name, length, &info);
        if (error)
            return error;
        if (info.read_only)
            return -BOS_EACCES;
        if (info.directory) {
            bool empty = true;
            error = walk_directory(info, [&](const FileInfo& entry) {
                empty = entry.name[0] == '.';
                return !empty;
            });
            if (error)
                return error;
            if (!empty)
                return -BOS_ENOTEMPTY;
        }

        // The entries right before it can hold its long name. They go too.
        struct { uint32_t sector, index; } old[21];     // at most 20 + the entry itself
        int count = 0;
        error = walk_entries(parent, [&](const DirEntry& e, uint32_t sector, uint32_t index) {
            bool here = sector == info.entry_sector && index == info.entry_index;
            bool long_name = e.attributes == kAttrLongName && (uint8_t)e.name[0] != kEntryDeleted;
            if (!here && !long_name)
                count = 0;
            else if (here || count < 20)
                old[count++] = { sector, index };
            return here;
        });
        for (int i = 0; i < count && !error; i++)
            error = change_entry(old[i].sector, old[i].index, [](DirEntry& e) {
                e.name[0] = (char)kEntryDeleted;
            });
        return error ? error : free_chain(info.first_cluster);
    }

    int flush() { return !g_device || g_device->flush() ? 0 : -BOS_EIO; }
}
