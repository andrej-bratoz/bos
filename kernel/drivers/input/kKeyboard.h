#pragma once
#include <stdint.h>
#include <bos/event.h>
#include "drivers/input/kLayout.h"

// PS/2 keyboard on IRQ 1. The driver knows which key was pressed; the layout
// (kLayout.h) says which character that is. Use it through kInput.h.
namespace kernel::input {
    bool keyboard_setup();      // after ps2_init(); false if it doesn't answer
    void keyboard_start();      // let its interrupts in

    // Feed one scancode byte. Returns false if it doesn't complete an event.
    // Fills in type, key, ch, codepoint and modifiers.
    bool keyboard_decode(uint8_t byte, bos_event* out);
    // A key that typed two characters (a dead key that didn't combine) leaves
    // the second here. Ask before decoding the next byte.
    bool keyboard_pending(bos_event* out);

    bool set_layout(const char* name);  // false, and nothing changes, if there is no such layout
    const Layout& layout();             // the one in use: the first in layouts/list.h at first
}
