#include "proc/kSched.h"
#include "arch/x86_64/kCpu.h"
#include "arch/x86_64/kGdt.h"
#include "core/kPanic.h"
#include "drivers/timer/kTimer.h"
#include "mm/kMemory.h"
#include "mm/kPmm.h"
#include "mm/kVmm.h"
#include "proc/kProcess.h"

namespace {
    using namespace kernel;
    using namespace kernel::sched;

    constexpr size_t   kStackPages  = 8;   // 32 KiB, with an unmapped guard below (mm/kVmm.h)
    constexpr uint64_t kStackSize   = kStackPages * mm::kPageSize;
    constexpr uint64_t kStackCanary = 0x57ACC0DE57ACC0DEull;    // at the lowest address

    Thread* g_current;
    Thread* g_idle;
    Thread* g_previous;             // who ran before the last switch
    int     g_next_id = 1;

    volatile bool g_need_switch;    // someone else should run soon
    bool g_prefer_urgent;           // ... and preferably a thread that was just woken

    Thread* new_thread(proc::Process* process) {
        uint64_t stack = mm::vmm_alloc_kernel_stack(kStackPages);
        if (!stack)
            return nullptr;
        Thread* t = new Thread{};
        t->stack = stack;
        *(uint64_t*)t->stack = kStackCanary;
        t->process = process;
        t->id = g_next_id++;
        return t;
    }

    void add_to_ring(Thread* t) {
        arch::InterruptsOff guard;
        t->next = g_current->next;
        g_current->next = t;
    }

    // Round robin: the first runnable thread after the current one.
    Thread* pick() {
        if (g_prefer_urgent) {
            for (Thread* t = g_current->next; t != g_current; t = t->next)
                if (t->state == State::Runnable && t->urgent)
                    return t;
        }
        Thread* t = g_current;
        do {
            t = t->next;
            if (t->state == State::Runnable && t != g_idle)
                return t;
        } while (t != g_current);
        return g_idle;
    }

    // First thing every thread does after being switched to. An exited thread
    // can't free the stack it stands on, so its successor does.
    void after_switch() {
        if (g_previous->state == State::Exited && g_previous->stack) {
            mm::vmm_free_kernel_stack(g_previous->stack, kStackPages);
            g_previous->stack = 0;
        }
    }

    // Interrupts must be off. Returns when this thread gets the CPU again.
    void switch_thread() {
        Thread* previous = g_current;
        Thread* next = pick();
        g_need_switch = false;
        g_prefer_urgent = false;
        next->urgent = false;
        if (next == previous)
            return;

        KERNEL_PANIC_ON(previous->stack && *(uint64_t*)previous->stack != kStackCanary,
                        "kernel stack overflow in thread %d", previous->id);
        // Coming back, the thread gets its own process's address space, not this one.
        KERNEL_PANIC_ON(mm::vmm_current_space() != previous->process->space,
                        "thread %d gives up the CPU inside another address space", previous->id);

        arch::fpu_save(&previous->fpu);
        arch::fpu_load(&next->fpu);
        arch::set_user_fs(next->fs_base);
        // Interrupts from ring 3 start at the top of this thread's kernel stack.
        arch::tss_set_kernel_stack(next->stack + kStackSize);
        mm::vmm_switch(next->process->space);

        g_current = next;
        g_previous = previous;
        arch::context_switch(&previous->sp, next->sp);
        after_switch();
    }

    void make_runnable(Thread* t) {
        t->state = State::Runnable;
        t->urgent = true;
        t->channel = nullptr;
        g_need_switch = true;
        g_prefer_urgent = true;
    }

    [[noreturn]] void idle() {
        after_switch();
        for (;;) {
            __asm__ volatile ("cli");
            if (g_need_switch)
                switch_thread();
            else
                __asm__ volatile ("sti; hlt");      // can't be split by an interrupt
        }
    }
}

extern "C" void sched_user_thread_started() {
    after_switch();
    proc::before_return_to_user();
}

namespace kernel::sched {
    void init(proc::Process* kernel_process) {
        g_current = new Thread{};
        g_current->process = kernel_process;
        g_current->next = g_current;
        g_idle = new_thread(kernel_process);
        KERNEL_PANIC_ON(!g_idle, "no memory for the idle thread");
        g_idle->sp = arch::prepare_kernel_stack(g_idle->stack + kStackSize, idle);
        add_to_ring(g_idle);
    }

    Thread* current() { return g_current; }

    void move_to_own_stack(void (*entry)()) {
        uint64_t stack = mm::vmm_alloc_kernel_stack(kStackPages);
        KERNEL_PANIC_ON(!stack, "no memory for the kernel's stack");
        *(uint64_t*)stack = kStackCanary;
        g_current->stack = stack;
        // The call pushes the return address, as entry() expects of an aligned stack.
        __asm__ volatile ("mov %0, %%rsp\n\txor %%ebp, %%ebp\n\tcall *%1\n\tud2"
                          : : "r"(stack + kStackSize), "r"(entry) : "memory");
        __builtin_unreachable();
    }

    Thread* create_user_thread(proc::Process* process, uint64_t rip, uint64_t rsp, uint64_t a, uint64_t b) {
        Thread* t = new_thread(process);
        if (!t)
            return nullptr;
        t->sp = arch::prepare_user_stack(t->stack + kStackSize, rip, rsp, a, b);
        add_to_ring(t);
        return t;
    }

    void destroy_thread(Thread* t) {
        KERNEL_PANIC_ON(t->state != State::Exited || t->stack, "destroying a live thread");
        arch::InterruptsOff guard;
        Thread* before = t;
        while (before->next != t)
            before = before->next;
        before->next = t->next;
        delete t;
    }

    bool killed() { return g_current->process->killed; }

    bool block(const void* channel, uint64_t deadline) {
        KERNEL_PANIC_ON(arch::interrupts_enabled(), "block() with interrupts on");
        if (killed() || deadline <= timer::uptime_ms())
            return false;           // so a deadline in the past never lets others run
        g_current->channel = channel;
        g_current->deadline = deadline;
        g_current->timed_out = false;
        g_current->state = State::Blocked;
        g_prefer_urgent = true;
        switch_thread();
        return !g_current->timed_out && !killed();
    }

    int wake(const void* channel, int max) {
        arch::InterruptsOff guard;
        int count = 0;
        if (!g_current || !channel)
            return 0;
        Thread* t = g_current;
        do {
            t = t->next;
            if (count < max && t->state == State::Blocked && t->channel == channel) {
                make_runnable(t);
                count++;
            }
        } while (t != g_current);
        return count;
    }

    void wake_process(const proc::Process* p) {
        arch::InterruptsOff guard;
        find([&](Thread& t) {
            if (t.process == p && t.state == State::Blocked)
                make_runnable(&t);
            return false;
        });
    }

    void yield() {
        arch::InterruptsOff guard;
        switch_thread();
    }

    void yield_if_needed() {
        if (g_need_switch)
            yield();
    }

    void exit_current() {
        __asm__ volatile ("cli");
        g_current->state = State::Exited;
        g_prefer_urgent = true;
        switch_thread();
        KERNEL_PANIC("an exited thread ran again");
    }

    void on_tick() {
        if (!g_current)
            return;
        // Every thread's turn ends with the tick. Plain round robin now, so that
        // threads that keep waking each other can't lock out the rest.
        g_need_switch = true;
        g_prefer_urgent = false;
        uint64_t now = timer::uptime_ms();
        find([&](Thread& t) {
            if (t.state == State::Blocked && t.deadline <= now) {
                t.timed_out = true;
                make_runnable(&t);
            }
            return false;
        });
    }
}
