#include <stddef.h>
#include <stdint.h>
#include "boot/BootInfo.h"
#include "arch/x86_64/kGdt.h"
#include "arch/x86_64/kIdt.h"
#include "arch/x86_64/kPic.h"
#include "mm/kPmm.h"
#include "mm/kVmm.h"
#include "arch/x86_64/kCpu.h"
#include "mm/kHeap.h"
#include "mm/kMemory.h"
#include "lib/kStdIO.h"
#include "drivers/serial/kSerial.h"
#include "drivers/video/kFramebuffer.h"
#include "core/kPanic.h"
#include "gfx/kGraphics.h"
#include "lib/kString.h"

kernel::Framebuffer* g_Framebuffer;

namespace {
    using namespace kernel;

    // #BP (int3) is used as a smoke test that the IDT works: log and continue.
    void on_breakpoint(arch::InterruptFrame* f) {
        debug::SerialPrinter p;
        p.print("IDT: breakpoint at rip=%016lx, resuming\n", f->rip);
    }

    // Exercises the drawing API: a small desktop with a window and a taskbar,
    // rendered off-screen and then copied to the framebuffer in one blit.
    void draw_demo(const Framebuffer& fb) {
        using namespace gfx;
        Bitmap back(fb.width(), fb.height(), fb.format());
        KERNEL_PANIC_ON(!back.valid(), "no memory for the back buffer");
        Graphics g(back.surface());
        const int W = fb.width(), H = fb.height();

        g.clear(colors::Desktop);

        // window frame + title bar
        Rect win = { 120, 80, 560, 500 };
        g.fill_rect(win, colors::Face);
        g.draw_bevel(win, true);
        Rect title = { win.x + 3, win.y + 3, win.w - 6, 20 };
        g.fill_gradient(title, colors::TitleActive, colors::TitleActive2, true);
        g.draw_text(title.x + 6, title.y + 2, "BinkOS Graphics Test", colors::TitleText);

        // close button
        Rect close = { title.right() - 18, title.y + 2, 16, 16 };
        g.fill_rect(close, colors::Face);
        g.draw_bevel(close, true);
        g.draw_line(close.x + 4, close.y + 4, close.right() - 5, close.bottom() - 5, colors::Black);
        g.draw_line(close.right() - 5, close.y + 4, close.x + 4, close.bottom() - 5, colors::Black);

        // sunken client area, clipped so nothing leaks onto the frame
        Rect client = { win.x + 6, title.bottom() + 4, win.w - 12, win.bottom() - title.bottom() - 10 };
        g.draw_bevel(client, false);
        Rect inner = client.inset(2);
        g.fill_rect(inner, colors::Window);
        g.set_clip(inner);

        const int ox = inner.x, oy = inner.y;
        g.draw_text(ox + 10, oy + 8, "Lines, rects, circles, ellipses, triangles,\n"
                                     "gradients, bevels, blits and Latin-1 text: \xe9\xe8\xfc\xdf\xe7", colors::WindowText);

        for (int i = 0; i <= 10; i++)
            g.draw_line(ox + 10, oy + 50, ox + 10 + i * 14, oy + 190, Color::lerp(colors::Red, colors::Blue, i * 25));

        g.draw_rect({ ox + 170, oy + 50, 80, 60 }, colors::Black);
        g.fill_rect({ ox + 180, oy + 60, 60, 40 }, colors::Green);
        g.draw_circle(ox + 310, oy + 80, 30, colors::Black);
        g.fill_circle(ox + 400, oy + 80, 30, colors::Red);
        g.fill_ellipse(ox + 480, oy + 150, 50, 25, colors::Yellow);
        g.draw_ellipse(ox + 480, oy + 150, 50, 25, colors::Black);
        g.fill_triangle({ ox + 180, oy + 190 }, { ox + 240, oy + 130 }, { ox + 300, oy + 200 }, colors::Magenta);
        g.draw_triangle({ ox + 320, oy + 200 }, { ox + 360, oy + 130 }, { ox + 400, oy + 200 }, colors::Blue);

        // a raised and a pressed button
        Rect ok = { ox + 10, oy + 220, 80, 26 }, cancel = { ox + 100, oy + 220, 80, 26 };
        g.fill_rect(ok, colors::Face);      g.draw_bevel(ok, true);
        g.fill_rect(cancel, colors::Face);  g.draw_bevel(cancel, false);
        g.draw_text(ok.x + (ok.w - g.text_width("OK")) / 2, ok.y + 5, "OK", colors::Black);
        g.draw_text(cancel.x + (cancel.w - g.text_width("Cancel")) / 2 + 1, cancel.y + 6, "Cancel", colors::Black);

        // clipping test: this circle is cut off by the client area
        g.fill_circle(inner.right() - 10, inner.bottom() - 10, 60, colors::Cyan);
        g.reset_clip();

        // taskbar with a start button
        Rect bar = { 0, H - 28, W, 28 };
        g.fill_rect(bar, colors::Face);
        g.draw_hline(0, bar.y, W, colors::Light);
        g.draw_hline(0, bar.y + 1, W, colors::Highlight);
        Rect start = { 2, bar.y + 4, 64, 22 };
        g.draw_bevel(start, true);
        g.draw_text(start.x + 12, start.y + 3, "Start", colors::Black);
        g.draw_text(W - 60, bar.y + 6, "12:00", colors::Black);

        Graphics screen(Surface::wrap(fb));
        screen.blit(back.surface(), 0, 0);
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
    p.print("PIC: IRQs remapped to vectors %u-%u, mask %04x\n",
            arch::kPicVectorBase, arch::kPicVectorBase + 15, arch::pic_get_mask());

    // From here on hardware interrupts may arrive (none yet: all IRQs are masked).
    __asm__ volatile ("sti");
    p.print("CPU: interrupts enabled\n");

    mm::pmm_init(boot);
    mm::vmm_init(boot);

    // Paging test: device registers (MMIO) are now reachable. The Local APIC
    // sits between the PIC and the CPU; LVT0 is the input the PIC is wired to.
    {
        uint64_t apic_phys = arch::rdmsr(arch::kMsrApicBase) & 0x000FFFFFFFFFF000ull;
        volatile uint32_t* lapic = (volatile uint32_t*)mm::vmm_map_mmio(apic_phys, 4096);
        uint32_t lvt0 = lapic[0x350 / 4];
        p.print("Local APIC: phys %lx, id %u, version %x, LVT0 %08x (%s)\n",
                apic_phys, lapic[0x20 / 4] >> 24, lapic[0x30 / 4] & 0xFF, lvt0,
                (lvt0 & (1u << 16)) ? "masked" : "unmasked");
    }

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

    draw_demo(*g_Framebuffer);
    p.print("Graphics: demo drawn\n");

    p.print("Free memory: %lu MiB\n", mm::pmm_free_page_count() * mm::kPageSize / (1024 * 1024));
    p.print("Boot complete, idling.\n");


    kstd::string s("hello world");
    s.append("!");
    s.append(s);
    s.append("!");
    s += "kjd";

    p.print("std=%s, len=%d\n", s.c_str(), s.length());

    s = kstd::string("Hello ") + "world!";
    p.print("std=%s, len=%d\n", s.c_str(), s.length());

    // Idle loop: hlt sleeps until the next interrupt, handles it, then sleeps again.
    for (;;)
        __asm__ volatile ("hlt");
}
