#pragma once
#include <stdint.h>

// CPU state that belongs to user threads, and switching between threads.
namespace kernel::arch {
    // FPU and SSE registers, as stored by fxsave. The kernel itself never uses them.
    struct alignas(16) FpuState {
        uint16_t control = 0x037F;      // power-on defaults: all FP exceptions masked
        uint8_t  unused1[22] = {};
        uint32_t mxcsr = 0x1F80;
        uint8_t  unused2[484] = {};
    };
    static_assert(sizeof(FpuState) == 512);

    inline void fpu_save(FpuState* s)       { __asm__ volatile ("fxsave %0" : "=m"(*s)); }
    inline void fpu_load(const FpuState* s) { __asm__ volatile ("fxrstor %0" : : "m"(*s)); }

    // Let user code use the FPU and SSE, and prepare the segment registers.
    void user_init();

    // Thread-local storage: what %fs:0 means in ring 3.
    void set_user_fs(uint64_t base);

    // First address ring 3 can never use.
    constexpr uint64_t kUserEnd = 1ull << 47;

    // Save the callee-saved registers on the current kernel stack, store the
    // stack pointer in *save_sp, and continue on the stack `load_sp`.
    extern "C" void context_switch(uint64_t* save_sp, uint64_t load_sp);

    // Prepare a new kernel stack so that context_switch() to the returned stack
    // pointer starts user code at `rip` with two arguments in rdi and rsi ...
    uint64_t prepare_user_stack(uint64_t kernel_stack_top, uint64_t rip, uint64_t rsp,
                                uint64_t a, uint64_t b);
    // ... or calls a kernel function that never returns.
    uint64_t prepare_kernel_stack(uint64_t kernel_stack_top, void (*entry)());
}
