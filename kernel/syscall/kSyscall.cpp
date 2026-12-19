#include "syscall/kSyscall.h"
#include <bos/error.h>
#include <bos/syscall.h>
#include "arch/x86_64/kIdt.h"
#include "drivers/timer/kTimer.h"
#include "proc/kProcess.h"

namespace {
    using namespace kernel;

    int64_t dispatch(uint64_t number, uint64_t a, uint64_t b, uint64_t c) {
        switch (number) {
        case BOS_SYS_EXIT:      proc::exit((int)a);
        case BOS_SYS_READ:      return proc::sys_read((int)a, b, c);
        case BOS_SYS_WRITE:     return proc::sys_write((int)a, b, c);
        case BOS_SYS_OPEN:      return proc::sys_open(a);
        case BOS_SYS_CLOSE:     return proc::sys_close((int)a);
        case BOS_SYS_SBRK:      return proc::sys_sbrk(a);
        case BOS_SYS_SLEEP_MS:  return proc::sys_sleep_ms(a);
        case BOS_SYS_UPTIME_MS: return timer::uptime_ms();
        case BOS_SYS_MAP_FRAMEBUFFER: return proc::sys_map_framebuffer(a);
        case BOS_SYS_GET_EVENT: return proc::sys_get_event(a, (int)b);
        default:                return -BOS_ENOSYS;
        }
    }

    void on_syscall(arch::InterruptFrame* f) {
        // The gate turned interrupts off, but waiting for keys or time needs them.
        __asm__ volatile ("sti");
        f->rax = dispatch(f->rax, f->rdi, f->rsi, f->rdx);
    }
}

namespace kernel::syscall {
    void init() {
        arch::idt_set_handler(BOS_SYSCALL_VECTOR, on_syscall);
        arch::idt_set_user_callable(BOS_SYSCALL_VECTOR, true);
    }
}
