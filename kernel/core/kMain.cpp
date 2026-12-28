#include <stddef.h>
#include <stdint.h>
#include "boot/BootInfo.h"
#include "arch/x86_64/kGdt.h"
#include "arch/x86_64/kIdt.h"
#include "arch/x86_64/kPic.h"
#include "arch/x86_64/kIrq.h"
#include "arch/x86_64/kApic.h"
#include "arch/x86_64/kUser.h"
#include "fs/kVfs.h"
#include "fs/kPartition.h"
#include "fs/kRamDisk.h"
#include "drivers/disk/kAhci.h"
#include "proc/kProcess.h"
#include "syscall/kSyscall.h"
#include "mm/kPmm.h"
#include "mm/kVmm.h"
#include "mm/kHeap.h"
#include "mm/kMemory.h"
#include "lib/kStdIO.h"
#include "drivers/serial/kSerial.h"
#include "drivers/video/kFramebuffer.h"
#include "core/kPanic.h"
#include "console/kConsole.h"
#include "console/kPrompt.h"
#include "proc/kSched.h"
#include "drivers/input/kInput.h"
#include "drivers/input/kKeyboard.h"
#include "drivers/input/kMouse.h"
#include "drivers/timer/kTimer.h"
#include "base/String.h"
#include "base/cstring.h"

kernel::Framebuffer* g_Framebuffer;

namespace {
    // The value of `name=value` among the words of the boot command line
    // (`cmdline:` in limine.conf). False if it isn't there or doesn't fit.
    bool boot_option(const char* cmdline, const char* name, char* out, size_t size) {
        size_t name_length = strlen(name);
        for (const char* word = cmdline; *word;) {
            while (*word == ' ')
                word++;
            size_t length = 0;
            while (word[length] && word[length] != ' ')
                length++;
            if (length > name_length && strncmp(word, name, name_length) == 0 && word[name_length] == '=') {
                size_t value = length - name_length - 1;
                if (value + 1 > size)
                    return false;
                memcpy(out, word + name_length + 1, value);
                out[value] = '\0';
                return true;
            }
            word += length;
        }
        return false;
    }

    using namespace kernel;

    // #BP (int3) is used as a smoke test that the IDT works: log and continue.
    void on_breakpoint(arch::InterruptFrame* f) {
        debug::SerialPrinter p;
        p.print("IDT: breakpoint at rip=%016lx, resuming\n", f->rip);
    }

