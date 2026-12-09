#include "gfx/kSurface.h"
#include "mm/kHeap.h"

namespace kernel::gfx {
    Bitmap::Bitmap(int width, int height, PixelFormat format) {
        m_surface.width  = width;
        m_surface.height = height;
        m_surface.pitch  = width * ((format.bpp + 7) / 8);
        m_surface.format = format;
        m_surface.pixels = (uint8_t*)mm::kcalloc((uint64_t)m_surface.pitch * height, 1);
        if (!m_surface.pixels)
            m_surface.width = m_surface.height = 0;
    }

    Bitmap::~Bitmap() {
        mm::kfree(m_surface.pixels);
    }
}
