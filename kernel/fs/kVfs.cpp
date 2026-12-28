#include "fs/kVfs.h"
#include "fs/kFat.h"
#include "base/cstring.h"
#include "proc/kMutex.h"

namespace {
    using namespace kernel::fs;

    // Every driver, in the order probe() tries them. Each returns a new volume
    // for a device it knows, or null.
    FileSystem* (*const kDrivers[])(BlockDevice& device) = {
        probe_fat16,
    };

    constexpr int    kMaxMounts   = 8;
    constexpr size_t kMaxPath     = 1024;
    constexpr size_t kMaxMountName = 32;

    struct Mount {
        char        name[kMaxMountName];    // "" for the root
        FileSystem* volume;                 // null: a free place
        uint64_t    root_id;                // the id of the volume's root
    };
    Mount g_mounts[kMaxMounts];

    // Held by every function below, for the mount table and for the drivers,
    // which don't lock anything themselves.
    kernel::Mutex g_lock;

    bool is_separator(char c) { return c == '/' || c == '\\'; }
    char lower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }

    // Mount names ignore case, like the names on FAT.
    bool same_name(const char* name, const char* s, size_t length) {
        for (size_t i = 0; i < length; i++)
            if (lower(name[i]) != lower(s[i]))      // also stops at name's '\0'
                return false;
        return name[length] == '\0';
    }

    Mount* root_mount() {
        for (Mount& m : g_mounts)
            if (m.volume && !m.name[0])
                return &m;
        return nullptr;
    }

    Mount* mount_named(const char* name, size_t length) {
        for (Mount& m : g_mounts)
            if (m.volume && m.name[0] && same_name(m.name, name, length))
                return &m;
        return nullptr;
    }

    // A path of the tree, split into the volume and the path on that volume.
    struct Resolved {
        Mount*      mount;
        const char* rest;                   // into `buffer`; "" for the volume's root
        char        buffer[kMaxPath];
    };

    // "\ext//docs/a.txt/" -> the volume mounted as "ext", and "docs/a.txt".
    int resolve(const char* path, Resolved* out) {
        size_t n = 0;
        for (const char* p = path;;) {
            while (is_separator(*p))
                p++;
            if (!*p)
                break;
            if (n && n + 1 < kMaxPath)
                out->buffer[n++] = '/';
            while (*p && !is_separator(*p) && n + 1 < kMaxPath)
                out->buffer[n++] = *p++;
            if (n + 1 >= kMaxPath)
                return -BOS_EINVAL;
        }
        out->buffer[n] = '\0';

        size_t first = 0;
        while (out->buffer[first] && out->buffer[first] != '/')
            first++;
        if (Mount* m = first ? mount_named(out->buffer, first) : nullptr) {
            out->mount = m;
            out->rest = out->buffer + first + (out->buffer[first] == '/');
            return 0;
        }
        out->mount = root_mount();
        out->rest = out->buffer;
        return out->mount ? 0 : -BOS_ENOENT;
    }

    // Fills in what drivers leave out.
    void finish(const Mount& m, const char* rest, FileInfo* info) {
        info->volume = m.volume;
        if (!*rest && m.name[0])
            strcpy(info->name, m.name);     // a volume's root is called what it is mounted as
    }

    bool is_tree_root(const FileInfo& directory) {
        const Mount* root = root_mount();
        return root && directory.volume == root->volume && directory.id == root->root_id;
    }

    // Removing or renaming the root of a volume: the tree's own root, or a mount point.
    int refuse_volume_root(const Resolved& r) { return r.mount->name[0] ? -BOS_EBUSY : -BOS_EINVAL; }
}

namespace kernel::fs {
    // ---- volumes ---------------------------------------------------------------

    FileSystem* probe(BlockDevice& device) {
        MutexGuard guard(g_lock);
        for (auto driver : kDrivers)
            if (FileSystem* volume = driver(device))
                return volume;
        return nullptr;
    }

    int mount(const char* at, FileSystem* volume) {
        MutexGuard guard(g_lock);
        size_t length = strlen(at);
        if (!volume || length >= kMaxMountName)
            return -BOS_EINVAL;
        for (size_t i = 0; i < length; i++)
            if (is_separator(at[i]))
                return -BOS_EINVAL;
        if (length ? mount_named(at, length) : root_mount())
            return -BOS_EEXIST;
        FileInfo root;
        if (int error = volume->find("", &root))
            return error;
        for (Mount& m : g_mounts) {
            if (m.volume)
                continue;
            memcpy(m.name, at, length + 1);
            m.volume = volume;
            m.root_id = root.id;
            return 0;
        }
        return -BOS_ENOSPC;
    }