    // Shows how a mapping is built, by walking the page tables for one address
    // before and after mapping it. Output goes to serial.
    // See docs/LEARNING.md, chapter 12.
    void paging_demo() {
        debug::SerialPrinter p;
        const uint64_t virt = 0x400000;    // a lower-half address, where user programs will live

        p.print("\n--- paging demo: map virtual %lx to a fresh page --------------\n", virt);
        p.print("[1] before mapping: nothing below the PML4 exists for this address\n");
        mm::vmm_debug_walk(virt);

        uint64_t frame = mm::pmm_alloc_page();
        p.print("[2] vmm_map(%lx -> phys %lx): creates PDPT, PD and PT, fills the PT slot\n", virt, frame);
        mm::vmm_map(virt, frame, 4096, mm::kMapWrite);
        mm::vmm_debug_walk(virt);

        volatile uint64_t* ptr = (volatile uint64_t*)virt;
        *ptr = 0x1234;
        p.print("    wrote 0x1234 to virt %lx, read back %lx; via the HHDM alias: %lx\n",
                virt, *ptr, *(volatile uint64_t*)mm::phys_to_virt(frame));

        p.print("[3] vmm_unmap: only the PT slot is cleared, the tables stay\n");
        mm::vmm_unmap(virt, 4096);
        mm::vmm_debug_walk(virt);
        mm::pmm_free_page(frame);

        p.print("[4] for comparison, an HHDM address: the walk stops at the PD (2 MiB page)\n");
        mm::vmm_debug_walk((uint64_t)mm::phys_to_virt(0x200000));
        p.print("--- end of paging demo -------------------------------------------\n\n");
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

    arch::pic_init();
    arch::irq_init();
    p.print("PIC: IRQs remapped to vectors %u-%u, mask %04x\n",
            arch::kPicVectorBase, arch::kPicVectorBase + 15, arch::pic_get_mask());

    // From here on hardware interrupts may arrive (none yet: all IRQs are masked).
    __asm__ volatile ("sti");
    p.print("CPU: interrupts enabled\n");

    mm::pmm_init(boot);
    mm::vmm_init(boot);

    arch::lapic_enable_pic();

    paging_demo();

    mm::heap_init();
    heap_self_test();

    KERNEL_PANIC_ON(boot.fb_address == NULL, "framebuffer is null");
    PixelFormat format = { (uint8_t)boot.fb_bpp,
                           boot.fb_red_size, boot.fb_red_shift,
                           boot.fb_green_size, boot.fb_green_shift,
                           boot.fb_blue_size, boot.fb_blue_shift };
    g_Framebuffer = new Framebuffer(boot.fb_address, boot.fb_width, boot.fb_height,
                                    boot.fb_pitch, format);
    p.print("Framebuffer: %ux%u, %u bpp, stride %u, R %u@%u G %u@%u B %u@%u\n",
            g_Framebuffer->width(), g_Framebuffer->height(), format.bpp, g_Framebuffer->stride(),
            format.red_size, format.red_shift, format.green_size, format.green_shift,
            format.blue_size, format.blue_shift);

    timer::init();
    uint64_t start = timer::ticks();
    timer::sleep_ms(50);
    p.print("Timer: %u Hz, %lu ticks during a 50 ms sleep\n", timer::kHz, timer::ticks() - start);

    bool keyboard, mouse;
    input::init(&keyboard, &mouse);
    char layout[16];
    if (boot_option(boot.cmdline, "keyb", layout, sizeof(layout)) && !input::set_layout(layout))
        p.print("Keyboard: no layout '%s' (keyb= in limine.conf)\n", layout);
    p.print("Keyboard: %s, layout %s (%s)\n", keyboard ? "PS/2, IRQ 1" : "not found",
            input::layout().name, input::layout().description);
    p.print("Mouse: %s\n", !mouse ? "not found" : input::mouse_is_absolute() ?
            "PS/2, IRQ 12, absolute positions from the hypervisor" : "PS/2, IRQ 12");

    console::init(*g_Framebuffer);
    p.print("Console: %dx%d characters\n", console::columns(), console::rows());

    arch::user_init();
    syscall::init();
    proc::init();
    p.print("Scheduler: running\n");

    bool disk = false;
    if (boot.disk_image) {
        p.print("Disk: %lu KiB image\n", boot.disk_size / 1024);
        disk = fs::mount_device(*new fs::RamDisk(boot.disk_image, boot.disk_size), "");
    } else {
        // Started from a hard disk: use the first partition a filesystem driver knows.
        ahci::init();
        for (int i = 0; i < ahci::disk_count() && !disk; i++)
            disk = fs::mount_partition(ahci::disk(i), "");
    }

    p.print("Free memory: %lu MiB\n", mm::pmm_free_page_count() * mm::kPageSize / (1024 * 1024));
    p.print("Boot complete.\n");


    kstd::string s("hello world");
    s.append("!");
    s.append(s);
    s.append("!");
    s += "kjd";

    p.print("std=%s, len=%d\n", s.c_str(), s.length());

    s = kstd::string("Hello ") + "world!";
    p.print("std=%s, len=%d\n", s.c_str(), s.length());

    console::print("BinkOS v0.1\n%lu MiB free. Type 'help' for a list of commands.\n\n",
                   mm::pmm_free_page_count() * mm::kPageSize / (1024 * 1024));
    if (!keyboard)
        console::print("No keyboard found.\n");

    if (!disk)
        console::print("No disk found.\n");

    // Never returns. It is the kernel's own thread; others run while it waits.
    sched::move_to_own_stack(console::run_prompt);
}
