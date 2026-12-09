#pragma once
#include <stdint.h>
#include <stddef.h>
#include "boot/BootInfo.h"

// Physical memory manager: hands out 4 KiB page frames.
// Returns PHYSICAL addresses; use mm::phys_to_virt() to touch the memory.
namespace kernel::mm {
    void pmm_init(const BootInfo& boot);

    uint64_t pmm_alloc_page();                 // 0 on out-of-memory
    uint64_t pmm_alloc_pages(size_t count);    // physically contiguous, 0 on failure
    void     pmm_free_page(uint64_t phys);
    void     pmm_free_pages(uint64_t phys, size_t count);

    size_t pmm_total_pages();
    size_t pmm_free_page_count();
}
