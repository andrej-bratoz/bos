#include "drivers/timer/kRtc.h"
#include "arch/x86_64/io.h"

namespace {
    constexpr uint16_t kIndexPort = 0x70;
    constexpr uint16_t kDataPort  = 0x71;

    constexpr uint8_t kSecond  = 0x00;
    constexpr uint8_t kMinute  = 0x02;
    constexpr uint8_t kHour    = 0x04;
    constexpr uint8_t kDay     = 0x07;
    constexpr uint8_t kMonth   = 0x08;
    constexpr uint8_t kYear    = 0x09;      // only two digits
    constexpr uint8_t kStatusA = 0x0A;
    constexpr uint8_t kStatusB = 0x0B;

    constexpr uint8_t kUpdating  = 0x80;    // status A: the values are changing right now
    constexpr uint8_t kBinary    = 0x04;    // status B: not BCD
    constexpr uint8_t k24Hours   = 0x02;    // status B
    constexpr uint8_t kAfternoon = 0x80;    // in the hour, with the 12-hour format

    uint8_t read_register(uint8_t index) {
        outb(kIndexPort, index);
        return inb(kDataPort);
    }

    struct Raw {
        uint8_t second, minute, hour, day, month, year;
        bool operator==(const Raw&) const = default;
    };

    bool read_raw(Raw* out) {
        // An update takes about 2 ms. Each try is at least 1 µs on real hardware.
        for (int tries = 0; read_register(kStatusA) & kUpdating; tries++)
            if (tries > 100000)
                return false;
        *out = { read_register(kSecond), read_register(kMinute), read_register(kHour),
                 read_register(kDay), read_register(kMonth), read_register(kYear) };
        return true;
    }

    // 0x59 means 59
    uint8_t from_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0xF); }
}

namespace kernel::rtc {
    bool read(bos_date* out) {
        // An update may have started while we were reading: two equal results are safe.
        Raw now, before;
        if (!read_raw(&now))
            return false;
        do {
            before = now;
            if (!read_raw(&now))
                return false;
        } while (now != before);

        const uint8_t format = read_register(kStatusB);
        const bool afternoon = !(format & k24Hours) && (now.hour & kAfternoon);
        if (!(format & k24Hours))
            now.hour &= ~kAfternoon;
        if (!(format & kBinary))
            now = { from_bcd(now.second), from_bcd(now.minute), from_bcd(now.hour),
                    from_bcd(now.day), from_bcd(now.month), from_bcd(now.year) };
        if (!(format & k24Hours))
            now.hour = now.hour % 12 + (afternoon ? 12 : 0);    // 12 AM is 0, 12 PM is 12

        if (now.second > 59 || now.minute > 59 || now.hour > 23 || now.day < 1 || now.day > 31 ||
            now.month < 1 || now.month > 12 || now.year > 99)
            return false;
        *out = { (uint16_t)(2000 + now.year), now.month, now.day, now.hour, now.minute, now.second, 0 };
        return true;
    }
}
