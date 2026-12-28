#include "fs/kFat.h"
#include "fs/kBlockCache.h"
#include "drivers/timer/kRtc.h"
#include "lib/kStdIO.h"
#include "base/cstring.h"
#include "base/utf8.h"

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
        uint8_t  case_flags;            // kCaseLower...: "readme.txt" without a long name
        uint8_t  unused[9];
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
    constexpr uint8_t  kCaseLowerBase    = 0x08;    // show the name part in lower case
    constexpr uint8_t  kCaseLowerExt     = 0x10;    // and the extension
    constexpr uint8_t  kEntryEnd         = 0x00;
    constexpr uint8_t  kEntryDeleted     = 0xE5;
    constexpr uint16_t kDate1980         = 0x0021;  // January 1st, if there is no clock
    constexpr uint16_t kFatFree          = 0x0000;
    constexpr uint16_t kFatEnd           = 0xFFFF;
    constexpr uint32_t kCacheBytes       = 128 * 1024;  // per volume

    // A long name is UTF-16, 13 units in each of up to 20 entries (attributes
    // kAttrLongName) right before its short entry, the last part first:
    //   [order 0x40|N: units 13(N-1)...] ... [order 1: units 0-12] [short entry]
    // The name ends with a 0 unit if there is room, then 0xFFFF fills the entry.
    // Each part holds the checksum of the short name, so a part that is left
    // behind when an older system changes the short entry is recognized.
    constexpr uint8_t  kLongLast         = 0x40;    // in the order byte: the first entry
    constexpr int      kLongUnitsPerEntry = 13;
    constexpr int      kMaxLongEntries   = 20;
    constexpr int      kMaxLongUnits     = 255;
    constexpr int      kLongUnitOffsets[kLongUnitsPerEntry] = { 1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30 };
    constexpr int      kLongChecksumOffset = 13;

    // A FileInfo of FAT: its id is where its entry is (Fat16::entry_id), driver_data its first cluster.
    uint16_t cluster_of(const FileInfo& f) { return (uint16_t)f.driver_data; }

    // FAT's year since 1980 << 9 | month << 5 | day and hour << 11 | minute << 5 | seconds / 2.
    bos_date from_fat_date(uint16_t date, uint16_t time) {
        bos_date d = {};
        if (date) {
            d.year   = (uint16_t)(1980 + (date >> 9));
            d.month  = (uint8_t)(date >> 5 & 15);
            d.day    = (uint8_t)(date & 31);
            d.hour   = (uint8_t)(time >> 11);
            d.minute = (uint8_t)(time >> 5 & 63);
            d.second = (uint8_t)((time & 31) * 2);
        }
        return d;
    }

    char upper(char c) { return c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c; }
    char lower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }

    // "HELLO   EXE" -> "HELLO.EXE", or "hello.exe" with kCaseLower...
    void short_to_string(const char raw[11], uint8_t case_flags, char* out) {
        for (int i = 0; i < 8 && raw[i] != ' '; i++)
            *out++ = case_flags & kCaseLowerBase ? lower(raw[i]) : raw[i];
        if (raw[8] != ' ') {
            *out++ = '.';
            for (int i = 8; i < 11 && raw[i] != ' '; i++)
                *out++ = case_flags & kCaseLowerExt ? lower(raw[i]) : raw[i];
        }
        *out = '\0';
    }

    uint8_t short_checksum(const DirEntry& e) {
        const uint8_t* raw = (const uint8_t*)e.name;     // name and extension: 11 bytes
        uint8_t sum = 0;
        for (int i = 0; i < 11; i++)
            sum = (uint8_t)(((sum & 1) << 7) + (sum >> 1) + raw[i]);
        return sum;
    }

    // UTF-8 -> UTF-16. The number of units, or -1 if it isn't valid UTF-8 or
    // needs more than `max`.
    int utf8_to_utf16(const char* s, size_t length, uint16_t* out, int max) {
        if (!utf8_valid(s, length))
            return -1;
        int count = 0;
        for (size_t i = 0; i < length;) {
            uint32_t code;
            i += utf8_decode(s + i, length - i, &code);
            if (code >= 0x10000) {                  // a surrogate pair
                if (count + 2 > max)
                    return -1;
                code -= 0x10000;
                out[count++] = (uint16_t)(0xD800 | code >> 10);
                out[count++] = (uint16_t)(0xDC00 | (code & 0x3FF));
            } else {
                if (count + 1 > max)
                    return -1;
                out[count++] = (uint16_t)code;
            }
        }
        return count;
    }

    // UTF-16, up to a 0 unit or `count` -> UTF-8. False if it is empty or doesn't
    // fit in `size` bytes with the '\0'. A lone surrogate becomes '?'.
    bool utf16_to_utf8(const uint16_t* units, int count, char* out, size_t size) {
        size_t n = 0;
        for (int i = 0; i < count && units[i]; i++) {
            uint32_t code = units[i];
            if (code >= 0xD800 && code < 0xDC00 && i + 1 < count &&
                units[i + 1] >= 0xDC00 && units[i + 1] < 0xE000)
                code = 0x10000 + ((code - 0xD800) << 10) + (units[++i] - 0xDC00);
            else if (code >= 0xD800 && code < 0xE000)
                code = '?';
            char bytes[UTF8_MAX_BYTES];
            size_t length = utf8_encode(code, bytes);
            if (n + length >= size)
                return false;
            memcpy(out + n, bytes, length);
            n += length;
        }
        out[n] = '\0';
        return n > 0;
    }

    // `long_name` is the UTF-8 name from the entries before it, or null.
    void to_info(const DirEntry& e, const char* long_name, uint64_t id, FileInfo* out) {
        *out = FileInfo{};
        if (long_name)
            strcpy(out->name, long_name);
        else
            short_to_string(e.name, e.case_flags, out->name);
        out->directory = e.attributes & kAttrDirectory;
        out->size = out->directory ? 0 : e.size;
        out->read_only = e.attributes & kAttrReadOnly;
        out->modified = from_fat_date(e.modified_date, e.modified_time);
        out->id = id;
        out->driver_data = e.first_cluster;
    }

    bool is_dot_entry(const FileInfo& f) {
        return !strcmp(f.name, ".") || !strcmp(f.name, "..");     // these never have long names
    }

    bool is_separator(char c) { return c == '/' || c == '\\'; }

    // Does the path component [s, s+length) name this entry?
    bool matches(const char* name, const char* s, size_t length) {
        for (size_t i = 0; i < length; i++)
            if (upper(s[i]) != upper(name[i]))      // also stops at name's '\0'
                return false;
        return name[length] == '\0';
    }

    // What a new entry is called on the disk.
    struct NewName {
        char     given[kMaxName];           // as the caller wrote it
        char     raw[11];                   // "HELLO   EXE"
        uint8_t  case_flags;
        uint16_t units[kMaxLongUnits];      // the long name, if it needs one
        int      unit_count;                // 0 = the short entry says it all
    };

    enum class ShortFit { kExact, kUpperCased, kNo };

    // "hello.exe" -> "HELLO   EXE". kExact if that with `case_flags` gives the name back,
    // kUpperCased if it has mixed case ("Hello.exe"), kNo if it isn't 8.3 at all.
    ShortFit to_short_name(const char* s, size_t length, char raw[11], uint8_t* case_flags) {
        memset(raw, ' ', 11);
        *case_flags = 0;
        size_t dot = 0;
        while (dot < length && s[dot] != '.')
            dot++;
        if (dot == 0 || dot > 8)
            return ShortFit::kNo;
        if (dot < length && (length - dot - 1 == 0 || length - dot - 1 > 3))
            return ShortFit::kNo;
        bool lower_seen[2] = {}, upper_seen[2] = {};    // in the name and in the extension
        for (size_t i = 0; i < length; i++) {
            if (i == dot)
                continue;
            if (s[i] <= ' ' || s[i] > '~')
                return ShortFit::kNo;
            for (const char* bad = "\"*+,./:;<=>?[\\]|"; *bad; bad++)
                if (s[i] == *bad)
                    return ShortFit::kNo;
            int part = i > dot;
            lower_seen[part] |= s[i] >= 'a' && s[i] <= 'z';
            upper_seen[part] |= s[i] >= 'A' && s[i] <= 'Z';
            raw[i < dot ? i : 8 + i - dot - 1] = upper(s[i]);
        }
        if ((lower_seen[0] && upper_seen[0]) || (lower_seen[1] && upper_seen[1]))
            return ShortFit::kUpperCased;
        *case_flags = (lower_seen[0] ? kCaseLowerBase : 0) | (lower_seen[1] ? kCaseLowerExt : 0);
        return ShortFit::kExact;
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
}

