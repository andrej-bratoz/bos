#pragma once
#include <stdarg.h>

namespace kernel {
    using PutcFn = void (*)(char c);

    // printf subset: %c %s %d %i %u %x %p %%, 'l' length, '0' flag and width (e.g. %016lx).
    // Sends every character to `put`. Serial and the console both print through this.
    void vformat(PutcFn put, const char *fmt, va_list ap);
}

namespace kernel::debug {
    struct SerialPrinter {
        __attribute__((format(printf, 2, 3)))
        void print(const char *fmt, ...);
        void vprint(const char *fmt, va_list ap);
    };
}
