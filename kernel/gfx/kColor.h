#pragma once
#include <stdint.h>

namespace kernel::gfx {
    struct Color {
        uint8_t r = 0, g = 0, b = 0;

        constexpr Color() = default;
        constexpr Color(uint8_t r, uint8_t g, uint8_t b) : r(r), g(g), b(b) {}

        // Color::hex(0xRRGGBB)
        static constexpr Color hex(uint32_t rgb) {
            return Color((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
        }

        // Linear mix: t = 0 gives a, t = 255 gives b.
        static constexpr Color lerp(Color a, Color b, uint8_t t) {
            return Color(a.r + ((b.r - a.r) * t) / 255,
                         a.g + ((b.g - a.g) * t) / 255,
                         a.b + ((b.b - a.b) * t) / 255);
        }

        constexpr bool operator==(const Color&) const = default;
    };

    namespace colors {
        constexpr Color Black   = Color::hex(0x000000);
        constexpr Color White   = Color::hex(0xFFFFFF);
        constexpr Color Red     = Color::hex(0xFF0000);
        constexpr Color Green   = Color::hex(0x00FF00);
        constexpr Color Blue    = Color::hex(0x0000FF);
        constexpr Color Yellow  = Color::hex(0xFFFF00);
        constexpr Color Cyan    = Color::hex(0x00FFFF);
        constexpr Color Magenta = Color::hex(0xFF00FF);
        constexpr Color Gray    = Color::hex(0x808080);

        // Classic "3D" UI palette
        constexpr Color Desktop        = Color::hex(0x008080);
        constexpr Color Face           = Color::hex(0xC0C0C0);
        constexpr Color Light          = Color::hex(0xDFDFDF);
        constexpr Color Highlight      = Color::hex(0xFFFFFF);
        constexpr Color Shadow         = Color::hex(0x808080);
        constexpr Color DarkShadow     = Color::hex(0x000000);
        constexpr Color TitleActive    = Color::hex(0x000080);
        constexpr Color TitleActive2   = Color::hex(0x1084D0);   // gradient end
        constexpr Color TitleInactive  = Color::hex(0x808080);
        constexpr Color TitleText      = Color::hex(0xFFFFFF);
        constexpr Color Window         = Color::hex(0xFFFFFF);
        constexpr Color WindowText     = Color::hex(0x000000);
    }
}