namespace kernel::fs {
    // One FAT16 volume. The functions in the anonymous namespace above know
    // nothing of a volume; the ones in here read and change one.
    class Fat16 final : public FileSystem {
    public:
        explicit Fat16(BlockDevice& device) : m_device(device) {}
        ~Fat16() override { delete m_cache; }

        const char* type() const override { return "FAT16"; }

        // Reads the boot sector. False if it isn't FAT16.
        bool init() {
            debug::SerialPrinter p;
            // The boot sector is the first 512 bytes, whatever the sector size.
            uint32_t device_sector = m_device.sector_size();
            uint8_t* first = new uint8_t[device_sector];
            bool read = m_device.read(0, 1, first);
            BootSector b;
            memcpy(&b, first, sizeof(b));
            bool signature = first[510] == 0x55 && first[511] == 0xAA;
            delete[] first;
            if (!read)
                return false;

            // FAT's sectors may be bigger than the device's, but not smaller.
            uint32_t size = b.bytes_per_sector;
            uint64_t total = b.total_sectors16 ? b.total_sectors16 : b.total_sectors32;
            if (!signature || size < 512 || size > 4096 || (size & (size - 1)) || size % device_sector ||
                b.sectors_per_cluster == 0 || b.fat_count == 0 || b.sectors_per_fat == 0 ||
                total * size > m_device.sector_count() * device_sector) {
                p.print("FAT: not a FAT12/16 volume\n");
                return false;
            }
            m_sector_size = size;
            m_entries_per_sector = size / sizeof(DirEntry);
            m_cache = new BlockCache(m_device, size, kCacheBytes / size);

            m_cluster_sectors = b.sectors_per_cluster;
            m_cluster_bytes = m_cluster_sectors * m_sector_size;
            m_fat_start = b.reserved_sectors;
            m_fat_sectors = b.sectors_per_fat;
            m_fat_count = b.fat_count;
            m_free_hint = 2;
            m_root_start = m_fat_start + (uint32_t)b.fat_count * b.sectors_per_fat;
            m_root_sectors = (b.root_entries + m_entries_per_sector - 1) / m_entries_per_sector;
            m_data_start = m_root_start + m_root_sectors;
            uint32_t clusters = total > m_data_start ? (uint32_t)((total - m_data_start) / m_cluster_sectors) : 0;
            m_cluster_end = clusters + 2;

            // By definition, the number of clusters alone decides the FAT type.
            if (clusters < 4085 || clusters >= 65525 ||
                m_cluster_end > b.sectors_per_fat * (m_sector_size / 2)) {
                p.print("FAT: %u clusters, so not FAT16\n", clusters);
                return false;
            }
            p.print("FAT: FAT16, %u clusters of %u bytes, sectors of %u\n", clusters, m_cluster_bytes, m_sector_size);
            return true;
        }

