#include "drivers/video/kFramebuffer.h"

namespace kernel {
    Framebuffer::Framebuffer(void* buffer, uint32_t width, uint32_t height, uint32_t stride, PixelFormat format) :
        m_framebuffer(buffer),
        m_width(width),
        m_height(height),
        m_stride(stride),
        m_format(format) {}

    uint32_t Framebuffer::width() const           { return m_width; }
    uint32_t Framebuffer::height() const          { return m_height; }
    uint32_t Framebuffer::stride() const          { return m_stride; }
    uint32_t Framebuffer::bytes_per_pixel() const { return (m_format.bpp + 7) / 8; }
    uint64_t Framebuffer::size_bytes() const      { return (uint64_t)m_stride * m_height; }
    const PixelFormat& Framebuffer::format() const { return m_format; }
    void* Framebuffer::buffer() const             { return m_framebuffer; }

    gfx::Surface Framebuffer::surface() const {
        return { (uint8_t*)m_framebuffer, (int)m_width, (int)m_height, (int)m_stride, m_format };
    }
}
