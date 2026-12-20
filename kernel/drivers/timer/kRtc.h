#pragma once
#include <bos/date.h>

// The real-time clock: a chip with a battery that keeps the date while the PC is off.
// It doesn't know its time zone. We take it as local time, like DOS and Windows do.
namespace kernel::rtc {
    // False if there is no clock or it isn't set. Not for interrupt handlers.
    bool read(bos_date* out);
}
