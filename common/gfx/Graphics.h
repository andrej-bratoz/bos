#pragma once
#include "gfx/Color.h"
#include "gfx/Rect.h"
#include "gfx/Surface.h"
#include "gfx/Font.h"

namespace gfx {
    // Draws into a Surface. Every operation is clipped to clip(), which starts
    // as the whole surface. Only 32 bpp surfaces are supported for now.
    //
    //   Graphics g(back_buffer.surface());
    //   g.clear(colors::Desktop);
    //   g.fill_rect({10, 10, 200, 100}, colors::Face);
    //   g.draw_text(20, 20, "Hello", colors::Black);
    class Graphics {
    public:
        explicit Graphics(const Surface& target);

        const Surface& target() const { return m_target; }

        // Clipping (the clip is always kept inside the surface)
        void set_clip(const Rect& r);
        void reset_clip();
        const Rect& clip() const { return m_clip; }

        // Pixels
        void  put_pixel(int x, int y, Color c);
        Color get_pixel(int x, int y) const;        // black if outside

        // Lines and outlines
        void draw_hline(int x, int y, int length, Color c);
        void draw_vline(int x, int y, int length, Color c);
        void draw_line(int x0, int y0, int x1, int y1, Color c);
        void draw_polyline(const Point* points, int count, Color c, bool closed = false);
        void draw_rect(const Rect& r, Color c);
        void draw_circle(int cx, int cy, int radius, Color c);
        void draw_ellipse(int cx, int cy, int rx, int ry, Color c);
        void draw_triangle(Point a, Point b, Point d, Color c);

        // Filled shapes
        void clear(Color c);
        void fill_rect(const Rect& r, Color c);
        void fill_circle(int cx, int cy, int radius, Color c);
        void fill_ellipse(int cx, int cy, int rx, int ry, Color c);
        void fill_triangle(Point a, Point b, Point d, Color c);
        void fill_gradient(const Rect& r, Color from, Color to, bool horizontal);

        // Classic 2px 3D border (buttons, window frames). Doesn't fill the face.
        void draw_bevel(const Rect& r, bool raised);

        // Copy pixels from another surface (converts if pixel formats differ)
        void blit(const Surface& src, int dx, int dy);
        void blit(const Surface& src, const Rect& src_rect, int dx, int dy);

        // Text. Without bg the background stays untouched. '\n' starts a new line.
        void set_font(const Font& f) { m_font = &f; }
        const Font& font() const { return *m_font; }
        // One character, by its Unicode code point. Text is UTF-8.
        void draw_char(int x, int y, uint32_t code, Color fg);
        void draw_char(int x, int y, uint32_t code, Color fg, Color bg);
        void draw_text(int x, int y, const char* s, Color fg);
        void draw_text(int x, int y, const char* s, Color fg, Color bg);
        int  text_width(const char* s) const;       // widest line, in pixels
        int  text_height(const char* s) const;      // number of lines * font height

    private:
        void span(int x0, int x1, int y, uint32_t px);   // filled, inclusive x0..x1, clipped
        void plot(int x, int y, uint32_t px) {
            if (m_clip.contains(x, y))
                m_target.row(y)[x] = px;
        }
        void ellipse(int cx, int cy, int rx, int ry, uint32_t px, bool fill);
        void glyph(int x, int y, uint32_t code, uint32_t fg, const uint32_t* bg);
        void text(int x, int y, const char* s, uint32_t fg, const uint32_t* bg);

        Surface     m_target;
        Rect        m_clip;
        const Font* m_font;
    };
}
