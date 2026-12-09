#include "arch/x86_64/kGdt.h"

namespace {
    struct __attribute__((packed)) Tss {
        uint32_t reserved0;
        uint64_t rsp[3];        // rsp0 = kernel stack for ring 3 -> ring 0
        uint64_t reserved1;
        uint64_t ist[7];        // ist[0] is IST1
        uint64_t reserved2;
        uint16_t reserved3;
        uint16_t iopb_offset;
    };
    static_assert(sizeof(Tss) == 104);

    struct __attribute__((packed)) Gdtr {
        uint16_t limit;
        uint64_t base;
    };

    // In long mode base/limit are ignored for code/data; only access + flags matter.
    constexpr uint64_t kNull       = 0;
    constexpr uint64_t kKernelCode = 0x00AF9A000000FFFF;   // P, DPL0, code, R, L
    constexpr uint64_t kKernelData = 0x00CF92000000FFFF;   // P, DPL0, data, W
    constexpr uint64_t kUserData   = 0x00CFF2000000FFFF;   // P, DPL3, data, W
    constexpr uint64_t kUserCode   = 0x00AFFA000000FFFF;   // P, DPL3, code, R, L

    alignas(16) uint8_t g_df_stack[16 * 1024];   // double-fault stack (IST1)
    alignas(16) uint8_t g_rsp0_stack[16 * 1024]; // placeholder until processes have their own

    Tss g_tss;
    // 5 segments + TSS (a TSS descriptor takes two slots in long mode)
    alignas(16) uint64_t g_gdt[7];

    void set_tss_descriptor(uint64_t* slot, uint64_t base, uint32_t limit) {
        slot[0] = (limit & 0xFFFF)
                | ((base & 0xFFFFFF) << 16)
                | (uint64_t)0x89 << 40                  // P, DPL0, type 9 = available 64-bit TSS
                | ((uint64_t)(limit >> 16) & 0xF) << 48
                | ((base >> 24) & 0xFF) << 56;
        slot[1] = base >> 32;
    }
}

namespace kernel::arch {
    void gdt_init() {
        g_tss = {};
        g_tss.rsp[0] = (uint64_t)(g_rsp0_stack + sizeof(g_rsp0_stack));
        g_tss.ist[kIstDoubleFault - 1] = (uint64_t)(g_df_stack + sizeof(g_df_stack));
        g_tss.iopb_offset = sizeof(Tss);   // no I/O permission bitmap

        g_gdt[0] = kNull;
        g_gdt[1] = ::kKernelCode;
        g_gdt[2] = ::kKernelData;
        g_gdt[3] = ::kUserData;
        g_gdt[4] = ::kUserCode;
        set_tss_descriptor(&g_gdt[5], (uint64_t)&g_tss, sizeof(Tss) - 1);

        Gdtr gdtr = { sizeof(g_gdt) - 1, (uint64_t)g_gdt };

        __asm__ volatile (
            "lgdt %0\n\t"
            "mov %w1, %%ds\n\t"
            "mov %w1, %%es\n\t"
            "mov %w1, %%ss\n\t"
            "mov %w1, %%fs\n\t"
            "mov %w1, %%gs\n\t"
            // reload CS with a far return
            "pushq %2\n\t"
            "leaq 1f(%%rip), %%rax\n\t"
            "pushq %%rax\n\t"
            "lretq\n"
            "1:\n\t"
            "ltr %w3\n\t"
            :
            : "m"(gdtr), "r"((uint64_t)kKernelData), "i"((uint64_t)kKernelCode), "r"(kTss)
            : "rax", "memory");
    }

    void tss_set_kernel_stack(uint64_t rsp0) {
        g_tss.rsp[0] = rsp0;
    }
}
