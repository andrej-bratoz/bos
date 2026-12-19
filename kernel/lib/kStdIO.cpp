#include <stdarg.h>
#include <stdint.h>
#include "lib/kStdIO.h"
#include "drivers/serial/kSerial.h"

namespace {
    void print_unsigned(kernel::PutcFn put, uint64_t v, unsigned base, int width, char pad) {
        const char *digits = "0123456789abcdef";
        char buf[64];
        int i = 0;
        do {
            buf[i++] = digits[v % base];
            v /= base;
        } while (v);
        while (i < width && i < (int)sizeof(buf))
            buf[i++] = pad;
        while (i--)
            put(buf[i]);
    }

    void put_string(kernel::PutcFn put, const char *s) {
        while (*s)
            put(*s++);
    }
}

namespace kernel {
    void vformat(PutcFn put, const char *fmt, va_list ap) {
        for (; *fmt; fmt++) {
            if (*fmt != '%') {
                put(*fmt);
                continue;
            }
            fmt++;

            char pad = ' ';
            if (*fmt == '0') {
                pad = '0';
                fmt++;
            }
            int width = 0;
            while (*fmt >= '0' && *fmt <= '9')
                width = width * 10 + (*fmt++ - '0');

            int is_long = 0;
            while (*fmt == 'l') {
                is_long = 1;
                fmt++;
            }
            if (*fmt == '\0')
                break;

            switch (*fmt) {
            case 'c':
                put((char)va_arg(ap, int));
                break;
            case 's': {
                const char *s = va_arg(ap, const char *);
                put_string(put, s ? s : "(null)");
                break;
            }
            case 'd':
            case 'i': {
                int64_t v = is_long ? va_arg(ap, int64_t) : va_arg(ap, int);
                if (v < 0) {
                    put('-');
                    print_unsigned(put, (uint64_t)0 - (uint64_t)v, 10, width ? width - 1 : 0, pad);
                } else {
                    print_unsigned(put, (uint64_t)v, 10, width, pad);
                }
                break;
            }
            case 'u':
                print_unsigned(put, is_long ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 10, width, pad);
                break;
            case 'x':
                print_unsigned(put, is_long ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 16, width, pad);
                break;
            case 'p':
                put_string(put, "0x");
                print_unsigned(put, (uint64_t)(uintptr_t)va_arg(ap, void *), 16, 16, '0');
                break;
            case '%':
                put('%');
                break;
            default:
                put('%');
                put(*fmt);
                break;
            }
        }
    }
}

namespace kernel::debug {
    void SerialPrinter::print(const char *fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        vprint(fmt, ap);
        va_end(ap);
    }

    void SerialPrinter::vprint(const char *fmt, va_list ap) {
        vformat(kSerialPutc, fmt, ap);
    }
}
