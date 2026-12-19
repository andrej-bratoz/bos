#pragma once
#include <stdint.h>
#include <bos/event.h>

// Keyboard and mouse input as one stream of events, in the order they happened.
// The drivers' interrupt handlers only queue raw data; it's decoded by whoever
// calls poll(). There is one stream: an event is seen by a single reader.
namespace kernel::input {
    // Set up the PS/2 controller and the devices on it. Needs the timer.
    void init(bool* keyboard, bool* mouse);

    bool poll(bos_event* out);      // false if nothing is waiting
    void sleep_until_input();       // returns at once if something is waiting, and after
                                    // any interrupt (so at least every timer tick)
    bos_event read_key();           // waits for a BOS_EVENT_KEY_DOWN, drops everything else
    void flush();                   // drop everything that is waiting

    // The pointer stays inside 0..width-1, 0..height-1. Also moves it to the centre.
    void set_pointer_area(int width, int height);

    // Ctrl+C, noticed as soon as the key is pressed, even if nobody reads events.
    bool interrupt_pending();
    bool take_interrupt();          // returns it and resets it

    // ---- for the drivers' interrupt handlers ----
    void push_scancode(uint8_t code);
    // Movement since the last call (y grows downwards) and buttons held now.
    void push_mouse(int dx, int dy, int wheel, uint8_t buttons);
    // The same for a device that knows its position: 0..kPositionMax across the screen.
    constexpr int kPositionMax = 0xFFFF;
    void push_mouse_position(int x, int y, int wheel, uint8_t buttons);
}
