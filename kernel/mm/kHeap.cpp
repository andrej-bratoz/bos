#include <stdint.h>
#include "mm/kHeap.h"
#include "mm/kPmm.h"
#include "mm/kMemory.h"
#include "core/kPanic.h"
#include "base/cstring.h"

// Layout: memory comes from the PMM in "arenas" of contiguous pages (accessed
// through the HHDM). Each arena is carved into blocks:
//
//   [Block hdr | payload ....][Block hdr | payload ....] ...
//
// All blocks of all arenas are on one doubly linked list. Neighbours are
// merged on free only if they are physically adjacent.

namespace {
    using namespace kernel::mm;

    constexpr uint32_t kMagic       = 0xB10CB10C;
    constexpr size_t   kAlign       = 16;
    constexpr size_t   kMinArena    = 64 * 1024;
    constexpr size_t   kMinSplit    = 32;   // smallest payload worth splitting off

    struct Block {
        uint32_t magic;
        uint32_t free;
        size_t   size;      // payload bytes, multiple of kAlign
        Block*   next;
        Block*   prev;
    };
    static_assert(sizeof(Block) % kAlign == 0);

    Block* g_head = nullptr;
    Block* g_tail = nullptr;
    size_t g_arena_bytes = 0;

    inline uint8_t* payload(Block* b) { return (uint8_t*)b + sizeof(Block); }
    inline Block*   header(void* p)   { return (Block*)((uint8_t*)p - sizeof(Block)); }
    inline bool     adjacent(Block* a, Block* b) { return payload(a) + a->size == (uint8_t*)b; }

    void insert_after(Block* pos, Block* b) {
        b->prev = pos;
        b->next = pos ? pos->next : g_head;
        if (b->next) b->next->prev = b; else g_tail = b;
        if (pos) pos->next = b; else g_head = b;
    }

    void unlink(Block* b) {
        if (b->prev) b->prev->next = b->next; else g_head = b->next;
        if (b->next) b->next->prev = b->prev; else g_tail = b->prev;
    }

    // Absorb b->next into b.
    void merge_with_next(Block* b) {
        Block* n = b->next;
        b->size += sizeof(Block) + n->size;
        unlink(n);
        n->magic = 0;
    }

    Block* grow(size_t need) {
        size_t bytes = align_up(need + sizeof(Block), kPageSize);
        if (bytes < kMinArena)
            bytes = kMinArena;
        uint64_t phys = pmm_alloc_pages(bytes / kPageSize);
        if (phys == 0)
            return nullptr;
        g_arena_bytes += bytes;

        Block* b = (Block*)phys_to_virt(phys);
        b->magic = kMagic;
        b->free = 1;
        b->size = bytes - sizeof(Block);
        insert_after(g_tail, b);

        // A new arena might sit right after the previous one.
        if (b->prev && b->prev->free && adjacent(b->prev, b)) {
            b = b->prev;
            merge_with_next(b);
        }
        return b;
    }

    void check(Block* b) {
        KERNEL_PANIC_ON(b->magic != kMagic, "heap corruption or bad pointer");
    }
}

namespace kernel::mm {
    void heap_init() {
        KERNEL_PANIC_ON(grow(kMinArena) == nullptr, "heap: no memory for the first arena");
    }

    void* kmalloc(size_t size) {
        if (size == 0)
            size = 1;
        size = align_up(size, kAlign);

        Block* b = g_head;
        while (b && !(b->free && b->size >= size))
            b = b->next;
        if (!b && !(b = grow(size)))
            return nullptr;

        // Split off the tail if it's big enough to be useful.
        if (b->size >= size + sizeof(Block) + kMinSplit) {
            Block* rest = (Block*)(payload(b) + size);
            rest->magic = kMagic;
            rest->free = 1;
            rest->size = b->size - size - sizeof(Block);
            insert_after(b, rest);
            b->size = size;
        }
        b->free = 0;
        return payload(b);
    }

    void* kcalloc(size_t count, size_t size) {
        if (size && count > SIZE_MAX / size)
            return nullptr;
        void* p = kmalloc(count * size);
        if (p)
            memset(p, 0, count * size);
        return p;
    }

    void* krealloc(void* ptr, size_t size) {
        if (!ptr)
            return kmalloc(size);
        if (size == 0) {
            kfree(ptr);
            return nullptr;
        }
        Block* b = header(ptr);
        check(b);
        if (b->size >= size)
            return ptr;
        void* n = kmalloc(size);
        if (n) {
            memcpy(n, ptr, b->size);
            kfree(ptr);
        }
        return n;
    }

    void kfree(void* ptr) {
        if (!ptr)
            return;
        Block* b = header(ptr);
        check(b);
        KERNEL_PANIC_ON(b->free, "heap: double free");
        b->free = 1;

        if (b->next && b->next->free && adjacent(b, b->next))
            merge_with_next(b);
        if (b->prev && b->prev->free && adjacent(b->prev, b))
            merge_with_next(b->prev);
    }

    HeapStats heap_stats() {
        HeapStats s = { g_arena_bytes, 0, 0, 0 };
        for (Block* b = g_head; b; b = b->next) {
            s.blocks++;
            if (b->free) s.free_bytes += b->size; else s.used_bytes += b->size;
        }
        return s;
    }
}
