#pragma once
#include <stdint.h>

// System tick from the PIT (8253/8254 timer chip) on IRQ 0.
namespace kernel::timer {
    constexpr uint32_t kHz = 100;       // one tick every 10 ms

    void init();

    uint64_t ticks();                   // since init()
    uint64_t uptime_ms();

    // Sleeps at least this long without letting other threads run: only for
    // startup code. Interrupts must be enabled.
    void sleep_ms(uint64_t ms);
}
