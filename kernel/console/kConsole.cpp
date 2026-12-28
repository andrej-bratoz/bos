#include "console/kConsole.h"
#include <stdarg.h>
#include "core/kPanic.h"
#include "base/utf8.h"
#include "gfx/Graphics.h"
#include "lib/kStdIO.h"
#include "mm/kHeap.h"

namespace {
    using namespace kernel;
    using gfx::Color;

    struct Cell {
        uint32_t ch = ' ';      // Unicode
        Color fg, bg;
        bool operator==(const Cell&) const = default;
    };

    constexpr int kTabWidth     = 8;
    constexpr int kCursorHeight = 2;

    gfx::Graphics* g_screen;
    Cell* g_cells;              // what is on screen, row by row
    int   g_cols, g_rows;
    int   g_col, g_row;         // cursor, always inside the grid
    bool  g_visible = true;
    utf8_decoder g_decoder;     // text is UTF-8, and a character may come in several putc()s
    Color g_fg = gfx::colors::Face, g_bg = gfx::colors::Black;

    Cell& cell(int col, int row) { return g_cells[row * g_cols + col]; }
    Cell  blank() { return { ' ', g_fg, g_bg }; }

    void draw_cell(int col, int row) {
        if (!g_visible)
            return;
        const gfx::Font& f = g_screen->font();
        const Cell& c = cell(col, row);
        g_screen->draw_char(col * f.width, row * f.height, c.ch, c.fg, c.bg);
    }

    void draw_cursor() {
        if (!g_visible)
            return;
        const gfx::Font& f = g_screen->font();
        g_screen->fill_rect({ g_col * f.width, (g_row + 1) * f.height - kCursorHeight,
                              f.width, kCursorHeight }, g_fg);
    }

    // Moves every line up by one. Compares with what is already on screen and
    // only redraws cells that change: the framebuffer is slow to write and
    // very slow to read, so never copy from it.
    void scroll() {
        for (int row = 0; row < g_rows; row++) {
            for (int col = 0; col < g_cols; col++) {
                Cell next = row + 1 < g_rows ? cell(col, row + 1) : blank();
                if (cell(col, row) == next)
                    continue;
                cell(col, row) = next;
                draw_cell(col, row);
            }
        }
    }

    void new_line() {
        g_col = 0;
        if (g_row + 1 < g_rows)
            g_row++;
        else
            scroll();
    }

    void put_visible(uint32_t c) {
        cell(g_col, g_row) = { c, g_fg, g_bg };
        draw_cell(g_col, g_row);
        if (++g_col == g_cols)
            new_line();
    }

    void put_code(uint32_t c) {
        switch (c) {
        case '\n': new_line(); break;
        case '\r': g_col = 0; break;
        case '\b':
            if (g_col > 0) {
                g_col--;
            } else if (g_row > 0) {     // back over a wrapped line
                g_row--;
                g_col = g_cols - 1;
            }
            break;
        case '\t':
            do put_visible(' '); while (g_col % kTabWidth != 0);
            break;
        default:
            if (c >= 0x20 && c != 0x7F)
                put_visible(c);
            break;
        }
    }
}

namespace kernel::console {
    void init(const Framebuffer& fb) {
        g_screen = new gfx::Graphics(fb.surface());
        KERNEL_PANIC_ON(!g_screen, "no memory for the console");
        g_cols = (int)fb.width() / g_screen->font().width;
        g_rows = (int)fb.height() / g_screen->font().height;
        Cell* cells = (Cell*)mm::kmalloc(sizeof(Cell) * g_cols * g_rows);
        KERNEL_PANIC_ON(!cells, "no memory for the console");
        g_cells = cells;
        clear();
    }

    bool ready()  { return g_cells != nullptr; }
    int columns() { return g_cols; }
    int rows()    { return g_rows; }

    void putc(char byte) {
        uint32_t codes[2];
        int count = utf8_feed(&g_decoder, (unsigned char)byte, codes);
        if (count == 0)
            return;                     // the middle of a character
        draw_cell(g_col, g_row);        // erase the cursor
        for (int i = 0; i < count; i++)
            put_code(codes[i]);
        draw_cursor();
    }

    void print(const char* fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        vformat(putc, fmt, ap);
        va_end(ap);
    }

    void fresh_line() {
        if (g_col != 0)
            putc('\n');
    }

    void set_color(Color fg, Color bg) {
        g_fg = fg;
        g_bg = bg;
    }

    void clear() {
        for (int i = 0; i < g_cols * g_rows; i++)
            g_cells[i] = blank();
        g_col = g_row = 0;
        redraw();
    }

    void set_visible(bool visible) {
        if (visible == g_visible)
            return;
        g_visible = visible;
        redraw();
    }

    void redraw() {
        if (!g_visible)
            return;
        g_screen->clear(g_bg);          // also covers the edges outside the grid
        for (int row = 0; row < g_rows; row++)
            for (int col = 0; col < g_cols; col++)
                if (cell(col, row) != blank())
                    draw_cell(col, row);
        draw_cursor();
    }
}
