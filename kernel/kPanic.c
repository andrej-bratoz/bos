
#include <stdarg.h>
#include "kPanic.h"
#include "kStdIO.h"

void kPanicPvt(const char* fmt, va_list args) {
    kPrint.Out(fmt, args);
}

void kPanic(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    kPrint.Out(fmt, ap);
    va_end(ap);
    __asm__ volatile ("cli");
    for (;;) __asm__ volatile ("hlt");
}