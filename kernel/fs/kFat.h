#pragma once
#include "fs/kFileSystem.h"

// FAT16 with long (VFAT) names, in UTF-8, of up to 255 bytes. Every file also has
// a short 8.3 alias ("LONGFI~1.TXT"), which finds it too. Names ignore the case of
// A-Z but keep it as given. Files are at most 4 GiB - 1.
//
// The kernel uses it through fs/kVfs.h like any other filesystem.
namespace kernel::fs {
    // A FAT16 volume on `device`, or null if it isn't one. For fs::probe().
    FileSystem* probe_fat16(BlockDevice& device);

    // What only FAT has, for tests and disk tools.
    struct Fat16Details {
        char     short_name[13];    // "HELLOW~1.EXE"; "" for the root
        uint16_t first_cluster;     // 0 = the root directory, or an empty file
        uint32_t entry_sector;      // where its directory entry is; sector 0 for the root
        uint32_t entry_index;
    };
    // -BOS_EINVAL if `file` isn't on a FAT16 volume.
    int fat16_details(const FileInfo& file, Fat16Details* out);
}
