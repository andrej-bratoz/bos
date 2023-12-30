#pragma once
#include <stdarg.h>

namespace kernel::debug {
    // printf subset: %c %s %d %i %u %x %p %%, 'l' length, '0' flag and width (e.g. %016lx)
    struct SerialPrinter {
        __attribute__((format(printf, 2, 3)))
        void print(const char *fmt, ...);
        void vprint(const char *fmt, va_list ap);
    };
}
