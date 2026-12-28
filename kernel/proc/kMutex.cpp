#include "proc/kMutex.h"
#include "arch/x86_64/kCpu.h"
#include "core/kPanic.h"
#include "proc/kSched.h"

namespace kernel {
    void Mutex::lock() {
        arch::InterruptsOff guard;
        const void* me = sched::current();
        while (m_owner && m_owner != me) {
            // block() returns at once in a process being killed. Then let the
            // holder run, so it can finish and let go.
            if (!sched::block(this, sched::kNever))
                sched::yield();
        }
        m_owner = me;
        m_depth++;
    }

    void Mutex::unlock() {
        arch::InterruptsOff guard;
        KERNEL_PANIC_ON(m_owner != sched::current(), "Mutex::unlock: not held by this thread");
        if (--m_depth == 0) {
            m_owner = nullptr;
            sched::wake(this, 1);
        }
    }
}
