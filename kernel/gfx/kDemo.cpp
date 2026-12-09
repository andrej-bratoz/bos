#include "gfx/kDemo.h"
#include "gfx/Graphics.h"
#include "core/kPanic.h"

namespace kernel {
    using namespace gfx;

    void draw_demo(const Framebuffer& fb) {
        Bitmap back(fb.width(), fb.height(), fb.format());
        KERNEL_PANIC_ON(!back.valid(), "no memory for the back buffer");
        Graphics g(back.surface());
        const int W = fb.width(), H = fb.height();

        g.clear(colors::Desktop);

        // window frame + title bar
        Rect win = { 120, 80, 560, 500 };
        g.fill_rect(win, colors::Face);
        g.draw_bevel(win, true);
        Rect title = { win.x + 3, win.y + 3, win.w - 6, 20 };
        g.fill_gradient(title, colors::TitleActive, colors::TitleActive2, true);
        g.draw_text(title.x + 6, title.y + 2, "BinkOS Graphics Test", colors::TitleText);

        // close button
        Rect close = { title.right() - 18, title.y + 2, 16, 16 };
        g.fill_rect(close, colors::Face);
        g.draw_bevel(close, true);
        g.draw_line(close.x + 4, close.y + 4, close.right() - 5, close.bottom() - 5, colors::Black);
        g.draw_line(close.right() - 5, close.y + 4, close.x + 4, close.bottom() - 5, colors::Black);

        // sunken client area, clipped so nothing leaks onto the frame
        Rect client = { win.x + 6, title.bottom() + 4, win.w - 12, win.bottom() - title.bottom() - 10 };
        g.draw_bevel(client, false);
        Rect inner = client.inset(2);
        g.fill_rect(inner, colors::Window);
        g.set_clip(inner);

        const int ox = inner.x, oy = inner.y;
        g.draw_text(ox + 10, oy + 8, "Lines, rects, circles, ellipses, triangles,\n"
                                     "gradients, bevels, blits and Latin-1 text: \xe9\xe8\xfc\xdf\xe7", colors::WindowText);

        for (int i = 0; i <= 10; i++)
            g.draw_line(ox + 10, oy + 50, ox + 10 + i * 14, oy + 190, Color::lerp(colors::Red, colors::Blue, i * 25));

        g.draw_rect({ ox + 170, oy + 50, 80, 60 }, colors::Black);
        g.fill_rect({ ox + 180, oy + 60, 60, 40 }, colors::Green);
        g.draw_circle(ox + 310, oy + 80, 30, colors::Black);
        g.fill_circle(ox + 400, oy + 80, 30, colors::Red);
        g.fill_ellipse(ox + 480, oy + 150, 50, 25, colors::Yellow);
        g.draw_ellipse(ox + 480, oy + 150, 50, 25, colors::Black);
        g.fill_triangle({ ox + 180, oy + 190 }, { ox + 240, oy + 130 }, { ox + 300, oy + 200 }, colors::Magenta);
        g.draw_triangle({ ox + 320, oy + 200 }, { ox + 360, oy + 130 }, { ox + 400, oy + 200 }, colors::Blue);

        // a raised and a pressed button
        Rect ok = { ox + 10, oy + 220, 80, 26 }, cancel = { ox + 100, oy + 220, 80, 26 };
        g.fill_rect(ok, colors::Face);      g.draw_bevel(ok, true);
        g.fill_rect(cancel, colors::Face);  g.draw_bevel(cancel, false);
        g.draw_text(ok.x + (ok.w - g.text_width("OK")) / 2, ok.y + 5, "OK", colors::Black);
        g.draw_text(cancel.x + (cancel.w - g.text_width("Cancel")) / 2 + 1, cancel.y + 6, "Cancel", colors::Black);

        // clipping test: this circle is cut off by the client area
        g.fill_circle(inner.right() - 10, inner.bottom() - 10, 60, colors::Cyan);
        g.reset_clip();

        // taskbar with a start button
        Rect bar = { 0, H - 28, W, 28 };
        g.fill_rect(bar, colors::Face);
        g.draw_hline(0, bar.y, W, colors::Light);
        g.draw_hline(0, bar.y + 1, W, colors::Highlight);
        Rect start = { 2, bar.y + 4, 64, 22 };
        g.draw_bevel(start, true);
        g.draw_text(start.x + 12, start.y + 3, "Start", colors::Black);
        g.draw_text(W - 60, bar.y + 6, "12:00", colors::Black);

        Graphics screen(fb.surface());
        screen.blit(back.surface(), 0, 0);
    }
}
