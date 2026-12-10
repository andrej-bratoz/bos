#pragma once
#include <stdint.h>

// The legacy 8259 Programmable Interrupt Controller (two chained chips).
// It collects hardware interrupt lines IRQ 0-15 and delivers them to the CPU
// as interrupt vectors. See docs/LEARNING.md, "Hardware interrupts: the 8259 PIC".
namespace kernel::arch {
    // IRQ n arrives as vector kPicVectorBase + n (32..47), right after the
    // 32 CPU exception vectors.
    constexpr uint8_t kPicVectorBase = 32;

    // Remap IRQs to vectors 32..47 and mask (disable) all of them.
    void pic_init();

    void pic_mask(uint8_t irq);         // stop delivering this IRQ
    void pic_unmask(uint8_t irq);       // start delivering this IRQ
    void pic_send_eoi(uint8_t irq);     // "done handling", required after every IRQ

    uint16_t pic_get_mask();            // bit n set = IRQ n masked
}
