#pragma once
#include <stdint.h>
#include <bos/framebuffer.h>
#include "gfx/Color.h"
#include "gfx/PixelFormat.h"
#include "gfx/Rect.h"

namespace gfx {
    // A non-owning view of a block of pixels: the screen, an off-screen
    // Bitmap, and later a window's client area.
    struct Surface {
        uint8_t*    pixels = nullptr;
        int         width  = 0;
        int         height = 0;
        int         pitch  = 0;     // bytes per row
        PixelFormat format = PixelFormat::xrgb8888();

        Rect bounds() const { return { 0, 0, width, height }; }
        uint32_t* row(int y) const { return (uint32_t*)(pixels + (int64_t)y * pitch); }

        uint32_t pack(Color c) const {
            return ((uint32_t)(c.r >> (8 - format.red_size))   << format.red_shift)
                 | ((uint32_t)(c.g >> (8 - format.green_size)) << format.green_shift)
                 | ((uint32_t)(c.b >> (8 - format.blue_size))  << format.blue_shift);
        }

        Color unpack(uint32_t v) const {
            auto ch = [](uint32_t v, uint8_t size, uint8_t shift) -> uint8_t {
                uint32_t x = (v >> shift) & ((1u << size) - 1);
                return (uint8_t)(x << (8 - size));
            };
            return Color(ch(v, format.red_size, format.red_shift),
                         ch(v, format.green_size, format.green_shift),
                         ch(v, format.blue_size, format.blue_shift));
        }

        // The screen as a program gets it from map_framebuffer().
        // In the kernel, use Framebuffer::surface().
        static Surface wrap(const bos_framebuffer& fb) {
            return { (uint8_t*)fb.pixels, (int)fb.width, (int)fb.height, (int)fb.pitch,
                     { 32, 8, fb.red_shift, 8, fb.green_shift, 8, fb.blue_shift } };
        }
    };

    // An off-screen surface that owns its pixels (on the heap).
    // Use it as a back buffer, then blit it to the screen in one go.
    class Bitmap {
    public:
        Bitmap(int width, int height, PixelFormat format = PixelFormat::xrgb8888());
        ~Bitmap();
        Bitmap(const Bitmap&) = delete;
        Bitmap& operator=(const Bitmap&) = delete;

        bool valid() const { return m_surface.pixels != nullptr; }
        const Surface& surface() const { return m_surface; }

    private:
        Surface m_surface;
    };
}
