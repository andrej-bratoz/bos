#include "arch/x86_64/kUser.h"
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kGdt.h"
#include "arch/x86_64/kIdt.h"

extern "C" void user_thread_start();     // kSwitch.S

namespace {
    constexpr uint64_t kCr0MonitorFpu  = 1ull << 1;
    constexpr uint64_t kCr0EmulateFpu  = 1ull << 2;
    constexpr uint64_t kCr0TaskSwitch  = 1ull << 3;
    constexpr uint64_t kCr0NumericErr  = 1ull << 5;     // report x87 errors as exception 16
    constexpr uint64_t kCr4OsFxsr      = 1ull << 9;     // enables SSE
    constexpr uint64_t kCr4OsXmmExcept = 1ull << 10;    // report SSE errors as exception 19
    constexpr uint64_t kEferSyscall    = 1ull << 0;
    constexpr uint32_t kMsrFsBase      = 0xC0000100;
    constexpr uint64_t kFlagsUser      = 0x202;         // interrupts on
    constexpr int      kSavedRegisters = 6;             // popped by context_switch

    // What context_switch expects on a stack: saved registers, then where to go.
    uint64_t push_switch_frame(uint64_t sp, void (*target)()) {
        uint64_t* p = (uint64_t*)sp;
        *--p = (uint64_t)target;
        for (int i = 0; i < kSavedRegisters; i++)
            *--p = 0;
        return (uint64_t)p;
    }
}

namespace kernel::arch {
    void user_init() {
        write_cr0((read_cr0() & ~(kCr0EmulateFpu | kCr0TaskSwitch)) | kCr0MonitorFpu | kCr0NumericErr);
        write_cr4(read_cr4() | kCr4OsFxsr | kCr4OsXmmExcept);
        // We only offer int 0x80: make the `syscall` instruction an invalid opcode.
        wrmsr(kMsrEfer, rdmsr(kMsrEfer) & ~kEferSyscall);
        // Null selectors. With kernel ones, returning to ring 3 would reset them,
        // and the FS base (thread-local storage) with them.
        __asm__ volatile ("mov %0, %%fs; mov %0, %%gs" : : "r"(0));
    }

    void set_user_fs(uint64_t base) { wrmsr(kMsrFsBase, base); }

    // There is no "call ring 3" instruction. We build the frame an interrupt
    // from ring 3 would have left, and "return" to it.
    uint64_t prepare_user_stack(uint64_t top, uint64_t rip, uint64_t rsp, uint64_t a, uint64_t b) {
        InterruptFrame* f = (InterruptFrame*)top - 1;
        *f = {};
        f->rip = rip;
        f->cs = kUserCode;
        f->rflags = kFlagsUser;
        f->rsp = rsp;
        f->ss = kUserData;
        f->rdi = a;
        f->rsi = b;
        return push_switch_frame((uint64_t)f, user_thread_start);
    }

    uint64_t prepare_kernel_stack(uint64_t top, void (*entry)()) {
        // One empty slot where a caller's return address would be (keeps alignment).
        return push_switch_frame(top - 8, entry);
    }
}
