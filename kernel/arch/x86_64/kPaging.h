#pragma once
#include <stdint.h>

// The x86_64 page table entry format. Every level (PML4, PDPT, PD, PT) uses
// 512 of these 8-byte entries per 4 KiB table. See docs/LEARNING.md, "Paging".
namespace kernel::arch {
    constexpr uint64_t kPtePresent      = 1ull << 0;    // entry is valid
    constexpr uint64_t kPteWritable     = 1ull << 1;    // writes allowed
    constexpr uint64_t kPteUser         = 1ull << 2;    // ring 3 may access
    constexpr uint64_t kPteWriteThrough = 1ull << 3;    // caching: write-through
    constexpr uint64_t kPteCacheDisable = 1ull << 4;    // caching: off (device memory)
    constexpr uint64_t kPteAccessed     = 1ull << 5;    // set by the CPU on access
    constexpr uint64_t kPteDirty        = 1ull << 6;    // set by the CPU on write (last level only)
    constexpr uint64_t kPteHuge         = 1ull << 7;    // in a PD: 2 MiB page, in a PDPT: 1 GiB page
    constexpr uint64_t kPteGlobal       = 1ull << 8;    // keep in TLB across CR3 switches (needs CR4.PGE)
    constexpr uint64_t kPteBorrowed     = 1ull << 9;    // ours (the CPU ignores bit 9): see mm::kMapBorrowed
    constexpr uint64_t kPteNoExecute    = 1ull << 63;   // no instruction fetch (needs EFER.NXE)

    // Bits 12..51 hold the physical address of the next table or of the page.
    constexpr uint64_t kPteAddressMask  = 0x000FFFFFFFFFF000ull;

    constexpr uint64_t kPageSize4K = 4096;
    constexpr uint64_t kPageSize2M = 2 * 1024 * 1024;

    // A virtual address is split into four 9-bit table indices + a 12-bit offset:
    //   47..39 PML4 | 38..30 PDPT | 29..21 PD | 20..12 PT | 11..0 offset
    // level 4 = PML4 ... level 1 = PT
    constexpr unsigned table_index(uint64_t virt, int level) {
        return (virt >> (12 + 9 * (level - 1))) & 0x1FF;
    }
}
