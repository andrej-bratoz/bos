#pragma once

// PS/2 mouse on IRQ 12, with wheel if it has one. Reports to kInput.h.
//
// A PS/2 mouse only reports movement. In a virtual machine that makes our pointer
// drift away from the host's, so there we ask the hypervisor for positions instead.
namespace kernel::input {
    bool mouse_setup();     // after ps2_init(); false if there is no mouse
    bool mouse_is_absolute();   // using positions from the hypervisor
    void mouse_start();     // let its interrupts in
}
