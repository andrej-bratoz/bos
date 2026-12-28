#include "fs/kBlockCache.h"
#include "base/cstring.h"

namespace kernel::fs {
    struct BlockCache::Buffer {
        uint64_t number;
        uint8_t* data;          // allocated when first used
        uint64_t last_used;
        uint32_t holders;       // Blocks pointing at it: it stays while there are any
        bool     valid;         // holds block `number`
        bool     changed;
        Buffer*  next;          // in its bucket
    };

    // ---- Block -----------------------------------------------------------------

    BlockCache::Block& BlockCache::Block::operator=(Block&& other) {
        if (this != &other) {
            release();
            m_cache = other.m_cache;
            m_buffer = other.m_buffer;
            other.m_buffer = nullptr;
        }
        return *this;
    }

    uint8_t* BlockCache::Block::data() const { return m_buffer->data; }
    uint64_t BlockCache::Block::number() const { return m_buffer->number; }
    void BlockCache::Block::changed() { m_buffer->changed = true; }

    void BlockCache::Block::release() {
        if (m_buffer) {
            m_buffer->holders--;
            m_buffer = nullptr;
        }
    }

    // ---- BlockCache ------------------------------------------------------------

    BlockCache::BlockCache(BlockDevice& device, uint32_t block_size, uint32_t capacity)
        : m_device(device), m_block_size(block_size),
          m_sectors_per_block(block_size / device.sector_size()),
          m_block_count(device.sector_count() / m_sectors_per_block),
          m_capacity(capacity < 8 ? 8 : capacity) {
        m_bucket_count = 1;
        while (m_bucket_count < m_capacity)
            m_bucket_count *= 2;
        m_buffers = new Buffer[m_capacity];
        m_buckets = new Buffer*[m_bucket_count];
        memset(m_buffers, 0, m_capacity * sizeof(Buffer));
        memset(m_buckets, 0, m_bucket_count * sizeof(Buffer*));
    }

    BlockCache::~BlockCache() {
        for (uint32_t i = 0; i < m_capacity; i++) {
            write_back(&m_buffers[i]);
            delete[] m_buffers[i].data;
        }
        delete[] m_buffers;
        delete[] m_buckets;
    }

    BlockCache::Block BlockCache::read(uint64_t number) { return get(number, true); }
    BlockCache::Block BlockCache::overwrite(uint64_t number) { return get(number, false); }

    BlockCache::Block BlockCache::get(uint64_t number, bool read_it) {
        if (number >= m_block_count)
            return {};
        Buffer* b = find(number);
        if (!b) {
            b = take_free();
            if (!b)
                return {};
            if (!b->data)
                b->data = new uint8_t[m_block_size];
            if (read_it) {
                if (!m_device.read(number * m_sectors_per_block, m_sectors_per_block, b->data))
                    return {};          // b stays free
            } else {
                memset(b->data, 0, m_block_size);
            }
            b->number = number;
            b->valid = true;
            b->next = m_buckets[bucket(number)];
            m_buckets[bucket(number)] = b;
        }
        b->holders++;
        b->last_used = ++m_clock;
        return Block(this, b);
    }

    BlockCache::Buffer* BlockCache::find(uint64_t number) {
        for (Buffer* b = m_buckets[bucket(number)]; b; b = b->next)
            if (b->number == number)
                return b;
        return nullptr;
    }

    BlockCache::Buffer* BlockCache::take_free() {
        Buffer* oldest = nullptr;
        for (uint32_t i = 0; i < m_capacity; i++) {
            Buffer* b = &m_buffers[i];
            if (b->holders)
                continue;
            if (!b->valid)
                return b;
            if (!oldest || b->last_used < oldest->last_used)
                oldest = b;
        }
        if (!oldest || !write_back(oldest))
            return nullptr;
        Buffer** link = &m_buckets[bucket(oldest->number)];
        while (*link != oldest)
            link = &(*link)->next;
        *link = oldest->next;
        oldest->valid = false;
        return oldest;
    }

    bool BlockCache::write_back(Buffer* b) {
        if (!b->valid || !b->changed)
            return true;
        if (!m_device.write(b->number * m_sectors_per_block, m_sectors_per_block, b->data))
            return false;
        b->changed = false;
        return true;
    }

    bool BlockCache::flush() {
        bool ok = true;
        for (uint32_t i = 0; i < m_capacity; i++)
            ok &= write_back(&m_buffers[i]);
        return m_device.flush() && ok;
    }
}
