#pragma once

// A lock for kernel data that a thread may hold while it blocks.
//
// Today kernel code is never preempted and runs on one CPU (see proc/kSched.h),
// so a lock is only contended if its holder blocks, e.g. waiting for a disk
// interrupt. Taking it anyway marks what must not interleave, so that waiting
// for the disk, or a second CPU, doesn't have to find those places again.
//
// The thread holding it may lock it again (e.g. fs::list calls fs::entry_at).
// Waiting threads sleep. Not for interrupt handlers: those use arch::InterruptsOff.
namespace kernel {
    class Mutex {
    public:
        void lock();
        void unlock();

    private:
        const void* m_owner = nullptr;      // the thread holding it
        int         m_depth = 0;            // how often it locked it
    };

    // Holds a mutex until the end of the scope.
    class MutexGuard {
    public:
        explicit MutexGuard(Mutex& m) : m_mutex(m) { m_mutex.lock(); }
        ~MutexGuard() { m_mutex.unlock(); }
        MutexGuard(const MutexGuard&) = delete;
        MutexGuard& operator=(const MutexGuard&) = delete;

    private:
        Mutex& m_mutex;
    };
}
