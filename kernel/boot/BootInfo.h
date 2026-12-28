#pragma once
#include <stdint.h>
#include <stddef.h>

// Everything the kernel needs from the bootloader, in our own types.
// Only boot/entry.cpp knows about Limine.
namespace kernel {
    enum class MemType : uint32_t {
        Usable,
        Reserved,
        AcpiReclaimable,
        AcpiNvs,
        Bad,
        BootloaderReclaimable,  // usable once we stop relying on Limine's data (stack, page tables)
        KernelAndModules,
        Framebuffer,
    };

    struct MemRegion {
        uint64_t base;      // physical
        uint64_t length;
        MemType  type;
    };

    struct BootInfo {
        // framebuffer
        void*    fb_address;
        uint64_t fb_width;
        uint64_t fb_height;
        uint64_t fb_pitch;          // bytes per row
        uint16_t fb_bpp;
        uint8_t  fb_red_size,   fb_red_shift;
        uint8_t  fb_green_size, fb_green_shift;
        uint8_t  fb_blue_size,  fb_blue_shift;

        // where Limine loaded the kernel image
        uint64_t kernel_phys_base;
        uint64_t kernel_virt_base;  // = 0xffffffff80000000 (see linker.ld)

        // the disk image (Limine module), null if there is none
        void*       disk_image;
        uint64_t    disk_size;

        // `cmdline:` from limine.conf, "" if there is none: words like keyb=si
        char        cmdline[256];

        // physical memory
        uint64_t  hhdm_offset;      // virt = phys + hhdm_offset
        static constexpr size_t kMaxRegions = 128;
        MemRegion regions[kMaxRegions];
        size_t    region_count;
    };
}

void kernel_main(const kernel::BootInfo& boot);
