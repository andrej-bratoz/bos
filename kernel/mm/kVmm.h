#pragma once
#include <stdint.h>
#include <stddef.h>
#include "boot/BootInfo.h"

// Virtual memory manager: owns the kernel's page tables.
// See docs/LEARNING.md, "Paging".
namespace kernel::mm {
    // What a mapping allows. Independent of the CPU's page table format.
    // Mapped pages are always readable.
    enum MapFlags : uint32_t {
        kMapRead     = 0,
        kMapWrite    = 1u << 0,
        kMapExec     = 1u << 1,
        kMapUser     = 1u << 2,   // ring 3 may access it
        kMapUncached = 1u << 3,   // device registers (MMIO): every access goes to the device
    };

    // Build our own page tables (kernel image + HHDM) and switch to them.
    void vmm_init(const BootInfo& boot);

    // Map [virt, virt+size) to [phys, phys+size). Addresses must be 4 KiB aligned.
    // Uses 2 MiB pages where alignment allows. Returns false if part of the
    // range is already mapped to a different physical address.
    bool vmm_map(uint64_t virt, uint64_t phys, uint64_t size, uint32_t flags);

    // Remove mappings. Page table pages themselves are not freed (yet).
    void vmm_unmap(uint64_t virt, uint64_t size);

    // Look up which physical address `virt` maps to. False if not mapped.
    bool vmm_translate(uint64_t virt, uint64_t* phys_out);

    // May ring 3 read (or write) all of [virt, virt+size)? The kernel must ask
    // before touching any pointer that came from a program.
    bool vmm_user_accessible(uint64_t virt, uint64_t size, bool write);

    // ---- address spaces ----
    // Each has its own lower half; the upper half (the kernel) is the same in all.
    // Everything above that takes a virtual address means the current space.
    uint64_t vmm_kernel_space();                // its lower half is not for programs
    uint64_t vmm_current_space();
    uint64_t vmm_create_space();                // empty lower half
    void     vmm_switch(uint64_t space);
    // Frees the page tables AND every frame mapped in the lower half.
    void     vmm_destroy_space(uint64_t space); // must not be the current one

    // Make device registers at `phys` accessible (uncached) and return a pointer
    // to them. They appear at the same place as RAM does: phys + HHDM offset.
    void* vmm_map_mmio(uint64_t phys, uint64_t size);

    // Debug: do the same 4-level walk the CPU does for `virt`, printing every
    // step on serial (table, slot index, slot contents). Changes nothing.
    void vmm_debug_walk(uint64_t virt);
}
