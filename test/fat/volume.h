// A FAT16 volume in memory for the tests, formatted and mounted as the root
// of the tree, so kernel::fs (fs/kVfs.h) works on it.
#pragma once
#include "test.h"
#include "fs/kFat.h"
#include "fs/kVfs.h"
#include "fs/kRamDisk.h"
#include <bos/error.h>
#include <string>
#include <vector>

struct Volume {
    // 16 MiB with 512-byte clusters by default: a directory cluster holds only
    // 16 entries, so long names soon cross from one cluster into the next.
    // `sector_size` is the disk's and FAT's.
    explicit Volume(uint8_t sectors_per_cluster = 1, uint32_t sectors = 32768, uint32_t sector_size = 512);
    ~Volume();
    Volume(const Volume&) = delete;
    Volume& operator=(const Volume&) = delete;

    // Mounts it again, e.g. after a tool changed the image.
    void remount();
    // Writes what the driver's cache holds to `image`. The helpers below that
    // read the image call it; a test that looks at `image` itself must too.
    void flush();

    // Small helpers around kernel::fs. They return the BOS_E... code, or 0.
    int put(const std::string& path, const std::string& contents = "x");
    std::string get(const std::string& path);           // "" if it can't be read
    // Names in a directory, in the order list() gives, without "." and "..".
    std::vector<std::string> names(const std::string& directory);
    kernel::fs::FileInfo info(const std::string& path); // REQUIREs that it exists
    // What only FAT knows of it: the 8.3 alias, first cluster, entry location.
    kernel::fs::Fat16Details details(const std::string& path);
    std::string short_name(const std::string& path) { return details(path).short_name; }

    // Clusters the FAT marks as used.
    uint32_t used_clusters() const;

    // Does fsck.fat find nothing wrong? SKIPs the test if it isn't installed.
    bool fsck_clean() const;

    // Runs an mtools command on the image, as `<tool> -i <image> <arguments>`, and
    // mounts the result. SKIPs if mtools isn't installed. True if it succeeded.
    bool mtools(const std::string& tool, const std::string& arguments);

    std::vector<uint8_t> image;
    kernel::fs::RamDisk  disk;
    kernel::fs::FileSystem* volume = nullptr;
    uint32_t             cluster_end;   // first invalid cluster number
    uint32_t             fat_start = 1;
    uint32_t             sector_size;
};

// "a" * n: names of a given length.
inline std::string repeat(char c, size_t n) { return std::string(n, c); }
