#pragma once
#include <stddef.h>
#include <stdint.h>
#include "fs/kBlockDevice.h"

// The blocks of a device that were used last, kept in memory, for filesystem
// drivers. A block is the filesystem's unit (FAT's sector, ext2's block): a
// whole number of the device's sectors.
//
//     BlockCache::Block b = cache.read(42);
//     if (!b)
//         return -BOS_EIO;
//     b.as<Entry>()[3].size = 0;
//     b.changed();                    // on the disk at flush(), or earlier
//
// A Block keeps its memory from being reused until it goes out of scope, so
// hold only a few at a time. Changes are written back by flush(), or when the
// block leaves the cache to make room: the order in which changed blocks reach
// the disk is not the order they were changed in.
//
// Not locked: one cache belongs to one volume, which is used under the VFS's lock.
namespace kernel::fs {
    class BlockCache {
        struct Buffer;

    public:
        class Block {
        public:
            Block() = default;
            Block(Block&& other) : m_cache(other.m_cache), m_buffer(other.m_buffer) { other.m_buffer = nullptr; }
            Block& operator=(Block&& other);
            ~Block() { release(); }
            Block(const Block&) = delete;
            Block& operator=(const Block&) = delete;

            // False if it couldn't be had: a read error, or a block past the end.
            explicit operator bool() const { return m_buffer != nullptr; }
            uint8_t* data() const;
            template <typename T> T* as() const { return (T*)data(); }
            uint64_t number() const;

            void changed();             // write it back
            void release();             // done with it before the end of the scope

        private:
            friend class BlockCache;
            Block(BlockCache* cache, Buffer* buffer) : m_cache(cache), m_buffer(buffer) {}
            BlockCache* m_cache = nullptr;
            Buffer*     m_buffer = nullptr;
        };

        // `block_size` must be a whole number of the device's sectors. Keeps up
        // to `capacity` blocks in memory (at least 8).
        BlockCache(BlockDevice& device, uint32_t block_size, uint32_t capacity);
        ~BlockCache();                  // writes back what changed, as far as it can

        uint32_t block_size() const { return m_block_size; }
        uint64_t block_count() const { return m_block_count; }

        Block read(uint64_t number);
        // For a block that is about to be overwritten completely: all zeros
        // unless it is in the cache already, and not read from the disk.
        Block overwrite(uint64_t number);

        // Writes back every changed block, then flushes the device. False on an
        // error; the blocks that couldn't be written stay changed.
        bool flush();

    private:
        Block get(uint64_t number, bool read_it);
        Buffer* find(uint64_t number);
        Buffer* take_free();            // the one used longest ago; null if all are held
        bool write_back(Buffer* b);
        uint32_t bucket(uint64_t number) const { return (uint32_t)(number * 0x9E3779B97F4A7C15ull >> 32) & (m_bucket_count - 1); }

        BlockDevice& m_device;
        uint32_t m_block_size, m_sectors_per_block;
        uint64_t m_block_count;
        uint32_t m_capacity, m_bucket_count;
        Buffer*  m_buffers;             // m_capacity of them
        Buffer** m_buckets;             // finds a buffer by block number
        uint64_t m_clock = 0;           // counts uses, to find the least recent one
    };
}
