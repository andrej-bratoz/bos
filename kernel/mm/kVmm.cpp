#include "mm/kVmm.h"
#include "mm/kPmm.h"
#include "mm/kMemory.h"
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kPaging.h"
#include "core/kPanic.h"
#include "lib/kStdIO.h"
#include "base/cstring.h"

// Section boundaries from linker.ld
extern "C" char __text_start[], __text_end[];
extern "C" char __rodata_start[], __rodata_end[];
extern "C" char __data_start[], __kernel_end[];

namespace {
    using namespace kernel;
    using namespace kernel::arch;
    using namespace kernel::mm;

    uint64_t g_root = 0;            // physical address of the current PML4 (what CR3 holds)
    uint64_t g_kernel_root = 0;     // the one made by vmm_init
    bool     g_kernel_half_shared = false;
    uint64_t g_nx = 0;              // kPteNoExecute if the CPU supports it, else 0
    bool     g_active = false;      // our tables are loaded in CR3
    size_t   g_table_pages = 0;     // page table pages allocated (statistics)

    // Kernel stacks: slot n is [kStackRegion + n * kStackSlot, + kStackSlot), its stack
    // at the top and nothing mapped below. All of this is one PML4 entry, made by
    // vmm_init, so every address space shares whatever is mapped here later.
    constexpr uint64_t kStackRegion = 0xFFFFFE0000000000ull;   // PML4 entry 508
    constexpr uint64_t kStackSlot   = 16 * kPageSize4K;
    constexpr size_t   kStackSlots  = 4096;
    uint64_t g_stack_slots_used[kStackSlots / 64];               // 1 bit per slot

    // Page tables are reached through the HHDM like any other physical memory.
    uint64_t* table_at(uint64_t phys) { return (uint64_t*)phys_to_virt(phys); }

    uint64_t alloc_table() {
        uint64_t phys = pmm_alloc_page();
        KERNEL_PANIC_ON(phys == 0, "vmm: out of memory for page tables");
        memset(table_at(phys), 0, kPageSize4K);   // all 512 entries "not present"
        g_table_pages++;
        return phys;
    }

    uint64_t pte_flags(uint32_t flags) {
        uint64_t pte = kPtePresent;
        if (flags & kMapWrite)    pte |= kPteWritable;
        if (flags & kMapUser)     pte |= kPteUser;
        if (flags & kMapUncached) pte |= kPteCacheDisable | kPteWriteThrough;
        if (flags & kMapBorrowed) pte |= kPteBorrowed;
        if (!(flags & kMapExec))  pte |= g_nx;
        return pte;
    }

    // Walk from the PML4 down to `level` (2 = PD entry for a 2 MiB page,
    // 1 = PT entry for a 4 KiB page) and return a pointer to that entry.
    // Missing tables on the way are created if `create` is set.
    // Returns nullptr if a table is missing (and !create) or if the walk
    // runs into a huge page above `level`.
    uint64_t* walk(uint64_t virt, int level, bool create, bool user) {
        uint64_t* table = table_at(g_root);
        for (int l = 4; l > level; l--) {
            uint64_t& entry = table[table_index(virt, l)];
            if (!(entry & kPtePresent)) {
                if (!create)
                    return nullptr;
                KERNEL_PANIC_ON(l == 4 && table_index(virt, 4) >= 256 && g_kernel_half_shared,
                                "vmm: other address spaces would miss this kernel mapping");
                // Intermediate entries are permissive; the last level decides.
                // (The CPU ANDs Writable/User over all levels, so they must be set here.)
                entry = alloc_table() | kPtePresent | kPteWritable;
            }
            if (entry & kPteHuge)
                return nullptr;
            if (user)
                entry |= kPteUser;
            table = table_at(entry & kPteAddressMask);
        }
        return &table[table_index(virt, level)];
    }

