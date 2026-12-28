#include "gfx/Graphics.h"
#include "platform.h"
#include "base/cstring.h"
#include "base/utf8.h"

namespace {
    inline int min(int a, int b) { return a < b ? a : b; }
    inline int max(int a, int b) { return a > b ? a : b; }
    inline int abs(int a) { return a < 0 ? -a : a; }
    template <typename T> inline void swap(T& a, T& b) { T t = a; a = b; b = t; }
}

namespace gfx {
    Graphics::Graphics(const Surface& target)
        : m_target(target), m_clip(target.bounds()), m_font(&g_font_terminus16) {
        if (target.format.bpp != 32)
            platform::fatal("gfx: only 32 bpp surfaces are supported");
    }

    // ---- clipping -----------------------------------------------------------

    void Graphics::set_clip(const Rect& r) { m_clip = r.intersect(m_target.bounds()); }
    void Graphics::reset_clip()            { m_clip = m_target.bounds(); }

    // ---- pixels -------------------------------------------------------------

    void Graphics::put_pixel(int x, int y, Color c) { plot(x, y, m_target.pack(c)); }

    Color Graphics::get_pixel(int x, int y) const {
        if (!m_target.bounds().contains(x, y))
            return colors::Black;
        return m_target.unpack(m_target.row(y)[x]);
    }

    // ---- spans and rectangles -----------------------------------------------

    void Graphics::span(int x0, int x1, int y, uint32_t px) {
        if (y < m_clip.y || y >= m_clip.bottom())
            return;
        if (x0 > x1)
            swap(x0, x1);
        x0 = max(x0, m_clip.x);
        x1 = min(x1, m_clip.right() - 1);
        uint32_t* p = m_target.row(y);
        for (int x = x0; x <= x1; x++)
            p[x] = px;
    }

    void Graphics::fill_rect(const Rect& r, Color c) {
        Rect a = r.intersect(m_clip);
        uint32_t px = m_target.pack(c);
        for (int y = a.y; y < a.bottom(); y++) {
            uint32_t* p = m_target.row(y);
            for (int x = a.x; x < a.right(); x++)
                p[x] = px;
        }
    }

    void Graphics::clear(Color c) { fill_rect(m_target.bounds(), c); }

    void Graphics::draw_hline(int x, int y, int length, Color c) {
        if (length > 0)
            span(x, x + length - 1, y, m_target.pack(c));
    }

    void Graphics::draw_vline(int x, int y, int length, Color c) {
        fill_rect({ x, y, 1, length }, c);
    }

    void Graphics::draw_rect(const Rect& r, Color c) {
        if (r.empty())
            return;
        draw_hline(r.x, r.y, r.w, c);
        draw_hline(r.x, r.bottom() - 1, r.w, c);
        draw_vline(r.x, r.y, r.h, c);
        draw_vline(r.right() - 1, r.y, r.h, c);
    }

    void Graphics::fill_gradient(const Rect& r, Color from, Color to, bool horizontal) {
        int steps = horizontal ? r.w : r.h;
        for (int i = 0; i < steps; i++) {
            Color c = Color::lerp(from, to, steps > 1 ? (uint8_t)(i * 255 / (steps - 1)) : 0);
            if (horizontal)
                draw_vline(r.x + i, r.y, r.h, c);
            else
                draw_hline(r.x, r.y + i, r.w, c);
        }
    }

    void Graphics::draw_bevel(const Rect& r, bool raised) {
        // outer ring, then inner ring: top-left colour, bottom-right colour
        Color outer_tl = raised ? colors::Highlight  : colors::Shadow;
        Color outer_br = raised ? colors::DarkShadow : colors::Highlight;
        Color inner_tl = raised ? colors::Light      : colors::DarkShadow;
        Color inner_br = raised ? colors::Shadow     : colors::Light;

        Rect o = r, i = r.inset(1);
        draw_hline(o.x, o.y, o.w - 1, outer_tl);
        draw_vline(o.x, o.y, o.h - 1, outer_tl);
        draw_hline(o.x, o.bottom() - 1, o.w, outer_br);
        draw_vline(o.right() - 1, o.y, o.h, outer_br);

        draw_hline(i.x, i.y, i.w - 1, inner_tl);
        draw_vline(i.x, i.y, i.h - 1, inner_tl);
        draw_hline(i.x, i.bottom() - 1, i.w, inner_br);
        draw_vline(i.right() - 1, i.y, i.h, inner_br);
    }

