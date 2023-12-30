#include <stdarg.h>
#include "core/kPanic.h"
#include "lib/kStdIO.h"

namespace kernel {
    void kPanic(const char* fmt, ...) {
        __asm__ volatile ("cli");
        kernel::debug::SerialPrinter p;
        va_list ap;
        va_start(ap, fmt);
        p.vprint(fmt, ap);
        va_end(ap);
        for (;;) __asm__ volatile ("hlt");
    }
}
