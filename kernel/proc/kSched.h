#pragma once
#include <stdint.h>
#include "arch/x86_64/kUser.h"

// Threads and the scheduler.
//
// Rule that keeps the rest of the kernel simple: kernel code is never preempted.
// A thread only gives up the CPU when it is about to return to ring 3, or when it
// calls block() or yield(). Only interrupt handlers can come in between, so only
// data shared with those needs protection (arch::InterruptsOff). Data that a
// thread works on while it might block, like the filesystem's, takes a
// kernel::Mutex (proc/kMutex.h).
namespace kernel::proc { struct Process; }

namespace kernel::sched {
    enum class State : uint8_t { Runnable, Blocked, Exited };

    struct Thread {
        arch::FpuState fpu;             // first: needs 16-byte alignment
        uint64_t       sp;              // saved kernel stack pointer while not running
        uint64_t       stack;           // kernel stack (lowest address), 0 = the bootloader's (only while booting)
        uint64_t       fs_base;
        proc::Process* process;
        Thread*        next;            // ring of all threads
        int            id;
        int            result;          // given to exit
        int            stack_slot;      // which user stack (proc::create_thread)
        State          state;
        bool           urgent;          // just woken up: runs before others
        bool           timed_out;
        const void*    channel;         // what it waits for
        uint64_t       deadline;        // in timer::uptime_ms()
    };

    constexpr uint64_t kNever = ~0ull;

    // Turn the code that is running now into the first thread, and start the idle thread.
    void init(proc::Process* kernel_process);

    Thread* current();

    // The thread that booted the kernel leaves the bootloader's stack for one
    // like every other thread has, with a guard below it, and continues in `entry`.
    [[noreturn]] void move_to_own_stack(void (*entry)());

    // nullptr if out of memory. Starts in ring 3 at rip with a, b as arguments.
    Thread* create_user_thread(proc::Process* process, uint64_t rip, uint64_t rsp, uint64_t a, uint64_t b);
    void    destroy_thread(Thread* t);          // must have exited

    // Wait until wake(channel), or until the deadline. The channel is any address
    // both sides agree on; nullptr means only the deadline counts.
    // Returns false on a timeout, and immediately if the process is being killed.
    //
    // Call with interrupts off, and check your condition in a loop, so that a wake
    // between the check and the block can't be missed:
    //   arch::InterruptsOff guard;
    //   while (!condition && !killed()) block(&something, deadline);
    bool block(const void* channel, uint64_t deadline);

    // Make up to `max` waiting threads runnable. Fine in interrupt handlers.
    int  wake(const void* channel, int max = 0x7FFFFFFF);
    void wake_process(const proc::Process* p);  // all its threads, whatever they wait for

    bool killed();                              // is the current process being killed?
    void yield();
    void yield_if_needed();                     // for long loops in the kernel
    [[noreturn]] void exit_current();           // stop running for good

    void on_tick();                             // from the timer interrupt

    // Calls f(Thread&) for every thread until it returns true; returns that thread.
    template <typename F>
    Thread* find(F f) {
        Thread* start = current();
        Thread* t = start;
        do {
            if (f(*t))
                return t;
            t = t->next;
        } while (t != start);
        return nullptr;
    }
}
