#include <stdarg.h>
#include "kIO.h"
#include "kSerial.h"

static void print_unsigned(uint64_t v, unsigned base) {
    const char *digits = "0123456789abcdef";
    char buf[32];
    int i = 0;
    do {
        buf[i++] = digits[v % base];
        v /= base;
    } while (v);
    while (i--)
        kSerialPutc(buf[i]);
}

void kprintf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);

    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            kSerialPutc(*fmt);
            continue;
        }
        fmt++;

        int is_long = 0;
        while (*fmt == 'l') {
            is_long = 1;
            fmt++;
        }
        if (*fmt == '\0')
            break;

        switch (*fmt) {
        case 'c':
            kSerialPutc((char)va_arg(ap, int));
            break;
        case 's': {
            const char *s = va_arg(ap, const char *);
            kSerialPuts(s ? s : "(null)");
            break;
        }
        case 'd':
        case 'i': {
            int64_t v = is_long ? va_arg(ap, int64_t) : va_arg(ap, int);
            if (v < 0) {
                kSerialPutc('-');
                print_unsigned((uint64_t)0 - (uint64_t)v, 10);
            } else {
                print_unsigned((uint64_t)v, 10);
            }
            break;
        }
        case 'u':
            print_unsigned(is_long ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 10);
            break;
        case 'x':
            print_unsigned(is_long ? va_arg(ap, uint64_t) : va_arg(ap, unsigned), 16);
            break;
        case 'p':
            kSerialPuts("0x");
            print_unsigned((uint64_t)(uintptr_t)va_arg(ap, void *), 16);
            break;
        case '%':
            kSerialPutc('%');
            break;
        default:
            kSerialPutc('%');
            kSerialPutc(*fmt);
            break;
        }
    }

    va_end(ap);
}

void kprintln(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    kprintf(fmt, ap);
    kprintf("%s", "\n");
    va_end(ap);
}