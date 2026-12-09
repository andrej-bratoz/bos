#pragma once
#include <stddef.h>

// The compiler may emit calls to these on its own (struct copies, zeroing),
// so they must exist with C linkage even in a freestanding kernel.
extern "C" {
    void*  memcpy(void* dst, const void* src, size_t n);
    void*  memmove(void* dst, const void* src, size_t n);
    void*  memset(void* dst, int value, size_t n);
    int    memcmp(const void* a, const void* b, size_t n);
    size_t strlen(const char* s);
}
