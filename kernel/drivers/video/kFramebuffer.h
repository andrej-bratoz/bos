#pragma once

namespace kernel {
    struct Framebuffer {
        Framebuffer(void *fb, int width, int height, int stride, int bpp);
        int width() const;
        int height() const; 
        int stride() const;
        void* buffer() const;
        private:
        void* m_framebuffer;
        int m_width; 
        int m_height;
        int m_stride;
        int m_bpp;
    };
}