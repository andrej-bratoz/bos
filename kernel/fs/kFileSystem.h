#pragma once
#include <stddef.h>
#include <stdint.h>
#include <bos/date.h>
#include <bos/error.h>
#include "fs/kBlockDevice.h"

// What a filesystem driver implements, and the records of files it hands out.
//
// The rest of the kernel doesn't call drivers: it calls fs/kVfs.h, which works
// out which mounted volume a path is on and passes the rest of the path to that
// volume's driver. docs/FILESYSTEMS.md says how to add a driver.
namespace kernel::fs {
    class FileSystem;

    constexpr size_t kMaxName = 256;        // bytes of a name, with the '\0'

    // A file or directory, as find() and entry_at() describe it.
    struct FileInfo {
        char     name[kMaxName] = {};   // "Hello world.exe", UTF-8; "" for a volume's root
        bool     directory = false;
        bool     read_only = false;
        uint64_t size = 0;              // bytes; 0 for directories
        bos_date modified = {};         // year 0 = unknown

        // Set by the driver. Two FileInfos of one volume with the same id are the
        // same file, whatever its name. The root, too, has one id.
        uint64_t id = 0;
        // The driver's own, to find the file again without a path (FAT: its first cluster).
        uint64_t driver_data = 0;

        // The volume it is on. Set by fs/kVfs, not by drivers.
        FileSystem* volume = nullptr;
    };

    inline bool same_file(const FileInfo& a, const FileInfo& b) {
        return a.volume == b.volume && a.id == b.id;
    }

    // An open file, with the position the next read or write starts at.
    struct File {
        FileInfo info;
        uint64_t position = 0;
        uint64_t cursor = 0;            // the driver's own (FAT: the cluster `position` is in)
    };

    // One mounted volume. A driver derives from this; fs::probe() creates it.
    //
    // Paths are relative to the volume's root, with single '/' between names:
    // "docs/notes.txt", or "" for the root itself. There is never a '/' at the
    // start or end. How names compare (case or not) is up to the driver.
    //
    // Results are 0 or a negative BOS_E... code unless said otherwise. A driver
    // doesn't know which files are open: the callers make sure that a File isn't
    // used after its file was removed, replaced or written through another File.
    class FileSystem {
    public:
        virtual ~FileSystem() = default;

        virtual const char* type() const = 0;      // "FAT16", "ext2": for messages

        // ---- reading: every driver has these ------------------------------------

        virtual int find(const char* path, FileInfo* out) = 0;

        // The index-th entry of a directory, counting from 0. 1 = found,
        // 0 = there are fewer. "." and ".." are entries too, if the volume has them.
        virtual int entry_at(const FileInfo& directory, uint32_t index, FileInfo* out) = 0;

        // Opens a file at position 0. -BOS_EISDIR for a directory.
        virtual int open(const char* path, File* out) = 0;

        // Reads at file->position and moves it on. The number of bytes, 0 at the end.
        virtual int64_t read(File* file, void* out, size_t size) = 0;

        // Moves file->position to the end, for appending.
        virtual int seek_end(File* file) = 0;

        // ---- changing: a driver that only reads leaves these, -BOS_EROFS ---------

        // Opens a new, empty file at position 0. An existing file loses its contents.
        virtual int create(const char*, File*) { return -BOS_EROFS; }

        // Writes at file->position, which moves on; the file grows as needed. The
        // number of bytes: less than `size` if the volume filled up, -BOS_ENOSPC if none fit.
        virtual int64_t write(File*, const void*, size_t) { return -BOS_EROFS; }

        virtual int make_directory(const char*) { return -BOS_EROFS; }

        // A file or an empty directory. -BOS_ENOTEMPTY for a directory with files.
        virtual int remove(const char*) { return -BOS_EROFS; }

        // A new name, in the same directory or another one of this volume. A file
        // replaces a file of that name; a directory can't go into itself (-BOS_EINVAL).
        virtual int rename(const char*, const char*) { return -BOS_EROFS; }

        // Returns once all changes so far are on the device, and would survive a power cut.
        virtual int flush() { return 0; }
    };
}
