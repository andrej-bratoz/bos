// Minimal C++ runtime support for a freestanding kernel:
// global new/delete on top of the kernel heap, plus a few hooks GCC expects.
#include <stddef.h>
#include "mm/kHeap.h"
#include "core/kPanic.h"

// No exceptions: running out of memory in `new` is fatal.
// Use kernel::mm::kmalloc directly where failure must be handled.
void* operator new(size_t size) {
    void* p = kernel::mm::kmalloc(size);
    KERNEL_PANIC_ON(p == nullptr, "operator new: out of memory");
    return p;
}

void* operator new[](size_t size) { return operator new(size); }

void operator delete(void* p) noexcept            { kernel::mm::kfree(p); }
void operator delete[](void* p) noexcept          { kernel::mm::kfree(p); }
void operator delete(void* p, size_t) noexcept    { kernel::mm::kfree(p); }
void operator delete[](void* p, size_t) noexcept  { kernel::mm::kfree(p); }

extern "C" {
    // Called if a pure virtual function is ever invoked.
    void __cxa_pure_virtual() {
        kernel::kPanic("pure virtual function called\n");
    }

    // With -fno-use-cxa-atexit, GCC registers global destructors via atexit().
    // The kernel never exits, so they never need to run.
    int atexit(void (*)()) { return 0; }
}
