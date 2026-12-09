#pragma once
#include <stdint.h>

namespace kernel::gfx {
    // Monospaced bitmap font with 256 glyphs indexed by Latin-1 code point.
    // Each glyph is `height` rows of `row_bytes` bytes, MSB = leftmost pixel.
    struct Font {
        int width;
        int height;
        int row_bytes;
        const uint8_t* glyphs;

        const uint8_t* glyph(unsigned char c) const { return glyphs + c * height * row_bytes; }
    };

    extern const Font g_font_terminus16;   // 8x16
}
