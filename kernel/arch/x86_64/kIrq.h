#pragma once
#include <stdint.h>

// Hardware interrupts for drivers. Hides vectors, EOI and spurious IRQs, so
// switching from the PIC to the I/O APIC later won't touch any driver.
namespace kernel::arch {
    // Runs with interrupts disabled. Keep it tiny: no allocation, no printing.
    using IrqHandler = void (*)();

    // Install the IRQ entry points. Needs idt_init() and pic_init().
    void irq_init();

    // Set the handler for IRQ 0-15 and start delivering it.
    void irq_enable(uint8_t irq, IrqHandler handler);

    // A message-signalled interrupt (MSI) for a device: it raises one by writing
    // `data` to `address`, which goes straight to the CPU's Local APIC, without
    // the PIC or a shared line. Hand both to pci::enable_msi(). False if there
    // is no Local APIC or no vector left.
    bool msi_allocate(IrqHandler handler, uint64_t* address, uint32_t* data);
}
