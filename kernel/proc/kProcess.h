#pragma once
#include <stddef.h>
#include <stdint.h>
#include "arch/x86_64/kIdt.h"

// Runs user programs in ring 3, one at a time. The program lives in the lower
// half of the kernel's own page tables until it exits (no multitasking yet).
namespace kernel::proc {
    // User memory layout: image, then heap growing up ... stack at the top.
    constexpr uint64_t kUserImageBase  = 0x0000000000400000;
    constexpr uint64_t kUserImageEnd   = 0x0000000040000000;    // 1 GiB
    constexpr uint64_t kUserHeapEnd    = 0x0000100000000000;
    constexpr uint64_t kUserFramebuffer = 0x0000200000000000;   // only if the program asks
    constexpr uint64_t kUserStackTop   = 0x00007FFFFFFF0000;
    constexpr uint64_t kUserStackSize  = 256 * 1024;

    constexpr int kMaxArgs = 16;

    constexpr int kExitKilled      = 128;       // crashed
    constexpr int kExitInterrupted = 130;       // Ctrl+C

    // Load and run a program, and wait for it to finish. False if it couldn't
    // be started, with -BOS_E... in *result; otherwise *result is the exit code.
    bool run(const char* path, int argc, const char* const* argv, int* result);

    // ---- for the running program: system calls and interrupts ----

    [[noreturn]] void exit(int code);

    int64_t sys_read(int fd, uint64_t buffer, uint64_t size);
    int64_t sys_write(int fd, uint64_t buffer, uint64_t size);
    int64_t sys_open(uint64_t path);
    int64_t sys_close(int fd);
    int64_t sys_sbrk(uint64_t grow);
    int64_t sys_sleep_ms(uint64_t ms);
    int64_t sys_map_framebuffer(uint64_t out);
    int64_t sys_get_event(uint64_t out, int timeout_ms);

    // Map zeroed pages the program may access. 0 or -BOS_ENOMEM / -BOS_ENOEXEC (overlap).
    int user_alloc(uint64_t virt, uint64_t size, uint32_t map_flags);

    // Called by isr_dispatch.
    [[noreturn]] void on_fault(const arch::InterruptFrame* frame, const char* name);
    void before_return_to_user();               // ends the program if Ctrl+C was pressed
}
