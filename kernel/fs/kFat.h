#pragma once
#include <stddef.h>
#include <stdint.h>
#include "fs/kBlockDevice.h"

// Read-only FAT16 with 8.3 names (long names are skipped; files that have one
// are reachable by their short alias). Names ignore case. Paths use '/' or '\'.
// Functions that can fail return a negative BOS_E... code.
namespace kernel::fs {
    struct FileInfo {
        char     name[13];          // "HELLO.ELF"
        bool     directory;
        uint32_t size;              // 0 for directories
        uint16_t first_cluster;     // 0 = the root directory, or an empty file
    };

    // Use `device` as the one mounted volume. False if it isn't FAT16.
    bool mount(BlockDevice& device);

    int find(const char* path, FileInfo* out);

    // Calls `visit` for every entry of a directory.
    int list(const FileInfo& directory, void (*visit)(const FileInfo& entry));

    // An open file with a read position.
    struct File {
        FileInfo info;
        uint32_t position;
        uint16_t cluster;           // the one containing `position`
    };
    int     open(const char* path, File* out);
    int64_t read(File* file, void* out, size_t size);   // bytes read, 0 at the end
}
