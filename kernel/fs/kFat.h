#pragma once
#include <stddef.h>
#include <stdint.h>
#include "fs/kBlockDevice.h"

// FAT16 with 8.3 names (long names are skipped; files that have one
// are reachable by their short alias). Names ignore case. Paths use '/' or '\'.
// Functions that can fail return a negative BOS_E... code.
//
// Nothing here knows which files are open. A File goes stale if its file is
// removed, created again or written through another File: callers must prevent that.
namespace kernel::fs {
    struct FileInfo {
        char     name[13];          // "HELLO.ELF"
        bool     directory;
        uint32_t size;              // 0 for directories
        uint16_t first_cluster;     // 0 = the root directory, or an empty file
        bool     read_only = false;
        // Where its directory entry is on the disk. Sector 0 for the root, which has none.
        uint32_t entry_sector = 0;
        uint32_t entry_index  = 0;
        // Last change, as FAT stores it: year since 1980 << 9 | month << 5 | day
        // and hour << 11 | minute << 5 | seconds / 2. Date 0 = unknown.
        uint16_t modified_date = 0;
        uint16_t modified_time = 0;
    };

    // Use `device` as the one mounted volume. False if it isn't FAT16.
    bool mount(BlockDevice& device);

    int find(const char* path, FileInfo* out);

    // Calls `visit` for every entry of a directory.
    int list(const FileInfo& directory, void (*visit)(const FileInfo& entry));

    // The index-th entry of a directory, counting from 0 in the order list() gives.
    // 1 = found, 0 = there are fewer entries.
    int entry_at(const FileInfo& directory, uint32_t index, FileInfo* out);

    // An open file with a read position.
    struct File {
        FileInfo info;
        uint32_t position;
        // The one containing `position`; at the end of the file, its last one.
        uint16_t cluster;
    };
    int     open(const char* path, File* out);
    int64_t read(File* file, void* out, size_t size);   // bytes read, 0 at the end

    int seek_end(File* file);

    // Open a new, empty file. An existing one loses its contents.
    int create(const char* path, File* out);
    // Write at the read position, making the file longer as needed. Returns the bytes
    // written: less than `size` if the disk filled up, -BOS_ENOSPC if none fit.
    int64_t write(File* file, const void* data, size_t size);

    int make_directory(const char* path);
    int remove(const char* path);       // a file or an empty directory

    // Changes may sit in the drive's own cache until this is called.
    int flush();
}
