#include "fakes.h"
#include "drivers/timer/kRtc.h"

namespace {
    bos_date g_date = { 2026, 1, 2, 3, 4, 6, 0 };
    bool     g_present = true;
}

void test::set_clock(const bos_date& date, bool present) {
    g_date = date;
    g_present = present;
}

bool kernel::rtc::read(bos_date* out) {
    if (g_present)
        *out = g_date;
    return g_present;
}
