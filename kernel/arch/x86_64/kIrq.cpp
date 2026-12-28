#include "arch/x86_64/kIrq.h"
#include "arch/x86_64/kIdt.h"
#include "arch/x86_64/kApic.h"
#include "arch/x86_64/kPic.h"

namespace {
    using namespace kernel::arch;

    constexpr uint8_t kIrqCount = 16;
    IrqHandler g_irq_handlers[kIrqCount];

    void on_irq(InterruptFrame* f) {
        uint8_t irq = (uint8_t)(f->vector - kPicVectorBase);
        if (pic_check_spurious(irq))
            return;
        if (g_irq_handlers[irq])
            g_irq_handlers[irq]();
        pic_send_eoi(irq);
    }

    // MSI vectors: after the PIC's 16, below the system call's.
    constexpr uint8_t kMsiVectorBase = kPicVectorBase + kIrqCount;
    constexpr uint8_t kMsiCount      = 16;
    IrqHandler g_msi_handlers[kMsiCount];

    void on_msi(InterruptFrame* f) {
        g_msi_handlers[f->vector - kMsiVectorBase]();
        lapic_eoi();
    }
}

namespace kernel::arch {
    void irq_init() {
        for (uint8_t irq = 0; irq < kIrqCount; irq++)
            idt_set_handler(kPicVectorBase + irq, on_irq);
    }

    void irq_enable(uint8_t irq, IrqHandler handler) {
        g_irq_handlers[irq] = handler;
        pic_unmask(irq);
    }

    bool msi_allocate(IrqHandler handler, uint64_t* address, uint32_t* data) {
        if (!lapic_available())
            return false;
        for (uint8_t i = 0; i < kMsiCount; i++) {
            if (g_msi_handlers[i])
                continue;
            g_msi_handlers[i] = handler;
            idt_set_handler(kMsiVectorBase + i, on_msi);
            *address = 0xFEE00000ull | (uint64_t)lapic_id() << 12;     // to this CPU
            *data = kMsiVectorBase + i;                                 // fixed delivery, edge
            return true;
        }
        return false;
    }
}
