#include "fakes.h"
#include "lib/kStdIO.h"
#include <cstdio>
#include <cstdlib>

namespace {
    bool g_on = getenv("BOS_TEST_VERBOSE") && *getenv("BOS_TEST_VERBOSE") == '1';
}

void test::set_serial_output(bool on) { g_on = on; }

void kernel::debug::SerialPrinter::vprint(const char* fmt, va_list ap) {
    if (g_on)
        vfprintf(stderr, fmt, ap);
}

void kernel::debug::SerialPrinter::print(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprint(fmt, ap);
    va_end(ap);
}
