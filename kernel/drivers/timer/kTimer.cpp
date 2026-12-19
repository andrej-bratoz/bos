#include "drivers/timer/kTimer.h"
#include "arch/x86_64/io.h"
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kIrq.h"
#include "core/kPanic.h"
#include "proc/kSched.h"

namespace {
    constexpr uint16_t kChannel0   = 0x40;
    constexpr uint16_t kCommand    = 0x43;
    constexpr uint8_t  kTimerIrq   = 0;
    constexpr uint32_t kPitHz      = 1193182;   // fixed input clock
    constexpr uint8_t  kRateGen    = 0x34;      // channel 0, low+high byte, mode 2, binary

    constexpr uint32_t kDivisor = (kPitHz + kernel::timer::kHz / 2) / kernel::timer::kHz;
    static_assert(kDivisor >= 2 && kDivisor <= 0xFFFF, "kHz not reachable with the PIT");

    volatile uint64_t g_ticks;      // written only by the IRQ handler

    void on_tick() {
        g_ticks = g_ticks + 1;
        kernel::sched::on_tick();
    }
}

namespace kernel::timer {
    void init() {
        outb(kCommand, kRateGen);
        outb(kChannel0, kDivisor & 0xFF);
        outb(kChannel0, kDivisor >> 8);
        arch::irq_enable(kTimerIrq, on_tick);
    }

    uint64_t ticks()     { return g_ticks; }
    uint64_t uptime_ms() { return g_ticks * 1000 / kHz; }

    void sleep_ms(uint64_t ms) {
        KERNEL_PANIC_ON(!arch::interrupts_enabled(), "sleep_ms with interrupts off would never wake");
        // Round up, plus one because the current tick is already partly over.
        uint64_t end = g_ticks + (ms * kHz + 999) / 1000 + 1;
        while (g_ticks < end)
            __asm__ volatile ("hlt");
    }
}