    // Free a table in the lower half and everything below it, but no borrowed frames.
    void free_table(uint64_t table_phys, int level) {
        uint64_t* table = table_at(table_phys);
        for (int i = 0; i < 512; i++) {
            if (!(table[i] & kPtePresent) || (table[i] & kPteBorrowed))
                continue;
            uint64_t phys = table[i] & kPteAddressMask;
            if (level == 1) {
                pmm_free_page(phys);
            } else {
                // Programs' own memory comes in 4 KiB frames; 2 MiB pages are borrowed.
                KERNEL_PANIC_ON(table[i] & kPteHuge, "vmm: huge page of user memory isn't borrowed");
                free_table(phys, level - 1);
            }
        }
        pmm_free_page(table_phys);
        g_table_pages--;
    }

    void flush(uint64_t virt) {
        if (g_active)
            invlpg(virt);
    }
}

namespace kernel::mm {
    bool vmm_translate(uint64_t virt, uint64_t* phys_out) {
        uint64_t* table = table_at(g_root);
        for (int level = 4; level >= 1; level--) {
            uint64_t entry = table[table_index(virt, level)];
            if (!(entry & kPtePresent))
                return false;
            if (level == 1 || (entry & kPteHuge)) {
                uint64_t page_size = 1ull << (12 + 9 * (level - 1));   // 4 KiB, 2 MiB or 1 GiB
                uint64_t base = entry & kPteAddressMask & ~(page_size - 1);
                *phys_out = base + (virt & (page_size - 1));
                return true;
            }
            table = table_at(entry & kPteAddressMask);
        }
        return false;
    }

    bool vmm_map(uint64_t virt, uint64_t phys, uint64_t size, uint32_t flags) {
        KERNEL_PANIC_ON((virt | phys) % kPageSize4K != 0, "vmm_map: unaligned address");
        uint64_t pte = pte_flags(flags);
        bool user = flags & kMapUser;
        uint64_t end = virt + align_up(size, kPageSize4K);

        while (virt < end) {
            // Prefer one 2 MiB page over 512 small ones when everything lines up.
            bool huge = virt % kPageSize2M == 0 && phys % kPageSize2M == 0 && end - virt >= kPageSize2M;
            uint64_t* entry = nullptr;
            if (huge) {
                entry = walk(virt, 2, true, user);
                if (entry && (*entry & kPtePresent) && !(*entry & kPteHuge))
                    huge = false;       // a page table is already there: fill it with small pages
            }
            if (!huge)
                entry = walk(virt, 1, true, user);

            if (!entry) {
                // Ran into an existing huge page. Fine if it already maps the same frame.
                uint64_t existing;
                if (!vmm_translate(virt, &existing) || existing != phys)
                    return false;
            } else if (*entry & kPtePresent) {
                // Already mapped (overlapping ranges). Only OK if it's the same frame.
                uint64_t page_size = huge ? kPageSize2M : kPageSize4K;
                if ((*entry & kPteAddressMask & ~(page_size - 1)) != phys)
                    return false;
            } else {
                *entry = phys | pte | (huge ? kPteHuge : 0);
                flush(virt);
            }

            uint64_t step = huge ? kPageSize2M : kPageSize4K;
            virt += step;
            phys += step;
        }
        return true;
    }

    void vmm_unmap(uint64_t virt, uint64_t size) {
        uint64_t end = virt + align_up(size, kPageSize4K);
        while (virt < end) {
            uint64_t* pd_entry = walk(virt, 2, false, false);
            if (pd_entry && (*pd_entry & kPtePresent) && (*pd_entry & kPteHuge)) {
                KERNEL_PANIC_ON(virt % kPageSize2M != 0 || end - virt < kPageSize2M,
                                "vmm_unmap: would split a 2 MiB page");
                *pd_entry = 0;
                flush(virt);
                virt += kPageSize2M;
                continue;
            }
            if (uint64_t* entry = walk(virt, 1, false, false)) {
                *entry = 0;
                flush(virt);
            }
            virt += kPageSize4K;
        }
    }

    uint64_t vmm_kernel_space()  { return g_kernel_root; }
    uint64_t vmm_current_space() { return g_root; }

    uint64_t vmm_create_space() {
        uint64_t space = alloc_table();
        // Share the kernel's half by pointing at the same second-level tables.
        memcpy(table_at(space) + 256, table_at(g_kernel_root) + 256, 256 * sizeof(uint64_t));
        g_kernel_half_shared = true;
        return space;
    }

