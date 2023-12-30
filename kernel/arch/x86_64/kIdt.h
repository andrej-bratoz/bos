#pragma once
#include <stdint.h>

namespace kernel::arch {
    // Stack layout built by isr_common in kIsr.S (lowest address first).
    struct InterruptFrame {
        uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
        uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
        uint64_t vector;
        uint64_t error_code;    // 0 for vectors where the CPU pushes none
        // pushed by the CPU
        uint64_t rip, cs, rflags, rsp, ss;
    };

    using InterruptHandler = void (*)(InterruptFrame* frame);

    void idt_init();

    // Install a handler for a vector (exceptions 0-31, IRQs / syscalls above).
    // Unhandled exceptions panic with a register dump.
    void idt_set_handler(uint8_t vector, InterruptHandler handler);

    // Mark a vector callable from ring 3 with `int n` (e.g. a future int 0x80).
    void idt_set_user_callable(uint8_t vector, bool callable);
}
