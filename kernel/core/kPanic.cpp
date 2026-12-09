#include <stdarg.h>
#include "console/kConsole.h"
#include "core/kPanic.h"
#include "drivers/serial/kSerial.h"
#include "lib/kStdIO.h"

namespace {
    bool g_in_console;      // set while drawing, so a crash in there isn't fatal twice

    void put_everywhere(char c) {
        kernel::debug::kSerialPutc(c);
        if (!g_in_console && kernel::console::ready()) {
            g_in_console = true;
            kernel::console::set_visible(true);     // take the screen back from a program
            kernel::console::putc(c);
            g_in_console = false;
        }
    }
}

namespace kernel {
    void PanicPrinter::print(const char* fmt, ...) {
        __asm__ volatile ("cli");
        va_list ap;
        va_start(ap, fmt);
        vformat(put_everywhere, fmt, ap);
        va_end(ap);
    }

    void kPanic(const char* fmt, ...) {
        __asm__ volatile ("cli");
        va_list ap;
        va_start(ap, fmt);
        vformat(put_everywhere, fmt, ap);
        va_end(ap);
        for (;;) __asm__ volatile ("hlt");
    }
}
