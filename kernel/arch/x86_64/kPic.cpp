#include "arch/x86_64/kPic.h"
#include "arch/x86_64/io.h"

namespace {
    // Each chip has a command port and a data port.
    constexpr uint16_t kMasterCommand = 0x20;
    constexpr uint16_t kMasterData    = 0x21;
    constexpr uint16_t kSlaveCommand  = 0xA0;
    constexpr uint16_t kSlaveData     = 0xA1;

    constexpr uint8_t kIcw1Init       = 0x10;   // start the initialisation sequence
    constexpr uint8_t kIcw1NeedIcw4   = 0x01;   // ... and we will send ICW4
    constexpr uint8_t kIcw4Mode8086   = 0x01;   // 8086 mode (not the old 8080 mode)
    constexpr uint8_t kCommandEoi     = 0x20;

    constexpr uint8_t kCommandReadIsr = 0x0B;   // next command-port read returns the in-service bits

    constexpr uint8_t kCascadeIrq     = 2;      // the slave is wired into master IRQ 2
}

namespace kernel::arch {
    void pic_init() {
        // ICW1: both chips, "initialise; ICW4 follows".
        outb(kMasterCommand, kIcw1Init | kIcw1NeedIcw4);  io_wait();
        outb(kSlaveCommand,  kIcw1Init | kIcw1NeedIcw4);  io_wait();

        // ICW2: the vector offset. This is the remap: by default the master
        // uses vectors 8-15, which collide with CPU exceptions.
        outb(kMasterData, kPicVectorBase);       io_wait();   // IRQ 0-7  -> 32-39
        outb(kSlaveData,  kPicVectorBase + 8);   io_wait();   // IRQ 8-15 -> 40-47

        // ICW3: how the two chips are chained.
        outb(kMasterData, 1 << kCascadeIrq);     io_wait();   // master: "slave on line 2" (bit mask)
        outb(kSlaveData,  kCascadeIrq);          io_wait();   // slave:  "I am on line 2" (number)

        // ICW4: operating mode.
        outb(kMasterData, kIcw4Mode8086);        io_wait();
        outb(kSlaveData,  kIcw4Mode8086);        io_wait();

        // Mask everything. Drivers unmask their own IRQ once a handler is installed.
        outb(kMasterData, 0xFF);
        outb(kSlaveData,  0xFF);
    }

    void pic_mask(uint8_t irq) {
        uint16_t port = irq < 8 ? kMasterData : kSlaveData;
        outb(port, inb(port) | (1 << (irq % 8)));
    }

    void pic_unmask(uint8_t irq) {
        uint16_t port = irq < 8 ? kMasterData : kSlaveData;
        outb(port, inb(port) & ~(1 << (irq % 8)));
        // Slave IRQs travel through master IRQ 2, so that line must be open too.
        if (irq >= 8)
            pic_unmask(kCascadeIrq);
    }

    void pic_send_eoi(uint8_t irq) {
        // An IRQ from the slave went through both chips; both need the EOI.
        if (irq >= 8)
            outb(kSlaveCommand, kCommandEoi);
        outb(kMasterCommand, kCommandEoi);
    }

    bool pic_check_spurious(uint8_t irq) {
        if (irq != 7 && irq != 15)
            return false;
        uint16_t port = irq < 8 ? kMasterCommand : kSlaveCommand;
        outb(port, kCommandReadIsr);
        if (inb(port) & 0x80)
            return false;       // really being serviced
        // The slave's glitch still came through the master's cascade line.
        if (irq == 15)
            outb(kMasterCommand, kCommandEoi);
        return true;
    }

    uint16_t pic_get_mask() {
        return (uint16_t)(inb(kSlaveData) << 8) | inb(kMasterData);
    }
}