    bool mount_device(BlockDevice& device, const char* at) {
        MutexGuard guard(g_lock);
        FileSystem* volume = probe(device);
        if (!volume)
            return false;
        if (mount(at, volume) == 0)
            return true;
        delete volume;
        return false;
    }

    FileSystem* unmount(const char* at) {
        MutexGuard guard(g_lock);
        size_t length = strlen(at);
        Mount* m = length ? mount_named(at, length) : root_mount();
        if (!m)
            return nullptr;
        FileSystem* volume = m->volume;
        m->volume = nullptr;
        return volume;
    }

    // ---- files -----------------------------------------------------------------

    int find(const char* path, FileInfo* out) {
        MutexGuard guard(g_lock);
        Resolved r;
        int error = resolve(path, &r);
        if (!error)
            error = r.mount->volume->find(r.rest, out);
        if (!error)
            finish(*r.mount, r.rest, out);
        return error;
    }

    int list(const FileInfo& directory, void (*visit)(const FileInfo&)) {
        FileInfo entry;
        int result;
        for (uint32_t i = 0; (result = entry_at(directory, i, &entry)) == 1; i++)
            visit(entry);
        return result;
    }

    int entry_at(const FileInfo& directory, uint32_t index, FileInfo* out) {
        MutexGuard guard(g_lock);
        if (!directory.volume)
            return -BOS_EINVAL;
        if (!directory.directory)
            return -BOS_ENOTDIR;
        if (is_tree_root(directory)) {
            // The mount points come first.
            for (const Mount& m : g_mounts) {
                if (!m.volume || !m.name[0] || index-- > 0)
                    continue;
                int error = m.volume->find("", out);
                if (error)
                    return error;
                finish(m, "", out);
                return 1;
            }
        }
        int result = directory.volume->entry_at(directory, index, out);
        if (result == 1)
            out->volume = directory.volume;
        return result;
    }

    int open(const char* path, File* out) {
        MutexGuard guard(g_lock);
        Resolved r;
        int error = resolve(path, &r);
        if (!error)
            error = r.mount->volume->open(r.rest, out);
        if (!error)
            finish(*r.mount, r.rest, &out->info);
        return error;
    }

    int64_t read(File* file, void* out, size_t size) {
        MutexGuard guard(g_lock);
        return file->info.volume ? file->info.volume->read(file, out, size) : -BOS_EINVAL;
    }

    int seek_end(File* file) {
        MutexGuard guard(g_lock);
        return file->info.volume ? file->info.volume->seek_end(file) : -BOS_EINVAL;
    }

    int create(const char* path, File* out) {
        MutexGuard guard(g_lock);
        Resolved r;
        int error = resolve(path, &r);
        if (error)
            return error;
        if (!*r.rest)
            return -BOS_EISDIR;
        error = r.mount->volume->create(r.rest, out);
        if (!error)
            finish(*r.mount, r.rest, &out->info);
        return error;
    }

    int64_t write(File* file, const void* data, size_t size) {
        MutexGuard guard(g_lock);
        return file->info.volume ? file->info.volume->write(file, data, size) : -BOS_EINVAL;
    }

    int make_directory(const char* path) {
        MutexGuard guard(g_lock);
        Resolved r;
        int error = resolve(path, &r);
        if (error)
            return error;
        return *r.rest ? r.mount->volume->make_directory(r.rest) : -BOS_EEXIST;
    }

    int remove(const char* path) {
        MutexGuard guard(g_lock);
        Resolved r;
        int error = resolve(path, &r);
        if (error)
            return error;
        return *r.rest ? r.mount->volume->remove(r.rest) : refuse_volume_root(r);
    }

    int rename(const char* from, const char* to) {
        MutexGuard guard(g_lock);
        Resolved a, b;
        int error = resolve(from, &a);
        if (!error)
            error = resolve(to, &b);
        if (error)
            return error;
        if (!*a.rest)
            return refuse_volume_root(a);
        if (a.mount != b.mount)
            return -BOS_EXDEV;
        if (!*b.rest)
            return refuse_volume_root(b);
        return a.mount->volume->rename(a.rest, b.rest);
    }

    int flush() {
        MutexGuard guard(g_lock);
        int result = 0;
        for (Mount& m : g_mounts)
            if (m.volume)
                if (int error = m.volume->flush(); error && !result)
                    result = error;
        return result;
    }
}
