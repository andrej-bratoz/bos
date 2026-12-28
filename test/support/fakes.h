// Stand-ins for kernel parts that need the hardware. Each lives in its own file
// in an archive, so a test that links the real one doesn't get the fake.
#pragma once
#include <bos/date.h>

namespace test {
    // What kernel::rtc::read reports. Starts at 2026-01-02 03:04:06.
    // With `present` false, read() fails as if there were no clock.
    void set_clock(const bos_date& date, bool present = true);

    // kernel::debug::SerialPrinter goes to stderr if this is true. Off by default,
    // or on with BOS_TEST_VERBOSE=1 in the environment.
    void set_serial_output(bool on);

    // kernel::Mutex (proc/kMutex.h) for one thread: how many are locked right now.
    int held_mutexes();
}
