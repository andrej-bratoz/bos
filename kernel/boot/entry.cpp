// Limine boot protocol glue: requests + the ELF entry point (see linker.ld ENTRY).
// Translates Limine's responses into a kernel::BootInfo and calls kernel_main.
#include <stdint.h>
#include <stddef.h>
#include "boot/limine.h"
#include "boot/BootInfo.h"

__attribute__((used, section(".limine_requests")))
volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests")))
volatile limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
volatile limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
volatile limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
volatile limine_executable_address_request kernel_address_request = {
    .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
volatile limine_executable_cmdline_request cmdline_request = {
    .id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID,
    .revision = 0,
    .response = NULL
};

__attribute__((used, section(".limine_requests")))
volatile limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST_ID,
    .revision = 0,
    .response = NULL,
    .internal_module_count = 0,
    .internal_modules = NULL
};

__attribute__((used, section(".limine_requests_start")))
volatile uint64_t limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

[[noreturn]] void hcf() {
    for (;;) __asm__ volatile ("cli; hlt");
}

kernel::MemType translate(uint64_t limine_type) {
    using kernel::MemType;
    switch (limine_type) {
    case LIMINE_MEMMAP_USABLE:                 return MemType::Usable;
    case LIMINE_MEMMAP_ACPI_RECLAIMABLE:       return MemType::AcpiReclaimable;
    case LIMINE_MEMMAP_ACPI_NVS:               return MemType::AcpiNvs;
    case LIMINE_MEMMAP_BAD_MEMORY:             return MemType::Bad;
    case LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE: return MemType::BootloaderReclaimable;
    case LIMINE_MEMMAP_EXECUTABLE_AND_MODULES: return MemType::KernelAndModules;
    case LIMINE_MEMMAP_FRAMEBUFFER:            return MemType::Framebuffer;
    default:                                   return MemType::Reserved;
    }
}

// Global constructors (C++ objects with non-trivial ctors at namespace scope).
extern "C" void (*__init_array_start[])();
extern "C" void (*__init_array_end[])();

kernel::BootInfo g_boot;   // in .bss, outlives bootloader-reclaimable memory

extern "C" [[noreturn]] void kernel_main_bootstrap() {
    if (!LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision))
        hcf();
    if (framebuffer_request.response == NULL ||
        framebuffer_request.response->framebuffer_count < 1)
        hcf();
    if (memmap_request.response == NULL || hhdm_request.response == NULL ||
        kernel_address_request.response == NULL)
        hcf();

    for (auto ctor = __init_array_start; ctor != __init_array_end; ++ctor)
        (*ctor)();

    limine_framebuffer* fb = framebuffer_request.response->framebuffers[0];
    g_boot.fb_address = fb->address;
    g_boot.fb_width   = fb->width;
    g_boot.fb_height  = fb->height;
    g_boot.fb_pitch   = fb->pitch;
    g_boot.fb_bpp     = fb->bpp;
    g_boot.fb_red_size    = fb->red_mask_size;
    g_boot.fb_red_shift   = fb->red_mask_shift;
    g_boot.fb_green_size  = fb->green_mask_size;
    g_boot.fb_green_shift = fb->green_mask_shift;
    g_boot.fb_blue_size   = fb->blue_mask_size;
    g_boot.fb_blue_shift  = fb->blue_mask_shift;

    g_boot.kernel_phys_base = kernel_address_request.response->physical_base;
    g_boot.kernel_virt_base = kernel_address_request.response->virtual_base;

    g_boot.hhdm_offset = hhdm_request.response->offset;

    // Optional: the only module in limine.conf is the disk image.
    if (module_request.response != NULL && module_request.response->module_count > 0) {
        limine_file* disk = module_request.response->modules[0];
        g_boot.disk_image = disk->address;
        g_boot.disk_size  = disk->size;
    }

    // Optional: `cmdline:` in limine.conf. Copied, since Limine's memory is reused later.
    if (cmdline_request.response != NULL && cmdline_request.response->cmdline != NULL) {
        const char* from = cmdline_request.response->cmdline;
        size_t i = 0;
        for (; from[i] && i + 1 < sizeof(g_boot.cmdline); i++)
            g_boot.cmdline[i] = from[i];
        g_boot.cmdline[i] = '\0';
    }

    limine_memmap_response* mm = memmap_request.response;
    size_t n = 0;
    for (uint64_t i = 0; i < mm->entry_count && n < kernel::BootInfo::kMaxRegions; i++) {
        limine_memmap_entry* e = mm->entries[i];
        g_boot.regions[n++] = { e->base, e->length, translate(e->type) };
    }
    g_boot.region_count = n;

    kernel_main(g_boot);
    hcf();
}
