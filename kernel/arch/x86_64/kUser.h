#pragma once
#include <stdint.h>

// Going to ring 3 and back.
namespace kernel::arch {
    // Let user code use the FPU and SSE. The kernel itself never does.
    void user_init();

    // Start user code with a clean FPU state. Returns the code given to user_leave().
    int user_run(uint64_t rip, uint64_t rsp, uint64_t argc, uint64_t argv);

    // Abandon the running user code: makes user_run() return `code`.
    // Call it from an interrupt or system call that came from ring 3.
    extern "C" [[noreturn]] void user_leave(int code);
}
