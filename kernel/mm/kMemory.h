#pragma once
#include <stdint.h>
#include <stddef.h>

namespace kernel::mm {
    constexpr uint64_t kPageSize = 4096;

    // Set once by pmm_init. All physical memory is reachable at phys + offset
    // (Limine's higher-half direct map).
    extern uint64_t g_hhdm_offset;

    inline void* phys_to_virt(uint64_t phys) { return (void*)(phys + g_hhdm_offset); }
    inline uint64_t virt_to_phys(const void* hhdm_virt) { return (uint64_t)hhdm_virt - g_hhdm_offset; }

    constexpr uint64_t align_up(uint64_t v, uint64_t a)   { return (v + a - 1) & ~(a - 1); }
    constexpr uint64_t align_down(uint64_t v, uint64_t a) { return v & ~(a - 1); }
}
