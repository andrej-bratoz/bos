// The kernel's side of common/platform.h.
#include "platform.h"
#include "core/kPanic.h"
#include "mm/kHeap.h"

namespace platform {
    void* alloc_zeroed(size_t size) { return kernel::mm::kcalloc(size, 1); }
    void  free(void* p)             { kernel::mm::kfree(p); }

    void  fatal(const char* message) { KERNEL_PANIC("%s", message); }
}
