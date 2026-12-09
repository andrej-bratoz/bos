#include <stddef.h>
#include <stdint.h>
#include "boot/BootInfo.h"
#include "arch/x86_64/kGdt.h"
#include "arch/x86_64/kIdt.h"
#include "mm/kPmm.h"
#include "mm/kHeap.h"
#include "mm/kMemory.h"
#include "lib/kStdIO.h"
#include "drivers/serial/kSerial.h"
#include "drivers/video/kFramebuffer.h"
#include "core/kPanic.h"
#include "lib/kString.h"

kernel::Framebuffer* g_Framebuffer;

namespace {
    using namespace kernel;

    // #BP (int3) is used as a smoke test that the IDT works: log and continue.
    void on_breakpoint(arch::InterruptFrame* f) {
        debug::SerialPrinter p;
        p.print("IDT: breakpoint at rip=%016lx, resuming\n", f->rip);
    }

    void heap_self_test() {
        debug::SerialPrinter p;
        auto before = mm::heap_stats();

        // many small allocations, freed out of order
        void* ptrs[64];
        for (int i = 0; i < 64; i++) {
            ptrs[i] = mm::kmalloc(16 + i * 24);
            KERNEL_PANIC_ON(ptrs[i] == nullptr, "heap test: kmalloc failed");
            KERNEL_PANIC_ON((uintptr_t)ptrs[i] % 16 != 0, "heap test: misaligned block");
            memset(ptrs[i], i, 16 + i * 24);
        }
        for (int i = 0; i < 64; i += 2) mm::kfree(ptrs[i]);
        for (int i = 1; i < 64; i += 2) {
            KERNEL_PANIC_ON(((uint8_t*)ptrs[i])[0] != i, "heap test: data corrupted");
            mm::kfree(ptrs[i]);
        }

        // something bigger than one arena
        void* big = mm::kmalloc(1024 * 1024);
        KERNEL_PANIC_ON(big == nullptr, "heap test: 1 MiB allocation failed");
        mm::kfree(big);

        // C++ new/delete
        int* arr = new int[100];
        for (int i = 0; i < 100; i++) arr[i] = i * i;
        KERNEL_PANIC_ON(arr[99] != 99 * 99, "heap test: new[] broken");
        delete[] arr;

        auto after = mm::heap_stats();
        KERNEL_PANIC_ON(after.used_bytes != before.used_bytes, "heap test: leak");
        p.print("Heap: self-test OK (arenas %lu KiB, %lu blocks after merging)\n",
                after.arena_bytes / 1024, after.blocks);
    }
}

void kernel_main(const kernel::BootInfo& boot) {
    using namespace kernel;

    debug::kSerialInit();
    debug::SerialPrinter p;
    p.print("%s\n", "************************************************************");
    p.print("%s\n", "BINKOS Kernel v0.1");

    arch::gdt_init();
    p.print("GDT: loaded, TSS active\n");

    arch::idt_init();
    arch::idt_set_handler(3, on_breakpoint);
    p.print("IDT: loaded\n");
    __asm__ volatile ("int3");

    mm::pmm_init(boot);
    mm::heap_init();
    heap_self_test();

    KERNEL_PANIC_ON(boot.fb_address == NULL, "framebuffer is null");
    g_Framebuffer = new Framebuffer(boot.fb_address, boot.fb_width, boot.fb_height,
                                    boot.fb_pitch, boot.fb_bpp);
    p.print("Framebuffer: %lux%lu, %u bpp\n", boot.fb_width, boot.fb_height, boot.fb_bpp);

    p.print("Free memory: %lu MiB\n", mm::pmm_free_page_count() * mm::kPageSize / (1024 * 1024));
    p.print("Boot complete, halting.\n");
}
