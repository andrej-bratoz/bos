#pragma once
#include <stdint.h>

namespace kernel::arch {
    // Segment selectors. The order (user data before user code) is what
    // sysret expects: STAR[63:48] + 8 = user SS, + 16 = user CS.
    constexpr uint16_t kKernelCode = 0x08;
    constexpr uint16_t kKernelData = 0x10;
    constexpr uint16_t kUserData   = 0x18 | 3;
    constexpr uint16_t kUserCode   = 0x20 | 3;
    constexpr uint16_t kTss        = 0x28;

    // IST slot used for the double-fault handler (see kIdt.cpp).
    constexpr uint8_t kIstDoubleFault = 1;

    void gdt_init();

    // Stack the CPU switches to when an interrupt arrives while in ring 3.
    void tss_set_kernel_stack(uint64_t rsp0);
}
