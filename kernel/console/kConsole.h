#pragma once
#include "drivers/video/kFramebuffer.h"
#include "gfx/Color.h"

// Full-screen text console on the framebuffer (the "DOS" screen).
// Not interrupt safe: don't print from interrupt handlers.
namespace kernel::console {
    void init(const Framebuffer& fb);   // needs the heap; clears the screen

    bool ready();                       // init() is done

    int columns();
    int rows();

    // Text is UTF-8: a character can take several putc()s, and appears with the
    // last of its bytes. Understands '\n', '\r', '\b' (moves left one character,
    // erases nothing) and '\t'. Other control characters are left out.
    void putc(char byte);
    __attribute__((format(printf, 1, 2)))
    void print(const char* fmt, ...);

    void fresh_line();                  // newline unless already at the start of a line

    void set_color(gfx::Color fg, gfx::Color bg);   // for text printed from now on
    void clear();
    // Hidden: text is still recorded, but nothing is drawn, because someone
    // else owns the screen. Showing it again repaints everything.
    void set_visible(bool visible);
    void redraw();      // repaint everything, after something else drew on the screen
}
