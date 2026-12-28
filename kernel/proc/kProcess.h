#pragma once
#include <stddef.h>
#include <stdint.h>
#include "arch/x86_64/kIdt.h"
#include "core/kObject.h"
#include "proc/kSched.h"

// Processes: programs running in ring 3, each with its own lower half of memory.
namespace kernel::proc {
    // User memory layout: image, then heap growing up ... stacks at the top.
    constexpr uint64_t kUserImageBase   = 0x0000000000400000;
    constexpr uint64_t kUserImageEnd    = 0x0000000040000000;   // 1 GiB
    constexpr uint64_t kUserHeapEnd     = 0x0000100000000000;
    constexpr uint64_t kUserFramebuffer = 0x0000200000000000;   // only if the program asks
    constexpr uint64_t kUserStackTop    = 0x00007FFFFFFF0000;
    constexpr uint64_t kUserStackSize   = 256 * 1024;
    // Thread n's stack ends at kUserStackTop - n * this. The gaps catch overflows.
    constexpr uint64_t kUserStackSpacing = 1024 * 1024;

    constexpr int kMaxArgs      = 16;
    constexpr int kMaxArgBytes  = 4096;         // all arguments together
    constexpr int kMaxPath      = 256;
    constexpr int kMaxHandles   = 32;           // per process; 0-2 are stdin, stdout, stderr
    constexpr int kMaxThreads   = 64;           // per process
    constexpr int kMaxProcesses = 64;

    constexpr int kExitKilled      = 128;       // crashed, or ended by kill()
    constexpr int kExitInterrupted = 130;       // Ctrl+C

    struct Process {
        Process* next;              // list of all processes
        Process* parent;            // who may wait for it; the kernel if that one is gone
        int      pid;
        int      group;             // pid of the program started at the prompt
        char     name[72];      // the file name, e.g. "hello.exe"
        uint64_t space;             // page tables
        int      live_threads;
        uint64_t stack_slots;       // bit n = user stack n is in use
        bool     killed;            // its threads must exit; also set by a normal exit
        bool     finished;          // only the exit code is left, for wait()
        int      exit_code;

        uint64_t heap_end;          // what sbrk reports, any alignment
        uint64_t heap_mapped;       // end of the mapped heap pages
        Object*  handles[kMaxHandles];  // what its file descriptors stand for; null = free

        bool     framebuffer_mapped;
    };

    void     init();                            // also starts the scheduler
    Process* current();

    // Start a program as a child of `parent`. Returns its pid or -BOS_E...
    int spawn(const char* path, int argc, const char* const* argv, Process* parent);

    // Wait for a child to finish and take its exit code. child_pid -1 = any child.
    // Returns its pid, 0 on a timeout, or -BOS_E...
    int wait(int child_pid, int* code, uint64_t deadline);

    // End a process in the caller's group.
    int kill(int pid);

    // For the prompt: run a program in the foreground. When it ends (or on
    // Ctrl+C), everything it started ends too. False if it couldn't be started,
    // with -BOS_E... in *result; otherwise *result is the exit code.
    bool run(const char* path, int argc, const char* const* argv, int* result);

    [[noreturn]] void exit(int code);           // the whole current process

    // ---- threads of the current process ----
    int  create_thread(uint64_t entry, uint64_t a, uint64_t b);     // id or -BOS_E...
    int  join_thread(int id, int* result);
    [[noreturn]] void exit_thread(int result);

    // ---- handles of the current process (core/kObject.h) ----
    bool    has_free_handle();
    // Gives `object` the lowest free handle, taking over the caller's reference to it.
    // The handle, or -BOS_EMFILE (and the reference is released).
    int     add_handle(Object* object);
    Object* handle(int fd);                     // null if it isn't open
    int     close_handle(int fd);               // what Object::release() returned, or -BOS_EBADF

    // ---- the display ----
    // Screen and input events belong to one process at a time, the first that
    // asks, until it ends. 0 or -BOS_EBUSY.
    int  claim_display();
    bool display_is_taken();                    // by another process
    int  map_framebuffer();                     // at kUserFramebuffer

    // Map zeroed pages into the current address space, accessible from ring 3.
    // 0 or -BOS_ENOMEM / -BOS_ENOEXEC (overlap).
    int user_alloc(uint64_t virt, uint64_t size, uint32_t map_flags);

    // Called by isr_dispatch.
    [[noreturn]] void on_fault(const arch::InterruptFrame* frame, const char* name);
    void before_return_to_user();               // the place where threads are switched and killed
}
