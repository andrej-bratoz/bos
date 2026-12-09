#pragma once
#include <stdint.h>

namespace gfx {
    // How a pixel's colour channels are laid out in memory.
    // A channel value is ((c >> (8 - size)) << shift).
    struct PixelFormat {
        uint8_t bpp;
        uint8_t red_size,   red_shift;
        uint8_t green_size, green_shift;
        uint8_t blue_size,  blue_shift;

        bool operator==(const PixelFormat&) const = default;

        // The common 32-bit 0x00RRGGBB layout (what QEMU and most GOP modes give you).
        static constexpr PixelFormat xrgb8888() { return { 32, 8, 16, 8, 8, 8, 0 }; }
    };
}
