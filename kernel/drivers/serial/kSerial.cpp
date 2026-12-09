#include "arch/x86_64/io.h"
#include "drivers/serial/kSerial.h"

#define COM1 0x3F8

static int transmit_empty(void) {
    return inb(COM1 + 5) & 0x20;
}

namespace kernel::debug {
    void kSerialInit(void) {
        outb(COM1 + 1, 0x00);   // disable UART interrupts (we poll)
        outb(COM1 + 3, 0x80);   // enable DLAB to set baud divisor
        outb(COM1 + 0, 0x03);   // divisor low byte: 3 -> 38400 baud
        outb(COM1 + 1, 0x00);   // divisor high byte
        outb(COM1 + 3, 0x03);   // 8 bits, no parity, 1 stop bit, DLAB off
        outb(COM1 + 2, 0xC7);   // enable and clear FIFOs
        outb(COM1 + 4, 0x03);   // DTR + RTS
    }

    void kSerialPutc(char c) {
        if (c == '\n')
            kSerialPutc('\r');
        while (!transmit_empty())
            ;
        outb(COM1, (uint8_t)c);
    }

    void kSerialPuts(const char *s) {
        while (*s)
            kSerialPutc(*s++);
    }
}