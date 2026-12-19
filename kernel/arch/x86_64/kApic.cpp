#include "arch/x86_64/kApic.h"
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kIdt.h"
#include "core/kPanic.h"
#include "lib/kStdIO.h"
#include "mm/kVmm.h"

namespace {
    constexpr uint64_t kBaseEnabled    = 1ull << 11;    // in kMsrApicBase
    constexpr uint64_t kBaseX2Apic     = 1ull << 10;    // registers are MSRs, not MMIO

    // Register offsets in bytes
    constexpr uint32_t kRegTaskPriority = 0x80;
    constexpr uint32_t kRegSpurious     = 0xF0;
    constexpr uint32_t kRegLvtLint0     = 0x350;

    constexpr uint32_t kSpuriousEnable  = 1u << 8;      // APIC software enable
    constexpr uint32_t kLvtMasked       = 1u << 16;
    constexpr uint32_t kLvtExtInt       = 7u << 8;      // delivery mode: "ask the PIC for the vector"

    constexpr uint8_t  kSpuriousVector  = 0xFF;

    // Spurious APIC interrupts must not be acknowledged: nothing to do.
    void on_spurious(kernel::arch::InterruptFrame*) {}
}

namespace kernel::arch {
    void lapic_enable_pic() {
        debug::SerialPrinter p;
        uint64_t base = rdmsr(kMsrApicBase);
        if (!(base & kBaseEnabled)) {
            p.print("Local APIC: disabled, PIC is wired directly to the CPU\n");
            return;
        }
        KERNEL_PANIC_ON(base & kBaseX2Apic, "x2APIC mode is not supported");

        auto* regs = (volatile uint32_t*)mm::vmm_map_mmio(base & 0x000FFFFFFFFFF000ull, 4096);
        uint32_t before = regs[kRegLvtLint0 / 4];

        idt_set_handler(kSpuriousVector, on_spurious);
        regs[kRegTaskPriority / 4] = 0;     // accept every priority
        // Must come first: while the APIC is software-disabled, LVT mask bits are stuck at 1.
        regs[kRegSpurious / 4] = kSpuriousEnable | kSpuriousVector;
        regs[kRegLvtLint0 / 4] = kLvtExtInt;

        uint32_t after = regs[kRegLvtLint0 / 4];
        KERNEL_PANIC_ON(after & kLvtMasked, "LINT0 stayed masked");
        p.print("Local APIC: LVT0 %08x -> %08x, PIC interrupts reach the CPU\n", before, after);
    }
}
