#pragma once
#include <stdint.h>
#include <bos/event.h>

// PS/2 keyboard on IRQ 1, US layout. Use it through kInput.h.
namespace kernel::input {
    bool keyboard_setup();      // after ps2_init(); false if it doesn't answer
    void keyboard_start();      // let its interrupts in

    // Feed one scancode byte. Returns false if it doesn't complete an event.
    // Fills in type, key, ch and modifiers.
    bool keyboard_decode(uint8_t byte, bos_event* out);
}
