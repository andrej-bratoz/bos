// Overlapping windows drawn straight to the screen. A starting point for a
// window manager: click to raise, drag the title bar, Tab switches, Esc quits.
#include <bos.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int x, y, w, h; } Rect;

typedef struct {
    Rect     rect;
    uint32_t color;         // of the client area
} Window;

#define TITLE_BOTTOM 24     // the title bar ends here, from the top of the window

// Back to front: the last one is on top and active.
static Window windows[] = {
    { { 150, 120, 420, 300 }, 0xFFFFFF },
    { { 300, 220, 360, 240 }, 0xFFFFE0 },
    { { 620, 160, 300, 200 }, 0xE0F0FF },
};
#define COUNT ((int)(sizeof(windows) / sizeof(windows[0])))

static struct bos_framebuffer fb;
static uint32_t* back;      // off-screen copy of the screen, fb.width pixels per row

static uint32_t rgb(uint32_t hex) {
    return ((hex >> 16 & 0xFF) << fb.red_shift) | ((hex >> 8 & 0xFF) << fb.green_shift)
         | ((hex & 0xFF) << fb.blue_shift);
}

static void fill(Rect r, uint32_t hex) {
    int left   = r.x < 0 ? 0 : r.x;
    int top    = r.y < 0 ? 0 : r.y;
    int right  = r.x + r.w > (int)fb.width  ? (int)fb.width  : r.x + r.w;
    int bottom = r.y + r.h > (int)fb.height ? (int)fb.height : r.y + r.h;
    uint32_t color = rgb(hex);
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++)
            back[(size_t)y * fb.width + x] = color;
}

static void draw_window(const Window* w, bool active) {
    Rect r = w->rect;
    fill((Rect){ r.x, r.y, r.w, r.h }, 0x000000);                   // border
    fill((Rect){ r.x + 1, r.y + 1, r.w - 2, r.h - 2 }, 0xC0C0C0);   // face
    fill((Rect){ r.x + 4, r.y + 4, r.w - 8, TITLE_BOTTOM - 4 }, active ? 0x000080 : 0x808080);
    fill((Rect){ r.x + 4, r.y + 28, r.w - 8, r.h - 32 }, w->color); // client area
}

static void draw_cursor(int x, int y) {
    for (int i = 0; i < 14; i++) {
        int width = i < 10 ? i + 1 : 14 - i;            // a simple arrow
        fill((Rect){ x, y + i, width, 1 }, 0x000000);
        fill((Rect){ x + 1, y + i, width - 2, 1 }, 0xFFFFFF);
    }
}

// Topmost window under a point, or -1.
static int window_at(int x, int y) {
    for (int i = COUNT - 1; i >= 0; i--) {
        Rect r = windows[i].rect;
        if (x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h)
            return i;
    }
    return -1;
}

static void raise_window(int index) {
    Window w = windows[index];
    memmove(&windows[index], &windows[index + 1], (COUNT - 1 - index) * sizeof(Window));
    windows[COUNT - 1] = w;
}

// Copies the finished frame to the screen, so half-drawn frames are never visible.
static void present(void) {
    for (uint32_t y = 0; y < fb.height; y++)
        memcpy((char*)fb.pixels + (size_t)y * fb.pitch, back + (size_t)y * fb.width, fb.width * 4);
}

int main(void) {
    if (map_framebuffer(&fb) != 0) {
        perror("map_framebuffer");
        return 1;
    }
    back = malloc((size_t)fb.width * fb.height * 4);
    if (!back) {
        perror("back buffer");
        return 1;
    }
    printf("screen: %ux%u, pitch %u\n", fb.width, fb.height, fb.pitch);     // goes to serial

    struct bos_event e = { .x = (int)fb.width / 2, .y = (int)fb.height / 2 };   // where the pointer starts
    bool dragging = false;
    int grab_x = 0, grab_y = 0;     // where in the window it was grabbed

    for (;;) {
        fill((Rect){ 0, 0, (int)fb.width, (int)fb.height }, 0x008080);      // desktop
        for (int i = 0; i < COUNT; i++)
            draw_window(&windows[i], i == COUNT - 1);
        draw_cursor(e.x, e.y);
        present();

        // Sleep until something happens, then handle all that is waiting before drawing again.
        for (int wait = -1; get_event(&e, wait) == 1; wait = 0) {
            Window* top = &windows[COUNT - 1];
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
                dragging = e.y < top->rect.y + TITLE_BOTTOM;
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