        int find(const char* path, FileInfo* out) override {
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

        int entry_at(const FileInfo& directory, uint32_t index, FileInfo* out) override {
            if (!directory.directory)
                return -BOS_ENOTDIR;
            bool found = false;
            int error = walk_directory(directory, [&](const FileInfo& entry, const char*) {
                if (index-- == 0) {
                    *out = entry;
                    found = true;
                }
                return found;
            });
            return error ? error : found;
        }

        int open(const char* path, File* out) override {
            int error = find(path, &out->info);
            if (error)
                return error;
            if (out->info.directory)
                return -BOS_EISDIR;
            out->position = 0;
            out->cursor = cluster_of(out->info);
            return 0;
        }

        int64_t read(File* file, void* out, size_t size) override {
            uint64_t left = file->info.size - file->position;
            if (size > left)
                size = left;
            size_t done = 0;
            while (done < size) {
                if (!valid_cluster((uint16_t)file->cursor))
                    return -BOS_EIO;
                uint32_t in_cluster = file->position % m_cluster_bytes;
                uint32_t in_sector  = file->position % m_sector_size;
                BlockCache::Block sector = m_cache->read(cluster_sector((uint16_t)file->cursor) + in_cluster / m_sector_size);
                if (!sector)
                    return -BOS_EIO;
                size_t n = m_sector_size - in_sector;
                if (n > size - done)
                    n = size - done;
                memcpy((uint8_t*)out + done, sector.data() + in_sector, n);
                done += n;
                file->position += n;
                if (file->position % m_cluster_bytes == 0 && file->position < file->info.size)
                    file->cursor = next_cluster((uint16_t)file->cursor);
            }
            return done;
        }

        int seek_end(File* file) override {
            // Walk on from where we are: the end can only be further along the chain.
            while (file->position < file->info.size) {
                uint64_t left = file->info.size - file->position;
                uint32_t to_next = m_cluster_bytes - file->position % m_cluster_bytes;
                file->position += left < to_next ? left : to_next;
                if (file->position < file->info.size && !(file->cursor = next_cluster((uint16_t)file->cursor)))
                    return -BOS_EIO;
            }
            return 0;
        }

        int create(const char* path, File* out) override {
            FileInfo parent;
            const char* name;
            size_t length;
            int error = find_parent(path, &parent, &name, &length);
            if (error)
                return error;

            error = lookup(parent, name, length, &out->info);
            if (error == -BOS_ENOENT) {
                NewName new_name;
                error = make_name(parent, name, length, &new_name);
                if (error)
                    return error;
                DirEntry entry = {};
                entry.attributes = kAttrArchive;
                set_modified_now(&entry);
                error = add_entry(parent, entry, new_name, &out->info);
            } else if (!error) {
                if (out->info.directory)
                    return -BOS_EISDIR;
                if (out->info.read_only)
                    return -BOS_EACCES;
                // First the entry, then the clusters: if only half of this reaches the
                // disk, space is lost, but no file points to clusters of another one.
                uint16_t old = cluster_of(out->info);
                out->info.driver_data = 0;
                out->info.size = 0;
                error = change_entry(out->info.id, [](DirEntry& e) {
                    e.first_cluster = 0;
                    e.size = 0;
                    set_modified_now(&e);
                });
                if (!error)
                    error = free_chain(old);
            }
            out->position = 0;
            out->cursor = 0;
            return error;
        }

        int64_t write(File* file, const void* data, size_t size) override {
            FileInfo& info = file->info;
            if (info.read_only)
                return -BOS_EACCES;
            if (size > UINT32_MAX - file->position)     // sizes have 32 bits
                size = UINT32_MAX - file->position;
            const uint16_t old_first = cluster_of(info);

            int error = 0;
            size_t done = 0;
            while (done < size) {
                uint32_t in_cluster = file->position % m_cluster_bytes;
                uint32_t in_sector  = file->position % m_sector_size;
                if (in_cluster == 0 && file->position == info.size) {
                    // At the end, and the last cluster is full (or there is none yet).
                    int next = allocate_cluster();
                    if (next < 0) {
                        error = next;
                        break;
                    }
                    if (info.size == 0) {
                        info.driver_data = next;
                    } else if (!set_fat((uint16_t)file->cursor, next)) {
                        error = -BOS_EIO;
                        break;
                    }
                    file->cursor = next;
                }
                if (!valid_cluster((uint16_t)file->cursor)) {
                    error = -BOS_EIO;
                    break;
                }
                size_t n = m_sector_size - in_sector;
                if (n > size - done)
                    n = size - done;
                uint64_t where = cluster_sector((uint16_t)file->cursor) + in_cluster / m_sector_size;
                // Nothing to keep if all of it is written, or it is past the end of the file.
                bool whole = n == m_sector_size || (in_sector == 0 && file->position >= info.size);
                BlockCache::Block sector = whole ? m_cache->overwrite(where) : m_cache->read(where);
                if (!sector) {
                    error = -BOS_EIO;
                    break;
                }
                memcpy(sector.data() + in_sector, (const uint8_t*)data + done, n);
                sector.changed();
                sector.release();
                done += n;
                file->position += n;
                if (file->position > info.size)
                    info.size = file->position;
                if (file->position % m_cluster_bytes == 0 && file->position < info.size)
                    file->cursor = next_cluster((uint16_t)file->cursor);
            }

            if (done || cluster_of(info) != old_first) {
                int failed = change_entry(info.id, [&](DirEntry& e) {
                    e.first_cluster = cluster_of(info);
                    e.size = (uint32_t)info.size;    // at most 4 GiB - 1: write() stops there
                    e.attributes |= kAttrArchive;
                    set_modified_now(&e);
                });
                if (failed)
                    return failed;
            }
            return done ? (int64_t)done : error;
        }

        int make_directory(const char* path) override {
            FileInfo parent, info;
            const char* name;
            size_t length;
            int error = find_parent(path, &parent, &name, &length);
            if (error)
                return error == -BOS_EINVAL ? -BOS_EEXIST : error;      // the root
            error = lookup(parent, name, length, &info);
            if (error != -BOS_ENOENT)
                return error ? error : -BOS_EEXIST;

            NewName new_name;
            error = make_name(parent, name, length, &new_name);
            if (error)
                return error;
            DirEntry entry = {};
            int cluster = allocate_cluster();
            if (cluster < 0)
                return cluster;
            entry.attributes = kAttrDirectory;
            set_modified_now(&entry);
            entry.first_cluster = cluster;

            // Every directory but the root starts with "." (itself) and ".." (its parent).
            if (!clear_cluster(cluster)) {
                error = -BOS_EIO;
            } else {
                error = change_entry(entry_id(cluster_sector(cluster), 0), [&](DirEntry& e) {
                    e = entry;                      // the name, from add_entry, isn't there yet
                    memcpy(e.name, ".          ", 11);
                });
                if (!error)
                    error = change_entry(entry_id(cluster_sector(cluster), 1), [&](DirEntry& e) {
                        e = entry;
                        memcpy(e.name, "..         ", 11);
                        e.first_cluster = cluster_of(parent);
                    });
                if (!error)
                    error = add_entry(parent, entry, new_name, &info);
            }
            if (error)
                free_chain(cluster);
            return error;
        }

        int remove(const char* path) override {
            FileInfo parent, info;
            const char* name;
            size_t length;
            int error = find_parent(path, &parent, &name, &length);
            if (error)
                return error;
            error = lookup(parent, name, length, &info);
            if (error)
                return error;
            if (is_dot_entry(info))
                return -BOS_EINVAL;
            if (info.read_only)
                return -BOS_EACCES;
            if (info.directory) {
                bool empty = true;
                error = walk_directory(info, [&](const FileInfo& entry, const char*) {
                    empty = is_dot_entry(entry);
                    return !empty;
                });
                if (error)
                    return error;
                if (!empty)
                    return -BOS_ENOTEMPTY;
            }

            error = delete_entry(parent, info);
            return error ? error : free_chain(cluster_of(info));
        }

        int rename(const char* from, const char* to) override {
            FileInfo from_parent, to_parent, info, existing;
            const char* from_name;
            const char* to_name;
            size_t from_length, to_length;
            int error = find_parent(from, &from_parent, &from_name, &from_length);
            if (!error)
                error = lookup(from_parent, from_name, from_length, &info);
            if (error)
                return error;               // -BOS_EINVAL for the root too
            if (is_dot_entry(info))
                return -BOS_EINVAL;
            error = find_parent(to, &to_parent, &to_name, &to_length);
            if (error)
                return error;

            // A directory can't go into itself: it would be cut off from the root.
            if (info.directory) {
                bool inside;
                error = is_inside(to_parent, cluster_of(info), &inside);
                if (error)
                    return error;
                if (inside)
                    return -BOS_EINVAL;
            }

            error = lookup(to_parent, to_name, to_length, &existing);
            bool same = !error && existing.id == info.id;
            if (same) {
                // The same entry: a new case ("readme.txt" -> "ReadMe.txt"), or nothing at all.
                if (strlen(info.name) == to_length && !memcmp(info.name, to_name, to_length))
                    return 0;
            } else if (!error) {
                // As on Unix, a file replaces a file. Anything else is refused.
                if (existing.directory)
                    return info.directory ? -BOS_EEXIST : -BOS_EISDIR;
                if (info.directory)
                    return -BOS_ENOTDIR;
                if (existing.read_only)
                    return -BOS_EACCES;
                error = delete_entry(to_parent, existing);
                if (!error)
                    error = free_chain(cluster_of(existing));
                if (error)
                    return error;
            } else if (error != -BOS_ENOENT) {
                return error;
            }

            NewName new_name;
            error = make_name(to_parent, to_name, to_length, &new_name);
            if (error)
                return error;
            DirEntry entry = {};
            error = change_entry(info.id, [&](DirEntry& e) { entry = e; });
            if (error)
                return error;

            // First the new entry, then the old one goes: if only half of this reaches
            // the disk, the file has two names, which a disk check repairs, rather than none.
            FileInfo moved;
            error = add_entry(to_parent, entry, new_name, &moved);
            if (!error && info.directory && cluster_of(from_parent) != cluster_of(to_parent)) {
                FileInfo dots;
                error = lookup(info, "..", 2, &dots);
                if (!error)
                    error = change_entry(dots.id, [&](DirEntry& e) {
                        e.first_cluster = cluster_of(to_parent);
                    });
            }
            return error ? error : delete_entry(from_parent, info);
        }

        int flush() override { return m_cache->flush() ? 0 : -BOS_EIO; }

        int details(const FileInfo& file, Fat16Details* out) {
            out->first_cluster = cluster_of(file);
            out->entry_sector = entry_sector(file);
            out->entry_index = entry_index(file);
            out->short_name[0] = '\0';
            if (file.id == 0)
                return 0;                       // the root has no entry
            BlockCache::Block sector = m_cache->read(out->entry_sector);
            if (!sector)
                return -BOS_EIO;
            short_to_string(sector.as<DirEntry>()[out->entry_index].name, 0, out->short_name);
            return 0;
        }

    private:
        // Disk layout: reserved | FAT copies | root directory | clusters 2, 3, ...
        BlockDevice& m_device;
        BlockCache*  m_cache = nullptr;     // FAT's sectors of the device
        uint32_t m_sector_size, m_entries_per_sector;
        uint32_t m_cluster_sectors, m_cluster_bytes;
        uint32_t m_fat_sectors, m_fat_count;
        uint32_t m_fat_start, m_root_start, m_root_sectors, m_data_start;
        uint32_t m_cluster_end;             // first invalid cluster number
        uint32_t m_free_hint;               // where to start looking for a free cluster

        bool valid_cluster(uint32_t c) { return c >= 2 && c < m_cluster_end; }

        // Entries are numbered across the volume: sector * entries per sector + index.
        uint64_t entry_id(uint64_t sector, uint32_t index) { return sector * m_entries_per_sector + index; }
        uint32_t entry_sector(const FileInfo& f) { return (uint32_t)(f.id / m_entries_per_sector); }
        uint32_t entry_index(const FileInfo& f) { return (uint32_t)(f.id % m_entries_per_sector); }
        uint64_t cluster_sector(uint32_t c) { return m_data_start + (uint64_t)(c - 2) * m_cluster_sectors; }

        // The FAT is an array of 16-bit "next cluster" numbers. 0 = chain ends or is broken.
        uint32_t fat_per_sector() const { return m_sector_size / 2; }

        uint16_t next_cluster(uint16_t cluster) {
            BlockCache::Block sector = m_cache->read(m_fat_start + cluster / fat_per_sector());
            if (!sector)
                return 0;
            uint16_t next = sector.as<uint16_t>()[cluster % fat_per_sector()];
            return valid_cluster(next) ? next : 0;
        }

        // In the first FAT, and the other copies become the same.
        bool set_fat(uint16_t cluster, uint16_t value) {
            uint32_t at = m_fat_start + cluster / fat_per_sector();
            BlockCache::Block first = m_cache->read(at);
            if (!first)
                return false;
            first.as<uint16_t>()[cluster % fat_per_sector()] = value;
            first.changed();
            for (uint32_t copy = 1; copy < m_fat_count; copy++) {
                BlockCache::Block other = m_cache->overwrite(at + copy * m_fat_sectors);
                if (!other)
                    return false;
                memcpy(other.data(), first.data(), m_sector_size);
                other.changed();
            }
            return true;
        }

        // Takes a free cluster, marked as the end of a chain. Returns it or -BOS_E...
        int allocate_cluster() {
            BlockCache::Block sector;
            uint32_t count = m_cluster_end - 2;
            for (uint32_t i = 0; i < count; i++) {
                uint32_t c = 2 + (m_free_hint - 2 + i) % count;
                uint32_t at = m_fat_start + c / fat_per_sector();
                if (!sector || sector.number() != at) {
                    sector = m_cache->read(at);
                    if (!sector)
                        return -BOS_EIO;
                }
                if (sector.as<uint16_t>()[c % fat_per_sector()] != kFatFree)
                    continue;
                sector.release();
                if (!set_fat(c, kFatEnd))
                    return -BOS_EIO;
                m_free_hint = c + 1 < m_cluster_end ? c + 1 : 2;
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
            for (uint32_t s = 0; s < m_cluster_sectors; s++) {
                BlockCache::Block sector = m_cache->overwrite(cluster_sector(cluster) + s);
                if (!sector)
                    return false;
                memset(sector.data(), 0, m_sector_size);    // it may have been in the cache
                sector.changed();
            }
            return true;
        }

        // Calls visit(entry, sector, index) for every entry until it returns true:
        // also for deleted ones, long names and the one that marks the end. With
        // `past_end` it goes on after that one, to the last entry the directory has.
        template <typename Visit>
        int walk_entries(const FileInfo& dir, Visit visit, bool past_end = false) {
            bool root = cluster_of(dir) == 0;       // fixed area instead of a cluster chain
            uint16_t cluster = cluster_of(dir);
            if (!root && !valid_cluster(cluster))
                return -BOS_EIO;

            // The bound stops a damaged, circular chain.
            for (uint32_t hops = 0; hops < m_cluster_end; hops++) {
                uint64_t first = root ? m_root_start : cluster_sector(cluster);
                uint32_t count = root ? m_root_sectors : m_cluster_sectors;
                for (uint32_t s = 0; s < count; s++) {
                    BlockCache::Block sector = m_cache->read(first + s);
                    if (!sector)
                        return -BOS_EIO;
                    const DirEntry* entries = sector.as<DirEntry>();
                    for (uint32_t i = 0; i < m_entries_per_sector; i++)
                        if (visit(entries[i], (uint32_t)(first + s), i) ||
                            (!past_end && (uint8_t)entries[i].name[0] == kEntryEnd))
                            return 0;
                }
                if (root || !(cluster = next_cluster(cluster)))
                    return 0;
            }
            return -BOS_EIO;
        }

        // Calls visit(FileInfo, short name) for each file and directory until it returns true.
        template <typename Visit>
        int walk_directory(const FileInfo& dir, Visit visit) {
            // The long name being collected: `next` is the order of the part that
            // must come next, 0 once all are there, -1 if there is none.
            uint16_t units[kMaxLongEntries * kLongUnitsPerEntry];
            int next = -1, count = 0;
            uint8_t checksum = 0;

            return walk_entries(dir, [&](const DirEntry& e, uint32_t sector, uint32_t index) {
                uint8_t first = (uint8_t)e.name[0];
                if (first == kEntryEnd || first == kEntryDeleted) {
                    next = -1;
                    return false;
                }
                if (e.attributes == kAttrLongName) {
                    const uint8_t* raw = (const uint8_t*)&e;
                    int order = first & 0x1F;
                    if (first & kLongLast) {
                        next = order >= 1 && order <= kMaxLongEntries ? order : -1;
                        count = order * kLongUnitsPerEntry;
                        checksum = raw[kLongChecksumOffset];
                    } else if (order != next || raw[kLongChecksumOffset] != checksum) {
                        next = -1;              // out of order: forget it
                    }
                    if (next > 0) {
                        for (int i = 0; i < kLongUnitsPerEntry; i++) {
                            const uint8_t* unit = raw + kLongUnitOffsets[i];
                            units[(order - 1) * kLongUnitsPerEntry + i] = (uint16_t)(unit[0] | unit[1] << 8);
                        }
                        next--;
                    }
                    return false;
                }
                bool has_long = next == 0 && checksum == short_checksum(e);
                next = -1;
                if (e.attributes & kAttrVolumeLabel)
                    return false;
                char long_name[kMaxName];
                if (has_long && !utf16_to_utf8(units, count, long_name, sizeof(long_name)))
                    has_long = false;           // too long as UTF-8: the short name will do
                FileInfo info;
                to_info(e, has_long ? long_name : nullptr, entry_id(sector, index), &info);
                char short_name[13];                // "HELLOW~1.EXE": finds it too
                short_to_string(e.name, 0, short_name);
                return (bool)visit(info, (const char*)short_name);
            });
        }

        int lookup(const FileInfo& directory, const char* name, size_t length, FileInfo* out) {
            bool found = false;
            int error = walk_directory(directory, [&](const FileInfo& entry, const char* short_name) {
                if (!matches(entry.name, name, length) && !matches(short_name, name, length))
                    return false;
                *out = entry;
                return found = true;
            });
            return error ? error : found ? 0 : -BOS_ENOENT;
        }

        // Splits a path into the directory, which must exist, and the last name,
        // which may not. -BOS_EINVAL if there is no name: the path is the root.
        int find_parent(const char* path, FileInfo* parent, const char** name, size_t* length) {
            *parent = FileInfo{};                   // the root: id 0, cluster 0
            parent->directory = true;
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

        // An alias no other entry of the directory has: "My long name.html" -> "MYLONG~1.HTM".
        int make_alias(const FileInfo& dir, const char* s, size_t length, char raw[11]) {
            // The extension starts after the last dot, unless that is the first character.
            size_t dot = length;
            for (size_t i = length; i-- > 1;)
                if (s[i] == '.') {
                    dot = i;
                    break;
                }
            char base[8], extension[3];
            size_t base_length = 0, extension_length = 0;
            for (size_t i = 0; i < length; i++) {
                if (i == dot)
                    continue;
                char c = s[i];
                if ((uint8_t)c >= 0x80) {
                    if (((uint8_t)c & 0xC0) == 0x80)
                        continue;               // the rest of a character already counted
                    c = '_';
                } else if (c == ' ' || (c == '.' && i < dot)) {
                    continue;
                } else if (strchr("+,;=[]", c)) {
                    c = '_';
                }
                if (i < dot && base_length < sizeof(base))
                    base[base_length++] = upper(c);
                else if (i > dot && extension_length < sizeof(extension))
                    extension[extension_length++] = upper(c);
            }
            if (base_length == 0)
                base[base_length++] = '_';

            for (uint32_t n = 1; n <= 999999; n++) {
                char tail[8];
                size_t tail_length = 0;
                for (uint32_t d = n; d; d /= 10)
                    tail[tail_length++] = (char)('0' + d % 10);
                tail[tail_length++] = '~';
                memset(raw, ' ', 11);
                size_t keep = base_length < 8 - tail_length ? base_length : 8 - tail_length;
                memcpy(raw, base, keep);
                for (size_t i = 0; i < tail_length; i++)
                    raw[keep + i] = tail[tail_length - 1 - i];
                memcpy(raw + 8, extension, extension_length);

                char candidate[13];
                short_to_string(raw, 0, candidate);
                bool taken = false;
                int error = walk_directory(dir, [&](const FileInfo&, const char* short_name) {
                    return taken = !strcmp(short_name, candidate);
                });
                if (error)
                    return error;
                if (!taken)
                    return 0;
            }
            return -BOS_EEXIST;
        }

        // Checks a name for a new entry and works out what to store. The caller has
        // made sure that no entry of `dir` has it already.
        int make_name(const FileInfo& dir, const char* s, size_t length, NewName* out) {
            if (length >= sizeof(out->given))
                return -BOS_EINVAL;
            memcpy(out->given, s, length);
            out->given[length] = '\0';
            // Windows drops a dot or space at the end, so it couldn't open such a file.
            if (!strcmp(out->given, ".") || !strcmp(out->given, "..") || s[length - 1] == '.' || s[length - 1] == ' ')
                return -BOS_EINVAL;
            int count = utf8_to_utf16(s, length, out->units, kMaxLongUnits);
            if (count <= 0)
                return -BOS_EINVAL;
            for (int i = 0; i < count; i++)
                if (out->units[i] < 0x20 || (out->units[i] < 0x80 && strchr("\"*/:<>?\\|", out->units[i])))
                    return -BOS_EINVAL;

            out->unit_count = 0;
            switch (to_short_name(s, length, out->raw, &out->case_flags)) {
            case ShortFit::kExact:
                return 0;
            case ShortFit::kUpperCased:         // "README.TXT" can't be taken: it would match
                out->case_flags = 0;
                out->unit_count = count;
                return 0;
            default:
                out->case_flags = 0;
                out->unit_count = count;
                return make_alias(dir, s, length, out->raw);
            }
        }

        // Changes a directory entry on the disk: change(DirEntry&).
        template <typename Change>
        int change_entry(uint64_t id, Change change) {
            BlockCache::Block sector = m_cache->read(id / m_entries_per_sector);
            if (!sector)
                return -BOS_EIO;
            change(sector.as<DirEntry>()[id % m_entries_per_sector]);
            sector.changed();
            return 0;
        }

        // Puts an entry, with the parts of its long name before it, into the first run
        // of free places in a directory that is long enough. The directory grows if
        // there is none. `entry` gets its name from `name`.
        int add_entry(const FileInfo& directory, DirEntry entry, const NewName& name, FileInfo* out) {
            memcpy(entry.name, name.raw, 11);
            entry.case_flags = name.case_flags;
            int long_entries = (name.unit_count + kLongUnitsPerEntry - 1) / kLongUnitsPerEntry;
            int needed = long_entries + 1;

            // Past the end marker every place is free, whatever it holds.
            struct { uint32_t sector, index; } run[kMaxLongEntries + 1];
            int found = 0;
            bool past_end = false;
            int error = walk_entries(directory, [&](const DirEntry& e, uint32_t s, uint32_t i) {
                past_end |= (uint8_t)e.name[0] == kEntryEnd;
                if (!past_end && (uint8_t)e.name[0] != kEntryDeleted) {
                    found = 0;
                    return false;
                }
                run[found++] = { s, i };
                return found == needed;
            }, true);
            if (error)
                return error;

            // Not enough: the free places at the end go on into new clusters.
            while (found < needed) {
                if (cluster_of(directory) == 0)
                    return -BOS_ENOSPC;             // the root has a fixed size
                uint16_t last = cluster_of(directory);
                while (uint16_t next = next_cluster(last))
                    last = next;
                int cluster = allocate_cluster();
                if (cluster < 0)
                    return cluster;
                // Cleared before it is linked: zeros mean "no more entries".
                if (!clear_cluster(cluster) || !set_fat(last, cluster))
                    return -BOS_EIO;
                for (uint32_t s = 0; s < m_cluster_sectors && found < needed; s++)
                    for (uint32_t i = 0; i < m_entries_per_sector && found < needed; i++)
                        run[found++] = { (uint32_t)cluster_sector(cluster) + s, i };
            }

            // The short entry goes last: until it is there, the others are ignored.
            uint8_t checksum = short_checksum(entry);
            for (int k = 0; k < long_entries && !error; k++) {
                int order = long_entries - k;
                error = change_entry(entry_id(run[k].sector, run[k].index), [&](DirEntry& e) {
                    uint8_t* raw = (uint8_t*)&e;
                    memset(raw, 0, sizeof(e));
                    raw[0] = (uint8_t)(order | (k == 0 ? kLongLast : 0));
                    e.attributes = kAttrLongName;
                    raw[kLongChecksumOffset] = checksum;
                    for (int i = 0; i < kLongUnitsPerEntry; i++) {
                        int at = (order - 1) * kLongUnitsPerEntry + i;
                        uint16_t unit = at < name.unit_count ? name.units[at] : at == name.unit_count ? 0 : 0xFFFF;
                        raw[kLongUnitOffsets[i]] = (uint8_t)unit;
                        raw[kLongUnitOffsets[i] + 1] = (uint8_t)(unit >> 8);
                    }
                });
            }
            if (error)
                return error;
            uint32_t sector = run[long_entries].sector, index = run[long_entries].index;
            to_info(entry, name.unit_count ? name.given : nullptr, entry_id(sector, index), out);
            return change_entry(out->id, [&](DirEntry& e) { e = entry; });
        }

        // Marks an entry of `directory` deleted, with the parts of its long name right
        // before it. Its clusters stay: the caller frees them, or gives them to another entry.
        int delete_entry(const FileInfo& directory, const FileInfo& info) {
            struct { uint32_t sector, index; } old[kMaxLongEntries + 1];
            int count = 0;
            int error = walk_entries(directory, [&](const DirEntry& e, uint32_t sector, uint32_t index) {
                bool here = entry_id(sector, index) == info.id;
                bool long_name = e.attributes == kAttrLongName && (uint8_t)e.name[0] != kEntryDeleted;
                if (!here && !long_name)
                    count = 0;
                else if (here || count < kMaxLongEntries)
                    old[count++] = { sector, index };
                return here;
            });
            for (int i = 0; i < count && !error; i++)
                error = change_entry(entry_id(old[i].sector, old[i].index), [](DirEntry& e) {
                    e.name[0] = (char)kEntryDeleted;
                });
            return error;
        }

        // Is `directory` the same as `ancestor`, or inside it? Follows ".." up to the root.
        int is_inside(FileInfo directory, uint16_t ancestor, bool* inside) {
            for (uint32_t hops = 0; hops < m_cluster_end; hops++) {
                if (cluster_of(directory) == ancestor) {
                    *inside = true;
                    return 0;
                }
                if (cluster_of(directory) == 0) {
                    *inside = false;
                    return 0;
                }
                int error = lookup(directory, "..", 2, &directory);
                if (error)
                    return error;
                directory.directory = true;     // ".." to the root has cluster 0, as it should
            }
            return -BOS_EIO;                    // a circle of ".." entries
        }
    };

    FileSystem* probe_fat16(BlockDevice& device) {
        Fat16* volume = new Fat16(device);
        if (volume->init())
            return volume;
        delete volume;
        return nullptr;
    }

    int fat16_details(const FileInfo& file, Fat16Details* out) {
        if (!file.volume || strcmp(file.volume->type(), "FAT16"))
            return -BOS_EINVAL;
        return static_cast<Fat16*>(file.volume)->details(file, out);
    }
}
