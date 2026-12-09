#include "gfx/Surface.h"
#include "platform.h"

namespace gfx {
    Bitmap::Bitmap(int width, int height, PixelFormat format) {
        m_surface.width  = width;
        m_surface.height = height;
        m_surface.pitch  = width * ((format.bpp + 7) / 8);
        m_surface.format = format;
        m_surface.pixels = (uint8_t*)platform::alloc_zeroed((size_t)m_surface.pitch * height);
        if (!m_surface.pixels)
            m_surface.width = m_surface.height = 0;
    }

    Bitmap::~Bitmap() {
        platform::free(m_surface.pixels);
    }
}