    void vmm_switch(uint64_t space) {
        if (space == g_root)
            return;
        g_root = space;
        write_cr3(space);       // also forgets all cached translations
    }

    void vmm_destroy_space(uint64_t space) {
        KERNEL_PANIC_ON(space == g_root || space == g_kernel_root, "destroying an address space in use");
        uint64_t* root = table_at(space);
        for (int i = 0; i < 256; i++)
            if (root[i] & kPtePresent)
                free_table(root[i] & kPteAddressMask, 3);
        pmm_free_page(space);
        g_table_pages--;
    }

    uint64_t vmm_alloc_kernel_stack(size_t pages) {
        KERNEL_PANIC_ON(pages == 0 || pages > kMaxStackPages, "vmm: kernel stack of %lu pages", pages);
        size_t slot = 0;
        while (slot < kStackSlots && (g_stack_slots_used[slot / 64] & 1ull << slot % 64))
            slot++;
        if (slot == kStackSlots)
            return 0;
        uint64_t bottom = kStackRegion + (slot + 1) * kStackSlot - pages * kPageSize4K;
        for (size_t i = 0; i < pages; i++) {
            uint64_t frame = pmm_alloc_page();
            if (!frame || !vmm_map(bottom + i * kPageSize4K, frame, kPageSize4K, kMapWrite)) {
                if (frame)
                    pmm_free_page(frame);
                vmm_free_kernel_stack(bottom, i);
                return 0;
            }
        }
        g_stack_slots_used[slot / 64] |= 1ull << slot % 64;
        return bottom;
    }

    void vmm_free_kernel_stack(uint64_t bottom, size_t pages) {
        for (size_t i = 0; i < pages; i++) {
            uint64_t phys;
            if (vmm_translate(bottom + i * kPageSize4K, &phys))
                pmm_free_page(phys);
        }
        vmm_unmap(bottom, pages * kPageSize4K);
        if (pages) {
            size_t slot = (bottom - kStackRegion) / kStackSlot;
            g_stack_slots_used[slot / 64] &= ~(1ull << slot % 64);
        }
    }

    bool vmm_is_stack_guard(uint64_t address) {
        if (address < kStackRegion || address >= kStackRegion + kStackSlots * kStackSlot)
            return false;
        return (address - kStackRegion) % kStackSlot < kStackSlot - kMaxStackPages * kPageSize4K;
    }

    void* vmm_map_mmio(uint64_t phys, uint64_t size) {
        uint64_t base = align_down(phys, kPageSize4K);
        uint64_t length = align_up(phys + size, kPageSize4K) - base;
        KERNEL_PANIC_ON(!vmm_map(base + g_hhdm_offset, base, length, kMapWrite | kMapUncached),
                        "vmm_map_mmio: range already mapped differently");
        return phys_to_virt(phys);
    }

    void vmm_debug_walk(uint64_t virt) {
        debug::SerialPrinter p;
        static const char* const kNames[5] = { "", "PT  ", "PD  ", "PDPT", "PML4" };

        p.print("walk %016lx: indices PML4 %u, PDPT %u, PD %u, PT %u, offset 0x%lx\n", virt,
                table_index(virt, 4), table_index(virt, 3), table_index(virt, 2),
                table_index(virt, 1), virt & 0xFFF);
        p.print("  CR3 -> PML4 table at phys %lx\n", g_root);

        uint64_t table_phys = g_root;
        for (int level = 4; level >= 1; level--) {
            unsigned index = table_index(virt, level);
            uint64_t entry = table_at(table_phys)[index];
            p.print("  %s[%3u] = %016lx ", kNames[level], index, entry);

            if (!(entry & kPtePresent)) {
                p.print("empty -> NOT MAPPED (the CPU would page fault here)\n");
                return;
            }
            p.print("%s%s%s%s%s",
                    (entry & kPteWritable)     ? "W " : "",
                    (entry & kPteUser)         ? "U " : "",
                    (entry & kPteNoExecute)    ? "NX " : "",
                    (entry & kPteCacheDisable) ? "UC " : "",
                    (entry & kPteHuge)         ? "HUGE " : "");

            uint64_t next = entry & kPteAddressMask;
            if (level == 1 || (entry & kPteHuge)) {
                uint64_t page_size = 1ull << (12 + 9 * (level - 1));
                uint64_t page = next & ~(page_size - 1);
                p.print("-> %s page at phys %lx\n", page_size == kPageSize4K ? "4 KiB" :
                        page_size == kPageSize2M ? "2 MiB" : "1 GiB", page);
                p.print("  => virt %lx is phys %lx\n", virt, page + (virt & (page_size - 1)));
                return;
            }
            p.print("-> %s table at phys %lx\n", kNames[level - 1], next);
            table_phys = next;
        }
    }

