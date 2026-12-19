#pragma once
#include <stdint.h>

// PS/2 keyboard on IRQ 1. The interrupt handler only queues raw scancodes;
// decoding happens in the caller's context. US layout.
namespace kernel::input {
    enum class Key : uint8_t {
        None,           // unknown key
        Char,           // printable: see KeyEvent::ch
        Enter, Backspace, Tab, Escape,
        Up, Down, Left, Right, Home, End, PageUp, PageDown, Insert, Delete,
        F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
        Shift, Ctrl, Alt, CapsLock, NumLock,
    };

    struct KeyEvent {
        Key  key;
        char ch;            // for Key::Char, with Shift/CapsLock applied; otherwise 0
        bool pressed;       // false = released. Holding a key repeats the press.
        bool shift, ctrl, alt;
    };

    // False if there is no PS/2 controller.
    bool keyboard_init();

    bool     keyboard_poll(KeyEvent* out);  // false if nothing is waiting
    void     keyboard_flush();              // drop everything that is waiting
    KeyEvent keyboard_read();               // sleeps until there is an event

    // Ctrl+C, noticed as soon as the key is pressed, even if nobody reads keys.
    bool interrupt_pending();
    bool take_interrupt();                  // returns it and resets it
}
