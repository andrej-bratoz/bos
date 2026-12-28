#include "test.h"
#include "fs/kBlockCache.h"
#include <cstring>
#include <vector>

using namespace kernel;
using fs::BlockCache;

namespace {
    // Sectors in memory, counting reads, writes and flushes. Sector n starts with byte n.
    struct CountingDisk : fs::BlockDevice {
        explicit CountingDisk(uint64_t sectors, uint32_t size = 512) : size(size), data(sectors * size) {
            for (uint64_t s = 0; s < sectors; s++)
                data[s * size] = (uint8_t)s;
        }
        uint32_t sector_size() const override { return size; }
        uint64_t sector_count() const override { return data.size() / size; }
        bool read(uint64_t sector, uint32_t count, void* out) override {
            reads++;
            sectors_read += count;
            if (fail)
                return false;
            memcpy(out, &data[sector * size], (size_t)count * size);
            return true;
        }
        bool write(uint64_t sector, uint32_t count, const void* in) override {
            writes++;
            if (fail)
                return false;
            memcpy(&data[sector * size], in, (size_t)count * size);
            written.push_back(sector);
            return true;
        }
        bool flush() override { flushes++; return !fail; }

        uint32_t size;
        std::vector<uint8_t> data;
        std::vector<uint64_t> written;      // first sector of each write
        int reads = 0, sectors_read = 0, writes = 0, flushes = 0;
        bool fail = false;
    };
}

TEST(a_block_is_read_once) {
    CountingDisk disk(64);
    BlockCache cache(disk, 512, 8);
    for (int i = 0; i < 3; i++) {
        BlockCache::Block b = cache.read(5);
        REQUIRE(b);
        CHECK_EQ(b.data()[0], 5);
    }
    CHECK_EQ(disk.reads, 1);
}

TEST(blocks_may_span_several_sectors) {
    CountingDisk disk(64);
    BlockCache cache(disk, 2048, 8);
    CHECK_EQ(cache.block_count(), 16u);
    BlockCache::Block b = cache.read(3);            // sectors 12-15
    REQUIRE(b);
    CHECK_EQ(b.data()[0], 12);
    CHECK_EQ(b.data()[512], 13);
    CHECK_EQ(disk.sectors_read, 4);
    CHECK(!cache.read(16));                         // past the end
}

TEST(changes_reach_the_disk_at_flush) {
    CountingDisk disk(64);
    BlockCache cache(disk, 512, 8);
    {
        BlockCache::Block b = cache.read(7);
        b.data()[1] = 0xAB;
        b.changed();
    }
    CHECK_EQ(disk.data[7 * 512 + 1], 0);            // not yet
    CHECK(cache.flush());
    CHECK_EQ(disk.data[7 * 512 + 1], 0xAB);
    CHECK_EQ(disk.flushes, 1);
    CHECK(cache.flush());
    CHECK_EQ(disk.writes, 1);                       // nothing changed since
}

TEST(least_recently_used_block_leaves_and_is_written_back) {
    CountingDisk disk(64);
    BlockCache cache(disk, 512, 8);
    {
        BlockCache::Block b = cache.read(0);
        b.data()[1] = 1;
        b.changed();
    }
    for (int i = 1; i < 8; i++)
        cache.read(i);
    cache.read(0);                                  // used again: now 1 is the oldest
    CHECK_EQ(disk.writes, 0);
    cache.read(8);                                  // makes room: 1 goes
    CHECK_EQ(disk.writes, 0);
    int reads = disk.reads;
    cache.read(0);
    CHECK_EQ(disk.reads, reads);                    // 0 is still there
    cache.read(1);
    CHECK_EQ(disk.reads, reads + 1);                // 1 was not
    for (int i = 9; i < 20; i++)                    // now 0 goes too, with its change
        cache.read(i);
    CHECK_EQ(disk.data[1], 1);
}

TEST(held_blocks_stay) {
    CountingDisk disk(64);
    BlockCache cache(disk, 512, 8);
    std::vector<BlockCache::Block> held;
    for (int i = 0; i < 8; i++)
        held.push_back(cache.read(i));
    CHECK(!cache.read(8));                          // no room: every block is held
    held[3].release();
    BlockCache::Block b = cache.read(8);
    CHECK(b);
    CHECK_EQ(held[2].data()[0], 2);                 // the others are unharmed
}

TEST(overwrite_does_not_read) {
    CountingDisk disk(64);
    BlockCache cache(disk, 512, 8);
    BlockCache::Block b = cache.overwrite(9);
    REQUIRE(b);
    CHECK_EQ(disk.reads, 0);
    CHECK_EQ(b.data()[0], 0);                       // zeros, not the disk's 9
    b.data()[0] = 42;
    b.changed();
    b.release();
    CHECK_EQ(cache.read(9).data()[0], 42);          // and a read then sees the change
    CHECK(cache.flush());
    CHECK_EQ(disk.data[9 * 512], 42);
}

TEST(read_errors_give_no_block_and_are_not_remembered) {
    CountingDisk disk(64);
    BlockCache cache(disk, 512, 8);
    disk.fail = true;
    CHECK(!cache.read(4));
    disk.fail = false;
    BlockCache::Block b = cache.read(4);
    REQUIRE(b);
    CHECK_EQ(b.data()[0], 4);
}

TEST(failed_write_back_keeps_the_change) {
    CountingDisk disk(64);
    BlockCache cache(disk, 512, 8);
    {
        BlockCache::Block b = cache.read(2);
        b.data()[1] = 7;
        b.changed();
    }
    disk.fail = true;
    CHECK(!cache.flush());
    disk.fail = false;
    CHECK(cache.flush());
    CHECK_EQ(disk.data[2 * 512 + 1], 7);
}

TEST(moved_blocks_are_held_once) {
    CountingDisk disk(64);
    BlockCache cache(disk, 512, 8);
    BlockCache::Block a = cache.read(1);
    BlockCache::Block b = static_cast<BlockCache::Block&&>(a);
    CHECK(!a);
    CHECK(b);
    a = cache.read(2);
    b = static_cast<BlockCache::Block&&>(a);        // lets go of 1
    for (int i = 3; i < 10; i++)
        cache.read(i);                              // 1 can leave; 2 can't
    CHECK_EQ(b.data()[0], 2);
}

TEST(the_destructor_writes_back) {
    CountingDisk disk(64);
    {
        BlockCache cache(disk, 512, 8);
        BlockCache::Block b = cache.read(3);
        b.data()[1] = 9;
        b.changed();
    }
    CHECK_EQ(disk.data[3 * 512 + 1], 9);
}

TEST(big_device_sectors) {
    CountingDisk disk(16, 4096);
    BlockCache cache(disk, 4096, 8);
    CHECK_EQ(cache.block_count(), 16u);
    BlockCache::Block b = cache.read(15);
    REQUIRE(b);
    CHECK_EQ(b.data()[0], 15);
}
