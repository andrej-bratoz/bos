// Overlapping windows drawn straight to the screen. A starting point for a
// window manager: click to raise, drag the title bar, Tab switches, Esc quits.
#include <bos.h>
#include <stdio.h>
#include <string.h>
#include <gfx/Graphics.h>

using namespace gfx;

struct Window {
    Rect  rect;
    Color color;            // of the client area
};

constexpr int kTitleBottom = 24;    // the title bar ends here, from the top of the window

// Back to front: the last one is on top and active.
static Window windows[] = {
    { { 150, 120, 420, 300 }, colors::Window },
    { { 300, 220, 360, 240 }, Color::hex(0xFFFFE0) },
    { { 620, 160, 300, 200 }, Color::hex(0xE0F0FF) },
};
constexpr int kCount = sizeof(windows) / sizeof(windows[0]);

static void draw_window(Graphics& g, const Window& w, bool active) {
    const Rect& r = w.rect;
    g.fill_rect(r, colors::Black);                  // border
    g.fill_rect(r.inset(1), colors::Face);
    g.fill_rect({ r.x + 4, r.y + 4, r.w - 8, kTitleBottom - 4 },
                active ? colors::TitleActive : colors::TitleInactive);
    g.fill_rect({ r.x + 4, r.y + 28, r.w - 8, r.h - 32 }, w.color);     // client area
}

static void draw_cursor(Graphics& g, int x, int y) {
    for (int i = 0; i < 14; i++) {
        int width = i < 10 ? i + 1 : 14 - i;        // a simple arrow
        g.draw_hline(x, y + i, width, colors::Black);
        g.draw_hline(x + 1, y + i, width - 2, colors::White);
    }
}

// Topmost window under a point, or -1.
static int window_at(int x, int y) {
    for (int i = kCount - 1; i >= 0; i--)
        if (windows[i].rect.contains(x, y))
            return i;
    return -1;
}

static void raise_window(int index) {
    Window w = windows[index];
    memmove(&windows[index], &windows[index + 1], (kCount - 1 - index) * sizeof(Window));
    windows[kCount - 1] = w;
}

int main() {
    bos_framebuffer fb;
    if (map_framebuffer(&fb) != 0) {
        perror("map_framebuffer");
        return 1;
    }
    Graphics screen(Surface::wrap(fb));
    // Frames are drawn here, then copied to the screen when complete.
    Bitmap back(screen.target().width, screen.target().height, screen.target().format);
    if (!back.valid()) {
        perror("back buffer");
        return 1;
    }
    Graphics g(back.surface());
    printf("screen: %ux%u, pitch %u\n", fb.width, fb.height, fb.pitch);     // goes to serial

    bos_event e = {};
    e.x = (int)fb.width / 2;        // where the pointer starts
    e.y = (int)fb.height / 2;
    bool dragging = false;
    int grab_x = 0, grab_y = 0;     // where in the window it was grabbed

    for (;;) {
        g.clear(colors::Desktop);
        for (int i = 0; i < kCount; i++)
            draw_window(g, windows[i], i == kCount - 1);
        draw_cursor(g, e.x, e.y);
        screen.blit(back.surface(), 0, 0);

        // Sleep until something happens, then handle all that is waiting before drawing again.
        for (int wait = -1; get_event(&e, wait) == 1; wait = 0) {
            Window* top = &windows[kCount - 1];
            switch (e.type) {
            case BOS_EVENT_KEY_DOWN:
                if (e.key == BOS_KEY_ESCAPE)
                    return 0;
                if (e.key == BOS_KEY_TAB)
                    raise_window(0);
                break;
            case BOS_EVENT_MOUSE_DOWN: {
                int hit = window_at(e.x, e.y);
                if (e.button != BOS_BUTTON_LEFT || hit < 0)
                    break;
                raise_window(hit);
                dragging = e.y < top->rect.y + kTitleBottom;
                grab_x = e.x - top->rect.x;
                grab_y = e.y - top->rect.y;
                break;
            }
            case BOS_EVENT_MOUSE_UP:
                if (e.button == BOS_BUTTON_LEFT)
                    dragging = false;
                break;
            case BOS_EVENT_MOUSE_MOVE:
                if (dragging) {
                    top->rect.x = e.x - grab_x;
                    top->rect.y = e.y - grab_y;
                }
                break;
            }
        }
    }
}
