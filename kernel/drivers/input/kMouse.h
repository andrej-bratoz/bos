#pragma once

// PS/2 mouse on IRQ 12, with wheel if it has one. Reports to input::push_mouse().
namespace kernel::input {
    bool mouse_setup();     // after ps2_init(); false if there is no mouse
    void mouse_start();     // let its interrupts in
}
