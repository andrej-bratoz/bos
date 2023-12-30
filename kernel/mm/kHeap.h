#pragma once
#include <stddef.h>

// Kernel heap: first-fit free list on top of the PMM, 16-byte aligned blocks.
// Not thread/interrupt safe yet: don't allocate from interrupt handlers.
namespace kernel::mm {
    void  heap_init();

    void* kmalloc(size_t size);                 // nullptr on out-of-memory
    void* kcalloc(size_t count, size_t size);   // zeroed
    void* krealloc(void* ptr, size_t size);
    void  kfree(void* ptr);                     // kfree(nullptr) is a no-op

    struct HeapStats {
        size_t arena_bytes;     // taken from the PMM
        size_t used_bytes;      // handed out (payload only)
        size_t free_bytes;      // in free blocks (payload only)
        size_t blocks;
    };
    HeapStats heap_stats();
}
