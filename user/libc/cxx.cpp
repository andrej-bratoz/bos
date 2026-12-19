// What g++ needs to build C++ programs (no exceptions, no RTTI, no STL).
#include <stdio.h>
#include <stdlib.h>

void* operator new(size_t size) {
    void* p = malloc(size);
    if (!p) {
        fputs("out of memory\n", stderr);
        abort();
    }
    return p;
}

void* operator new[](size_t size)                 { return operator new(size); }
void operator delete(void* p) noexcept            { free(p); }
void operator delete[](void* p) noexcept          { free(p); }
void operator delete(void* p, size_t) noexcept    { free(p); }
void operator delete[](void* p, size_t) noexcept  { free(p); }

extern "C" {
    void __cxa_pure_virtual() {
        fputs("pure virtual function called\n", stderr);
        abort();
    }
    int atexit(void (*)()) { return 0; }    // global destructors don't run
}
