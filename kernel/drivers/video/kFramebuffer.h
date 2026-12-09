#pragma once
#include <stdint.h>
#include "gfx/Surface.h"

namespace kernel {
    using gfx::PixelFormat;

    // Describes the linear framebuffer handed over by the bootloader.
    // It does not draw; see gfx/Graphics.h for that.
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
        gfx::Surface surface() const;       // for drawing on it with gfx::Graphics

    private:
        void*       m_framebuffer;
        uint32_t    m_width;
        uint32_t    m_height;
        uint32_t    m_stride;
        PixelFormat m_format;
    };
}
