#pragma once
#include <stdint.h>

// The Local APIC: the per-core interrupt controller between the PIC and the CPU.
// We only use it to let the PIC's interrupts through ("virtual wire" mode).
// See docs/LEARNING.md, "Hardware interrupts" and "Timer, keyboard and console".
namespace kernel::arch {
    // Unmask LINT0 (which the bootloader masked) and configure it as ExtINT,
    // so the CPU sees the PIC's interrupts. Needs vmm_init() and idt_init().
    void lapic_enable_pic();
}
