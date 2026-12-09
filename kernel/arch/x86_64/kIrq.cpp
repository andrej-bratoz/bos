#include "arch/x86_64/kIrq.h"
#include "arch/x86_64/kIdt.h"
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
}
