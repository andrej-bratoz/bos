#include "drivers/input/kPs2.h"
#include "arch/x86_64/io.h"

namespace {
    using kernel::input::Ps2Port;

    constexpr uint16_t kDataPort   = 0x60;
    constexpr uint16_t kStatusPort = 0x64;      // read: status, write: command

    constexpr uint8_t kStatusOutputFull = 0x01; // a byte is waiting for us
    constexpr uint8_t kStatusInputFull  = 0x02; // the controller hasn't taken our last byte
    constexpr uint8_t kStatusFromMouse  = 0x20; // the waiting byte is from port 2

    constexpr uint8_t kCmdReadConfig   = 0x20;
    constexpr uint8_t kCmdWriteConfig  = 0x60;
    constexpr uint8_t kCmdDisableMouse = 0xA7;
    constexpr uint8_t kCmdEnableMouse  = 0xA8;
    constexpr uint8_t kCmdDisableKbd   = 0xAD;
    constexpr uint8_t kCmdEnableKbd    = 0xAE;
    constexpr uint8_t kCmdToMouse      = 0xD4;  // the next data byte goes to port 2

    constexpr uint8_t kConfigKbdIrq        = 0x01;
    constexpr uint8_t kConfigMouseIrq      = 0x02;
    constexpr uint8_t kConfigKbdClockOff   = 0x10;
    constexpr uint8_t kConfigMouseClockOff = 0x20;
    constexpr uint8_t kConfigTranslate     = 0x40;  // convert scancode set 2 to set 1

    constexpr uint8_t kAcknowledge = 0xFA;

    constexpr int kSpinLimit = 100000;          // ~100 ms with io_wait()

    bool wait_status(uint8_t bit, bool set) {
        for (int i = 0; i < kSpinLimit; i++) {
            if (((inb(kStatusPort) & bit) != 0) == set)
                return true;
            io_wait();
        }
        return false;
    }

    bool send(uint16_t port, uint8_t value) {
        if (!wait_status(kStatusInputFull, false))
            return false;
        outb(port, value);
        return true;
    }

    Ps2Port source(uint8_t status) {
        return (status & kStatusFromMouse) ? Ps2Port::Mouse : Ps2Port::Keyboard;
    }
}

namespace kernel::input {
    bool ps2_init() {
        if (inb(kStatusPort) == 0xFF)           // nothing answers on this port
            return false;

        // Silence both devices while we change the configuration.
        if (!send(kStatusPort, kCmdDisableKbd) || !send(kStatusPort, kCmdDisableMouse))
            return false;
        ps2_drain();

        if (!send(kStatusPort, kCmdReadConfig) || !wait_status(kStatusOutputFull, true))
            return false;
        uint8_t config = inb(kDataPort);
        config |= kConfigKbdIrq | kConfigMouseIrq | kConfigTranslate;
        config &= ~(kConfigKbdClockOff | kConfigMouseClockOff);
        return send(kStatusPort, kCmdWriteConfig) && send(kDataPort, config) &&
               send(kStatusPort, kCmdEnableKbd) && send(kStatusPort, kCmdEnableMouse);
    }

    bool ps2_command(Ps2Port port, uint8_t command) {
        if (port == Ps2Port::Mouse && !send(kStatusPort, kCmdToMouse))
            return false;
        if (!send(kDataPort, command))
            return false;
        // Data the device sent just before it saw the command may come first.
        uint8_t reply;
        for (int i = 0; i < 16 && ps2_receive(port, &reply); i++)
            if (reply == kAcknowledge)
                return true;
        return false;
    }

    bool ps2_receive(Ps2Port port, uint8_t* value) {
        for (int i = 0; i < 64; i++) {
            if (!wait_status(kStatusOutputFull, true))
                return false;
            bool wanted = source(inb(kStatusPort)) == port;
            *value = inb(kDataPort);
            if (wanted)
                return true;
        }
        return false;
    }

    void ps2_drain() {
        for (int i = 0; i < 64 && (inb(kStatusPort) & kStatusOutputFull); i++) {
            inb(kDataPort);
            io_wait();
        }
    }

    bool ps2_read_irq(Ps2Port port, uint8_t* value) {
        uint8_t status = inb(kStatusPort);
        if (!(status & kStatusOutputFull) || source(status) != port)
            return false;
        *value = inb(kDataPort);
        return true;
    }
}