    void vmm_init(const BootInfo& boot) {
        debug::SerialPrinter p;

        // We only implement 4-level paging (Limine's default).
        KERNEL_PANIC_ON(read_cr4() & kCr4La57, "5-level paging is not supported");

        // 1. CPU features: No-Execute bit and write protection for ring 0.
        if (cpuid(0x80000000).eax >= 0x80000001 && (cpuid(0x80000001).edx & (1u << 20))) {
            wrmsr(kMsrEfer, rdmsr(kMsrEfer) | kEferNxe);
            g_nx = kPteNoExecute;
        }
        write_cr0(read_cr0() | kCr0WriteProtect);

        // 2. An empty top-level table.
        g_root = g_kernel_root = alloc_table();

        // 3. The kernel image, each part with its own permissions.
        auto map_kernel = [&](const char* start, const char* end, uint32_t flags, const char* what) {
            uint64_t v = align_down((uint64_t)start, kPageSize4K);
            uint64_t e = align_up((uint64_t)end, kPageSize4K);
            uint64_t phys = v - boot.kernel_virt_base + boot.kernel_phys_base;
            KERNEL_PANIC_ON(!vmm_map(v, phys, e - v, flags), "vmm: cannot map kernel %s", what);
        };
        map_kernel(__text_start,   __text_end,   kMapExec,  ".text");
        map_kernel(__rodata_start, __rodata_end, kMapRead,  ".rodata");
        map_kernel(__data_start,   __kernel_end, kMapWrite, ".data/.bss");

        // 4. The HHDM: every RAM-like region at phys + hhdm_offset.
        //    This includes our current stack (bootloader reclaimable), the heap
        //    and PMM bitmap (usable), the framebuffer and the ACPI tables.
        for (size_t i = 0; i < boot.region_count; i++) {
            const MemRegion& r = boot.regions[i];
            switch (r.type) {
            case MemType::Usable:
            case MemType::BootloaderReclaimable:
            case MemType::KernelAndModules:
            case MemType::AcpiReclaimable:
            case MemType::AcpiNvs:
            case MemType::Framebuffer: {
                uint64_t base = align_down(r.base, kPageSize4K);
                uint64_t end  = align_up(r.base + r.length, kPageSize4K);
                KERNEL_PANIC_ON(!vmm_map(base + boot.hhdm_offset, base, end - base, kMapWrite),
                                "vmm: cannot map HHDM region %lx", r.base);
                break;
            }
            default:
                break;   // reserved / bad memory: leave unmapped
            }
        }

        // 5. The region for kernel stacks, before any other address space copies
        //    the kernel half.
        KERNEL_PANIC_ON(table_at(g_root)[table_index(kStackRegion, 4)] & kPtePresent,
                        "vmm: the kernel stack region overlaps the HHDM");
        walk(kStackRegion, 3, true, false);

        // 6. Switch. The kernel and HHDM sit at the same virtual addresses as in
        //    Limine's tables, so execution simply continues on the next instruction.
        uint64_t old_root = read_cr3() & kPteAddressMask;
        write_cr3(g_root);
        g_active = true;

        p.print("VMM: own page tables active (CR3 %lx -> %lx), %lu KiB of tables, NX %s\n",
                old_root, g_root, g_table_pages * 4, g_nx ? "on" : "off");
    }
}
