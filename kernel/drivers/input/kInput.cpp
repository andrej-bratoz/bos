#include "drivers/input/kInput.h"
#include "arch/x86_64/kCpu.h"
#include "drivers/input/kKeyboard.h"
#include "drivers/input/kMouse.h"
#include "drivers/input/kPs2.h"

namespace {
    using namespace kernel;

    // ---- queue: filled by IRQ handlers, emptied by poll() ---------------------

    struct RawInput {
        bool    is_mouse;
        uint8_t scancode;       // keyboard
        uint8_t buttons;        // mouse: held after this entry
        bool    plain_move;     // mouse: no button changed and no wheel
        bool    absolute;       // mouse: x, y are a position (0..kPositionMax), not a movement
        int     x, y, wheel;
    };

    constexpr uint32_t kQueueSize = 256;        // power of two
    RawInput g_queue[kQueueSize];
    uint32_t g_head, g_tail;                    // next write, next read
    uint8_t  g_queued_buttons;                  // in the newest mouse data

    volatile bool g_interrupt;                  // Ctrl+C was pressed
    bool g_irq_ctrl;                            // Ctrl is down, as seen by the IRQ

    // Only called from IRQ handlers, which can't interrupt each other.
    void push(const RawInput& raw) {
        if (g_head - g_tail == kQueueSize)
            return;                             // full: drop it
        g_queue[g_head % kQueueSize] = raw;
        g_head++;
    }

    bool pop(RawInput* out) {
        arch::InterruptsOff guard;              // push_mouse may be changing the newest entry
        if (g_head == g_tail)
            return false;
        *out = g_queue[g_tail % kQueueSize];
        g_tail++;
        return true;
    }

    void push_mouse_entry(RawInput raw) {
        raw.is_mouse = true;
        raw.plain_move = raw.buttons == g_queued_buttons && raw.wheel == 0;
        g_queued_buttons = raw.buttons;
        // Merge movement into the newest entry if that is only movement too. So a
        // program that doesn't read events can't get its queue flooded, and a
        // slow one doesn't lag behind the pointer.
        if (raw.plain_move && g_head != g_tail) {
            RawInput& newest = g_queue[(g_head - 1) % kQueueSize];
            if (newest.is_mouse && newest.plain_move && newest.absolute == raw.absolute) {
                newest.x = raw.absolute ? raw.x : newest.x + raw.x;
                newest.y = raw.absolute ? raw.y : newest.y + raw.y;
                return;
            }
        }
        push(raw);
    }

    // ---- decoder state, used only by poll() ------------------------------------

    int      g_width = 1, g_height = 1;
    int      g_x, g_y;
    uint8_t  g_buttons;
    RawInput g_mouse;                           // what is left to report of one entry
    bool     g_moved = true;                    // its position has been handled

    int clamp(int v, int max) { return v < 0 ? 0 : v > max ? max : v; }

    // One raw entry can hold several events: movement, then buttons, then wheel.
    bool next_mouse_event(bos_event* e) {
        if (!g_moved) {
            g_moved = true;
            int x = g_mouse.x, y = g_mouse.y;
            if (g_mouse.absolute) {
                x = (x * (g_width - 1) + input::kPositionMax / 2) / input::kPositionMax;
                y = (y * (g_height - 1) + input::kPositionMax / 2) / input::kPositionMax;
            } else {
                x += g_x;
                y += g_y;
            }
            x = clamp(x, g_width - 1);
            y = clamp(y, g_height - 1);
            if (x != g_x || y != g_y) {         // not just pushing against the edge
                g_x = x;
                g_y = y;
                e->type = BOS_EVENT_MOUSE_MOVE;
                return true;
            }
        }
        if (uint8_t changed = g_buttons ^ g_mouse.buttons) {
            e->button = changed & -changed;     // lowest set bit: one button at a time
            g_buttons ^= e->button;
            e->type = (g_buttons & e->button) ? BOS_EVENT_MOUSE_DOWN : BOS_EVENT_MOUSE_UP;
            return true;
        }
        if (g_mouse.wheel) {
            e->wheel = (int8_t)g_mouse.wheel;
            g_mouse.wheel = 0;
            e->type = BOS_EVENT_MOUSE_WHEEL;
            return true;
        }
        return false;
    }
}

namespace kernel::input {
    void init(bool* keyboard, bool* mouse) {
        *keyboard = *mouse = false;
        if (!ps2_init())
            return;
        // Set up both by polling before any of their interrupts can arrive.
        *keyboard = keyboard_setup();
        *mouse = mouse_setup();
        if (*keyboard) keyboard_start();
        if (*mouse)    mouse_start();
    }

    bool poll(bos_event* out) {
        for (;;) {
            *out = {};
            bool found = next_mouse_event(out);
            if (!found) {
                RawInput raw;
                if (!pop(&raw))
                    return false;
                if (raw.is_mouse) {
                    g_mouse = raw;
                    g_moved = false;
                } else {
                    found = keyboard_decode(raw.scancode, out);
                }
            }
            if (found) {
                out->x = g_x;
                out->y = g_y;
                out->buttons = g_buttons;
                return true;
            }
        }
    }

    void sleep_until_input() {
        // Input arriving between the check and hlt must not be slept through.
        // sti takes effect only after the next instruction, so "sti; hlt"
        // can't be split by an interrupt.
        __asm__ volatile ("cli");
        if (g_head == g_tail)
            __asm__ volatile ("sti; hlt" : : : "memory");
        else
            __asm__ volatile ("sti" : : : "memory");
    }

    bos_event read_key() {
        bos_event e;
        for (;;) {
            while (poll(&e))
                if (e.type == BOS_EVENT_KEY_DOWN)
                    return e;
            sleep_until_input();
        }
    }

    void flush() {
        bos_event e;
        while (poll(&e))        // decode them, to keep track of Shift, buttons etc.
            ;
    }

    void set_pointer_area(int width, int height) {
        g_width = width;
        g_height = height;
        g_x = width / 2;
        g_y = height / 2;
    }

    bool interrupt_pending() { return g_interrupt; }

    bool take_interrupt() {
        bool was = g_interrupt;
        g_interrupt = false;
        return was;
    }

    void push_scancode(uint8_t code) {
        if ((code & 0x7F) == 0x1D)              // Ctrl, left or right
            g_irq_ctrl = !(code & 0x80);
        else if (code == 0x2E && g_irq_ctrl)    // C
            g_interrupt = true;

        RawInput raw = {};
        raw.scancode = code;
        push(raw);
    }

    void push_mouse(int dx, int dy, int wheel, uint8_t buttons) {
        RawInput raw = {};
        raw.buttons = buttons;
        raw.x = dx;
        raw.y = dy;
        raw.wheel = wheel;
        push_mouse_entry(raw);
    }

    void push_mouse_position(int x, int y, int wheel, uint8_t buttons) {
        RawInput raw = {};
        raw.absolute = true;
        raw.buttons = buttons;
        raw.x = x;
        raw.y = y;
        raw.wheel = wheel;
        push_mouse_entry(raw);
    }
}
