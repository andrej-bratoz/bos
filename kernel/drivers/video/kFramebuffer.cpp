#include "kFramebuffer.h"

namespace kernel {
    Framebuffer::Framebuffer(void* fb, int w, int h, int s, int bpp) : 
        m_framebuffer(fb),
        m_width(w),
        m_height(h),
        m_stride(s),
        m_bpp(bpp) {}
    int Framebuffer::width() const { return m_width; }
    int Framebuffer::height() const { return m_height; }
    int Framebuffer::stride() const { return m_stride; }
    void* Framebuffer::buffer() const { return m_framebuffer; }
}

