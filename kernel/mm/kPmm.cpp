#include "mm/kPmm.h"
#include "mm/kMemory.h"
#include "core/kPanic.h"
#include "lib/kStdIO.h"
#include "base/cstring.h"

namespace kernel::mm {
    uint64_t g_hhdm_offset = 0;
}

namespace {
    using namespace kernel::mm;

    uint64_t* g_bitmap = nullptr;   // 1 bit per page frame, 1 = used
    size_t    g_page_count = 0;     // frames covered by the bitmap
    size_t    g_total = 0;          // usable frames
    size_t    g_free = 0;
    size_t    g_hint = 0;           // where to start searching

    inline bool test(size_t i)  { return g_bitmap[i / 64] & (1ull << (i % 64)); }
    inline void set(size_t i)   { g_bitmap[i / 64] |=  (1ull << (i % 64)); }
    inline void clear(size_t i) { g_bitmap[i / 64] &= ~(1ull << (i % 64)); }

    const char* type_name(kernel::MemType t) {
        using kernel::MemType;
        switch (t) {
        case MemType::Usable:                return "usable";
        case MemType::Reserved:              return "reserved";
        case MemType::AcpiReclaimable:       return "ACPI reclaimable";
        case MemType::AcpiNvs:               return "ACPI NVS";
        case MemType::Bad:                   return "bad";
        case MemType::BootloaderReclaimable: return "bootloader reclaimable";
        case MemType::KernelAndModules:      return "kernel/modules";
        case MemType::Framebuffer:           return "framebuffer";
        }
        return "?";
    }
}

namespace kernel::mm {
    void pmm_init(const BootInfo& boot) {
        kernel::debug::SerialPrinter p;
        g_hhdm_offset = boot.hhdm_offset;

        // 1. How many frames do we need to track?
        uint64_t highest = 0;
        p.print("Memory map:\n");
        for (size_t i = 0; i < boot.region_count; i++) {
            const MemRegion& r = boot.regions[i];
            p.print("  %016lx - %016lx  %s\n", r.base, r.base + r.length, type_name(r.type));
            if (r.type == MemType::Usable && r.base + r.length > highest)
                highest = r.base + r.length;
        }
        g_page_count = highest / kPageSize;
        size_t bitmap_bytes = align_up((g_page_count + 63) / 64 * 8, kPageSize);

        // 2. Put the bitmap into the first usable region big enough to hold it.
        uint64_t bitmap_phys = 0;
        for (size_t i = 0; i < boot.region_count; i++) {
            const MemRegion& r = boot.regions[i];
            // Not the region at 0, which exists under UEFI: 0 means "none" here.
            if (r.type == MemType::Usable && r.base != 0 && r.length >= bitmap_bytes) {
                bitmap_phys = r.base;
                break;
            }
        }
        KERNEL_PANIC_ON(bitmap_phys == 0, "no room for the page frame bitmap");
        g_bitmap = (uint64_t*)phys_to_virt(bitmap_phys);

        // 3. Everything is used, except whole pages inside usable regions.
        memset(g_bitmap, 0xFF, bitmap_bytes);
        for (size_t i = 0; i < boot.region_count; i++) {
            const MemRegion& r = boot.regions[i];
            if (r.type != MemType::Usable)
                continue;
            uint64_t first = align_up(r.base, kPageSize) / kPageSize;
            uint64_t last  = align_down(r.base + r.length, kPageSize) / kPageSize;
            for (uint64_t f = first; f < last; f++) {
                clear(f);
                g_total++;
                g_free++;
            }
        }

        // 4. Reserve the bitmap itself and frame 0 (keeps 0 usable as "no page").
        for (uint64_t f = bitmap_phys / kPageSize; f < (bitmap_phys + bitmap_bytes) / kPageSize; f++) {
            set(f);
            g_free--;
        }
        if (!test(0)) {
            set(0);
            g_free--;
        }

        p.print("PMM: %lu MiB usable, %lu KiB bitmap at phys %lx\n",
                g_total * kPageSize / (1024 * 1024), bitmap_bytes / 1024, bitmap_phys);
    }

    uint64_t pmm_alloc_page() {
        size_t words = (g_page_count + 63) / 64;
        for (size_t n = 0; n < words; n++) {
            size_t w = (g_hint / 64 + n) % words;
            if (g_bitmap[w] == ~0ull)
                continue;
            int bit = __builtin_ctzll(~g_bitmap[w]);
            size_t frame = w * 64 + bit;
            if (frame >= g_page_count)
                continue;
            set(frame);
            g_free--;
            g_hint = frame + 1;
            return frame * kPageSize;
        }
        return 0;
    }

    uint64_t pmm_alloc_pages(size_t count) {
        if (count == 0)
            return 0;
        if (count == 1)
            return pmm_alloc_page();
        size_t run = 0;
        for (size_t f = 0; f < g_page_count; f++) {
            if (test(f)) {
                run = 0;
                // skip fully used words quickly
                if (f % 64 == 0 && g_bitmap[f / 64] == ~0ull)
                    f += 63;
                continue;
            }
            if (++run == count) {
                size_t start = f + 1 - count;
                for (size_t i = start; i <= f; i++)
                    set(i);
                g_free -= count;
                return start * kPageSize;
            }
        }
        return 0;
    }

    void pmm_free_pages(uint64_t phys, size_t count) {
        KERNEL_PANIC_ON(phys % kPageSize != 0, "pmm_free: unaligned address");
        size_t first = phys / kPageSize;
        KERNEL_PANIC_ON(first + count > g_page_count, "pmm_free: address out of range");
        for (size_t f = first; f < first + count; f++) {
            KERNEL_PANIC_ON(!test(f), "pmm_free: double free");
            clear(f);
        }
        g_free += count;
        if (first < g_hint)
            g_hint = first;
    }

    void pmm_free_page(uint64_t phys) { pmm_free_pages(phys, 1); }

    size_t pmm_total_pages()     { return g_total; }
    size_t pmm_free_page_count() { return g_free; }
}
