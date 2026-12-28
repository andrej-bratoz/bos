#include "volume.h"
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

namespace {
    void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
    void put32(uint8_t* p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

    // The first of the commands that works, or "".
    std::string find_tool(const char* name) {
        for (const char* dir : { "", "/usr/sbin/", "/sbin/" }) {
            std::string path = std::string(dir) + name;
            std::string check = "command -v " + path + " >/dev/null 2>&1";
            if (system(check.c_str()) == 0)
                return path;
        }
        return "";
    }

    // The image in a temporary file, which goes when this does.
    struct TempImage {
        char path[64] = "/tmp/bos-fat-test-XXXXXX";
        explicit TempImage(const std::vector<uint8_t>& image) {
            int fd = mkstemp(path);
            REQUIRE(fd >= 0);
            REQUIRE(write(fd, image.data(), image.size()) == (ssize_t)image.size());
            close(fd);
        }
        void read_back(std::vector<uint8_t>& image) const {
            FILE* f = fopen(path, "rb");
            REQUIRE(f);
            REQUIRE(fread(image.data(), 1, image.size(), f) == image.size());
            fclose(f);
        }
        ~TempImage() { unlink(path); }
    };
}

Volume::Volume(uint8_t sectors_per_cluster, uint32_t sectors, uint32_t sector_size)
    : image((size_t)sectors * sector_size), disk(image.data(), image.size(), sector_size), sector_size(sector_size) {
    const uint32_t reserved = 1, fats = 2, root_entries = 512;
    const uint32_t root_sectors = root_entries * 32 / sector_size;
    uint32_t clusters = (sectors - reserved - root_sectors) / sectors_per_cluster;
    uint32_t fat_sectors = ((clusters + 2) * 2 + sector_size - 1) / sector_size;
    clusters = (sectors - reserved - fats * fat_sectors - root_sectors) / sectors_per_cluster;
    cluster_end = clusters + 2;

    uint8_t* b = image.data();
    b[0] = 0xEB; b[1] = 0x3C; b[2] = 0x90;
    memcpy(b + 3, "BOSTEST ", 8);
    put16(b + 11, (uint16_t)sector_size);
    b[13] = sectors_per_cluster;
    put16(b + 14, reserved);
    b[16] = fats;
    put16(b + 17, root_entries);
    if (sectors < 65536)
        put16(b + 19, (uint16_t)sectors);
    else
        put32(b + 32, sectors);
    b[21] = 0xF8;                       // a hard disk
    put16(b + 22, (uint16_t)fat_sectors);
    put16(b + 24, 32);                  // sectors per track
    put16(b + 26, 16);                  // heads
    b[36] = 0x80;                       // drive number
    b[38] = 0x29;                       // the next three fields are there
    put32(b + 39, 0x12345678);
    memcpy(b + 43, "NO NAME    ", 11);    // no label, as in the root directory
    memcpy(b + 54, "FAT16   ", 8);
    b[510] = 0x55; b[511] = 0xAA;
    for (uint32_t f = 0; f < fats; f++) {
        uint8_t* fat = b + (reserved + f * fat_sectors) * sector_size;
        put16(fat, 0xFFF8);             // the media byte, then "end of chain"
        put16(fat + 2, 0xFFFF);
    }
    remount();
}

void Volume::remount() {
    delete kernel::fs::unmount("");
    volume = kernel::fs::probe_fat16(disk);
    REQUIRE(volume);
    REQUIRE(kernel::fs::mount("", volume) == 0);
}

Volume::~Volume() { delete kernel::fs::unmount(""); }

void Volume::flush() { REQUIRE(volume->flush() == 0); }

kernel::fs::Fat16Details Volume::details(const std::string& path) {
    kernel::fs::Fat16Details d;
    REQUIRE(kernel::fs::fat16_details(info(path), &d) == 0);
    return d;
}

int Volume::put(const std::string& path, const std::string& contents) {
    kernel::fs::File f;
    int error = kernel::fs::create(path.c_str(), &f);
    if (error)
        return error;
    int64_t written = kernel::fs::write(&f, contents.data(), contents.size());
    if (written < 0)
        return (int)written;
    return written == (int64_t)contents.size() ? 0 : -BOS_ENOSPC;
}

std::string Volume::get(const std::string& path) {
    kernel::fs::File f;
    if (kernel::fs::open(path.c_str(), &f))
        return "";
    std::string contents(f.info.size, '\0');
    if (kernel::fs::read(&f, contents.data(), contents.size()) != (int64_t)contents.size())
        return "";
    return contents;
}

std::vector<std::string> Volume::names(const std::string& directory) {
    kernel::fs::FileInfo dir = info(directory), entry;
    std::vector<std::string> result;
    for (uint32_t i = 0; kernel::fs::entry_at(dir, i, &entry) == 1; i++)
        if (strcmp(entry.name, ".") && strcmp(entry.name, ".."))
            result.push_back(entry.name);
    return result;
}

kernel::fs::FileInfo Volume::info(const std::string& path) {
    kernel::fs::FileInfo out;
    int error = kernel::fs::find(path.c_str(), &out);
    if (error)
        test::fail(__FILE__, __LINE__, "no " + path + ": error " + std::to_string(error));
    REQUIRE(!error);
    return out;
}

uint32_t Volume::used_clusters() const {
    volume->flush();
    const uint8_t* fat = image.data() + fat_start * sector_size;
    uint32_t used = 0;
    for (uint32_t c = 2; c < cluster_end; c++)
        used += (fat[c * 2] | fat[c * 2 + 1] << 8) != 0;
    return used;
}

bool Volume::fsck_clean() const {
    static std::string fsck = find_tool("fsck.fat");
    if (fsck.empty())
        SKIP("fsck.fat isn't installed");
    REQUIRE(volume->flush() == 0);
    TempImage temp(image);
    // -n: only look. Exit code 0 = nothing wrong; else show what it found.
    std::string output = std::string(temp.path) + ".fsck";
    std::string command = fsck + " -n " + temp.path + " >" + output + " 2>&1";
    bool clean = system(command.c_str()) == 0;
    if (!clean) {
        std::string found;
        if (FILE* f = fopen(output.c_str(), "r")) {
            char line[512];
            while (fgets(line, sizeof(line), f))
                found += std::string("      ") + line;
            fclose(f);
        }
        test::fail(__FILE__, __LINE__, "fsck.fat found problems:\n" + found);
    }
    unlink(output.c_str());
    return clean;
}

bool Volume::mtools(const std::string& tool, const std::string& arguments) {
    static bool installed = !find_tool("mcopy").empty();
    if (!installed)
        SKIP("mtools isn't installed");
    flush();
    TempImage temp(image);
    std::string command = "LC_ALL=C.UTF-8 MTOOLS_SKIP_CHECK=1 " + tool + " -i " + temp.path + " " +
                          arguments + " >/dev/null 2>&1";
    bool ok = system(command.c_str()) == 0;
    temp.read_back(image);
    remount();
    return ok;
}
