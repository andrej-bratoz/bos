#pragma once
#include <stdint.h>

// The 8042 PS/2 controller, shared by the keyboard (port 1) and mouse (port 2).
// Only the *_setup functions wait; interrupt handlers just use ps2_read_irq.
namespace kernel::input {
    enum class Ps2Port { Keyboard, Mouse };

    // Enable both ports and their interrupts. False if there is no controller.
    bool ps2_init();

    // Send a byte to a device and wait for its "acknowledge".
    bool ps2_command(Ps2Port port, uint8_t command);
    // Wait for a byte from a device. Bytes from the other one are dropped.
    bool ps2_receive(Ps2Port port, uint8_t* value);
    void ps2_drain();                   // throw away whatever is waiting

    // In an interrupt handler: fetch the byte, if there is one for this port.
    bool ps2_read_irq(Ps2Port port, uint8_t* value);
}
