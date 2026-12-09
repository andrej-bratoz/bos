#pragma once
#include <stdint.h>

namespace kernel {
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

    // Describes the linear framebuffer handed over by the bootloader.
    // It does not draw; see gfx/kGraphics.h for that.
    class Framebuffer {
    public:
        Framebuffer(void* buffer, uint32_t width, uint32_t height, uint32_t stride, PixelFormat format);

        uint32_t width() const;
        uint32_t height() const;
        uint32_t stride() const;            // bytes per row, may be larger than width * bytes_per_pixel()
        uint32_t bytes_per_pixel() const;
        uint64_t size_bytes() const;        // stride * height
        const PixelFormat& format() const;
        void* buffer() const;

    private:
        void*       m_framebuffer;
        uint32_t    m_width;
        uint32_t    m_height;
        uint32_t    m_stride;
        PixelFormat m_format;
    };
}
