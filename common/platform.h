#pragma once
#include <stddef.h>

// What code in common/ needs from the side it is compiled into. Implemented in
// kernel/lib/kPlatform.cpp and user/libcommon/platform.cpp.
namespace platform {
    void* alloc_zeroed(size_t size);    // nullptr if there is no memory
    void  free(void* p);                // nullptr is fine
    [[noreturn]] void fatal(const char* message);
}
