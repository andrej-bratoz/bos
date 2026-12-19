#include "arch/x86_64/kUser.h"
#include "arch/x86_64/kCpu.h"

extern "C" int user_enter(uint64_t rip, uint64_t rsp, uint64_t argc, uint64_t argv);

namespace {
    constexpr uint64_t kCr0MonitorFpu  = 1ull << 1;
    constexpr uint64_t kCr0EmulateFpu  = 1ull << 2;
    constexpr uint64_t kCr0TaskSwitch  = 1ull << 3;
    constexpr uint64_t kCr0NumericErr  = 1ull << 5;     // report x87 errors as exception 16
    constexpr uint64_t kCr4OsFxsr      = 1ull << 9;     // enables SSE
    constexpr uint64_t kCr4OsXmmExcept = 1ull << 10;    // report SSE errors as exception 19
    constexpr uint64_t kEferSyscall    = 1ull << 0;

    // Memory image for fxrstor; everything else is zero.
    struct alignas(16) FpuState {
        uint16_t control = 0x037F;      // power-on defaults: all FP exceptions masked
        uint8_t  unused1[22] = {};
        uint32_t mxcsr = 0x1F80;
        uint8_t  unused2[484] = {};
    };
    static_assert(sizeof(FpuState) == 512);
    const FpuState g_clean_fpu;
}

namespace kernel::arch {
    void user_init() {
        write_cr0((read_cr0() & ~(kCr0EmulateFpu | kCr0TaskSwitch)) | kCr0MonitorFpu | kCr0NumericErr);
        write_cr4(read_cr4() | kCr4OsFxsr | kCr4OsXmmExcept);
        // We only offer int 0x80: make the `syscall` instruction an invalid opcode.
        wrmsr(kMsrEfer, rdmsr(kMsrEfer) & ~kEferSyscall);
    }

    int user_run(uint64_t rip, uint64_t rsp, uint64_t argc, uint64_t argv) {
        __asm__ volatile ("fxrstor %0" : : "m"(g_clean_fpu));
        return user_enter(rip, rsp, argc, argv);
    }
}