    // ---- lines --------------------------------------------------------------

    void Graphics::draw_line(int x0, int y0, int x1, int y1, Color c) {
        uint32_t px = m_target.pack(c);
        if (y0 == y1) {
            span(x0, x1, y0, px);
            return;
        }
        // Bresenham, all octants
        int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy;
        for (;;) {
            plot(x0, y0, px);
            if (x0 == x1 && y0 == y1)
                break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    void Graphics::draw_polyline(const Point* pts, int count, Color c, bool closed) {
        for (int i = 0; i + 1 < count; i++)
            draw_line(pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y, c);
        if (closed && count > 2)
            draw_line(pts[count - 1].x, pts[count - 1].y, pts[0].x, pts[0].y, c);
    }

    // ---- circles and ellipses (midpoint algorithm, integer only) ------------

    void Graphics::ellipse(int cx, int cy, int rx, int ry, uint32_t px, bool fill) {
        if (rx < 0 || ry < 0)
            return;
        if (rx == 0 || ry == 0) {   // degenerate: a line
            for (int y = cy - ry; y <= cy + ry; y++)
                span(cx - rx, cx + rx, y, px);
            return;
        }

        auto emit = [&](int x, int y) {
            if (fill) {
                span(cx - x, cx + x, cy + y, px);
                span(cx - x, cx + x, cy - y, px);
            } else {
                plot(cx + x, cy + y, px);
                plot(cx - x, cy + y, px);
                plot(cx + x, cy - y, px);
                plot(cx - x, cy - y, px);
            }
        };

        int64_t rx2 = (int64_t)rx * rx, ry2 = (int64_t)ry * ry;
        int64_t x = 0, y = ry;
        int64_t dx = 0, dy = 2 * rx2 * y;

        // region 1: slope > -1
        int64_t p = ry2 - rx2 * ry + rx2 / 4;
        while (dx < dy) {
            emit((int)x, (int)y);
            x++;
            dx += 2 * ry2;
            if (p < 0) {
                p += ry2 + dx;
            } else {
                y--;
                dy -= 2 * rx2;
                p += ry2 + dx - dy;
            }
        }

        // region 2: slope <= -1
        p = ry2 * (x * x + x) + rx2 * (y - 1) * (y - 1) - rx2 * ry2 + ry2 / 4;
        while (y >= 0) {
            emit((int)x, (int)y);
            y--;
            dy -= 2 * rx2;
            if (p > 0) {
                p += rx2 - dy;
            } else {
                x++;
                dx += 2 * ry2;
                p += rx2 - dy + dx;
            }
        }
    }

    void Graphics::draw_ellipse(int cx, int cy, int rx, int ry, Color c) { ellipse(cx, cy, rx, ry, m_target.pack(c), false); }
    void Graphics::fill_ellipse(int cx, int cy, int rx, int ry, Color c) { ellipse(cx, cy, rx, ry, m_target.pack(c), true); }
    void Graphics::draw_circle(int cx, int cy, int r, Color c)           { ellipse(cx, cy, r, r, m_target.pack(c), false); }
    void Graphics::fill_circle(int cx, int cy, int r, Color c)           { ellipse(cx, cy, r, r, m_target.pack(c), true); }

    // ---- triangles ----------------------------------------------------------

    void Graphics::draw_triangle(Point a, Point b, Point d, Color c) {
        Point pts[3] = { a, b, d };
        draw_polyline(pts, 3, c, true);
    }

    void Graphics::fill_triangle(Point a, Point b, Point d, Color c) {
        // sort by y: a.y <= b.y <= d.y
        if (a.y > b.y) swap(a, b);
        if (b.y > d.y) swap(b, d);
        if (a.y > b.y) swap(a, b);

        uint32_t px = m_target.pack(c);
        if (a.y == d.y) {   // flat: one span
            span(min(a.x, min(b.x, d.x)), max(a.x, max(b.x, d.x)), a.y, px);
            return;
        }

        int y_start = max(a.y, m_clip.y);
        int y_end   = min(d.y, m_clip.bottom() - 1);
        for (int y = y_start; y <= y_end; y++) {
            // long edge a -> d
            int xl = a.x + (int)((int64_t)(d.x - a.x) * (y - a.y) / (d.y - a.y));
            // short edge: a -> b in the upper half, b -> d in the lower half
            int xr;
            if (y < b.y)
                xr = a.x + (int)((int64_t)(b.x - a.x) * (y - a.y) / (b.y - a.y));
            else if (d.y != b.y)
                xr = b.x + (int)((int64_t)(d.x - b.x) * (y - b.y) / (d.y - b.y));
            else
                xr = b.x;
            span(xl, xr, y, px);
        }
        // make sure the outline is exactly covered (spans can be 1px short on steep edges)
        draw_triangle(a, b, d, c);
    }

    // ---- blitting -----------------------------------------------------------

    void Graphics::blit(const Surface& src, int dx, int dy) {
        blit(src, src.bounds(), dx, dy);
    }

    void Graphics::blit(const Surface& src, const Rect& src_rect, int dx, int dy) {
        Rect s = src_rect.intersect(src.bounds());
        // where it lands, clipped, then mapped back into the source
        Rect d = Rect{ dx + (s.x - src_rect.x), dy + (s.y - src_rect.y), s.w, s.h }.intersect(m_clip);
        if (d.empty())
            return;
        int sx = s.x + (d.x - (dx + (s.x - src_rect.x)));
        int sy = s.y + (d.y - (dy + (s.y - src_rect.y)));

        bool same_format = src.format == m_target.format;
        for (int row = 0; row < d.h; row++) {
            uint32_t* out = m_target.row(d.y + row) + d.x;
            const uint32_t* in = src.row(sy + row) + sx;
            if (same_format) {
                __builtin_memmove(out, in, (size_t)d.w * 4);
            } else {
                for (int i = 0; i < d.w; i++)
                    out[i] = m_target.pack(src.unpack(in[i]));
            }
        }
    }

    // ---- text ---------------------------------------------------------------

    void Graphics::glyph(int x, int y, uint32_t code, uint32_t fg, const uint32_t* bg) {
        const Font& f = *m_font;
        if (!Rect{ x, y, f.width, f.height }.intersect(m_clip).w)
            return;
        const uint8_t* rows = f.glyph(code);
        for (int gy = 0; gy < f.height; gy++) {
            const uint8_t* bits = rows + gy * f.row_bytes;
            for (int gx = 0; gx < f.width; gx++) {
                bool on = bits[gx / 8] & (0x80 >> (gx % 8));
                if (on)
                    plot(x + gx, y + gy, fg);
                else if (bg)
                    plot(x + gx, y + gy, *bg);
            }
        }
    }

    void Graphics::text(int x, int y, const char* s, uint32_t fg, const uint32_t* bg) {
        int cx = x;
        size_t length = strlen(s);
        for (size_t i = 0; i < length;) {
            uint32_t code;
            i += utf8_decode(s + i, length - i, &code);
            if (code == '\n') {
                cx = x;
                y += m_font->height;
                continue;
            }
            glyph(cx, y, code, fg, bg);
            cx += m_font->width;
        }
    }

    void Graphics::draw_char(int x, int y, uint32_t code, Color fg) {
        glyph(x, y, code, m_target.pack(fg), nullptr);
    }

    void Graphics::draw_char(int x, int y, uint32_t code, Color fg, Color bg) {
        uint32_t b = m_target.pack(bg);
        glyph(x, y, code, m_target.pack(fg), &b);
    }

    void Graphics::draw_text(int x, int y, const char* s, Color fg) {
        text(x, y, s, m_target.pack(fg), nullptr);
    }

    void Graphics::draw_text(int x, int y, const char* s, Color fg, Color bg) {
        uint32_t b = m_target.pack(bg);
        text(x, y, s, m_target.pack(fg), &b);
    }

    int Graphics::text_width(const char* s) const {
        int widest = 0, cur = 0;
        size_t length = strlen(s);
        for (size_t i = 0; i < length;) {
            uint32_t code;
            i += utf8_decode(s + i, length - i, &code);
            if (code == '\n') {
                cur = 0;
                continue;
            }
            cur++;
            if (cur > widest)
                widest = cur;
        }
        return widest * m_font->width;
    }

    int Graphics::text_height(const char* s) const {
        if (!*s)
            return 0;
        int lines = 1;
        for (; *s; s++)
            if (*s == '\n')
                lines++;
        return lines * m_font->height;
    }
}
