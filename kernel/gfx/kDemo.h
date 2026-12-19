#pragma once
#include "drivers/video/kFramebuffer.h"

namespace kernel::gfx {
    // Exercises the drawing API: a small desktop with a window and a taskbar,
    // rendered off-screen and then copied to the framebuffer in one blit.
    void draw_demo(const Framebuffer& fb);
}
