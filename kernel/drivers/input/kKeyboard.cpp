#include "drivers/input/kKeyboard.h"
#include "arch/x86_64/kIrq.h"
#include "drivers/input/kInput.h"
#include "drivers/input/kPs2.h"

namespace {
    using namespace kernel;
    using namespace kernel::input;

    constexpr uint8_t kKeyboardIrq    = 1;
    constexpr uint8_t kEnableScanning = 0xF4;

    void on_key_irq() {
        uint8_t code;
        if (ps2_read_irq(Ps2Port::Keyboard, &code))
            push_scancode(code);
    }

    // ---- decoding scancode set 1 --------------------------------------------

    // Numeric keypad, 0x47-0x53: digits with NumLock, navigation without.
    constexpr char kKeypadChars[] = "789-456+1230.";
    constexpr uint16_t kKeypadNav[]   = {
        BOS_KEY_HOME, BOS_KEY_UP, BOS_KEY_PAGE_UP, BOS_KEY_NONE, BOS_KEY_LEFT, BOS_KEY_NONE, BOS_KEY_RIGHT,
        BOS_KEY_NONE, BOS_KEY_END, BOS_KEY_DOWN, BOS_KEY_PAGE_DOWN, BOS_KEY_INSERT, BOS_KEY_DELETE,
    };

    bool g_shift_left, g_shift_right, g_ctrl_left, g_ctrl_right, g_alt_left, g_alt_right, g_altgr;
    bool g_caps, g_num = true;
    bool g_extended;        // the previous byte was the 0xE0 prefix
    int  g_skip;            // bytes left to ignore (Pause sends E1 + 2 bytes, twice)

    Keymap g_keymap;
    bos_event g_pending;    // the second character of the last key
    bool g_has_pending;

    Keymap& keymap() {
        if (!g_keymap.layout())
            g_keymap.load(*kLayouts[0]);
        return g_keymap;
    }

    bool is_modifier(uint16_t key) {
        return key == BOS_KEY_SHIFT || key == BOS_KEY_CTRL || key == BOS_KEY_ALT ||
               key == BOS_KEY_ALT_GR || key == BOS_KEY_CAPS_LOCK || key == BOS_KEY_NUM_LOCK;
    }
}

namespace kernel::input {
    bool keyboard_setup() { return ps2_command(Ps2Port::Keyboard, kEnableScanning); }
    void keyboard_start() { arch::irq_enable(kKeyboardIrq, on_key_irq); }

    bool set_layout(const char* name) {
        const Layout* l = find_layout(name);
        if (!l || !g_keymap.load(*l))
            return false;
        g_altgr = false;
        return true;
    }

    const Layout& layout() { return *keymap().layout(); }

    bool keyboard_pending(bos_event* out) {
        if (!g_has_pending)
            return false;
        *out = g_pending;
        g_has_pending = false;
        return true;
    }

    bool keyboard_decode(uint8_t byte, bos_event* out) {
        if (g_skip) { g_skip--; return false; }
        if (byte == 0xE1) { g_skip = 2; return false; }
        if (byte == 0xE0) { g_extended = true; return false; }

        bool extended = g_extended;
        g_extended = false;
        bool pressed = !(byte & 0x80);
        uint8_t code = byte & 0x7F;

        // Navigation keys may be wrapped in fake shift presses. Not real keys.
        if (extended && (code == 0x2A || code == 0x36))
            return false;

        Keymap& map = keymap();
        uint16_t key = BOS_KEY_NONE;
        uint32_t chars[2] = {};
        int count = 0;
        switch (code) {
        case 0x01: key = BOS_KEY_ESCAPE; break;
        case 0x0E: key = BOS_KEY_BACKSPACE; break;
        case 0x0F: key = BOS_KEY_TAB; break;
        case 0x1C: key = BOS_KEY_ENTER; break;     // extended: keypad Enter
        case 0x1D: key = BOS_KEY_CTRL;  (extended ? g_ctrl_right : g_ctrl_left) = pressed; break;
        case 0x38:
            if (extended && map.has_altgr()) {      // right Alt is AltGr in this layout
                key = BOS_KEY_ALT_GR;
                g_altgr = pressed;
            } else {
                key = BOS_KEY_ALT;
                (extended ? g_alt_right : g_alt_left) = pressed;
            }
            break;
        case 0x2A: key = BOS_KEY_SHIFT; g_shift_left = pressed; break;
        case 0x36: key = BOS_KEY_SHIFT; g_shift_right = pressed; break;
        case 0x3A: key = BOS_KEY_CAPS_LOCK; if (pressed) g_caps = !g_caps; break;
        case 0x45: key = BOS_KEY_NUM_LOCK;  if (pressed) g_num = !g_num; break;
        case 0x57: key = BOS_KEY_F1 + 10; break;
        case 0x58: key = BOS_KEY_F1 + 11; break;
        default:
            if (code >= 0x3B && code <= 0x44) {
                key = BOS_KEY_F1 + (code - 0x3B);
            } else if (code >= 0x47 && code <= 0x53) {
                char pad = kKeypadChars[code - 0x47];
                if (!extended && (g_num || pad == '-' || pad == '+'))
                    chars[count++] = pad;
                else
                    key = kKeypadNav[code - 0x47];
            } else if (code == 0x37 && !extended) {
                chars[count++] = '*';               // keypad; E0 37 is Print Screen
            } else if (code == 0x35 && extended) {
                chars[count++] = '/';               // keypad
            } else if (!extended) {
                // A key of the typing area: the layout says what it is. With Ctrl
                // or Alt it's a shortcut, so no dead keys then; nor when released.
                bool shift = g_shift_left || g_shift_right;
                bool shortcut = g_ctrl_left || g_ctrl_right || g_alt_left || g_alt_right;
                if (pressed && !shortcut)
                    count = map.type(code, shift, g_altgr, g_caps, chars);
                else if (uint32_t c = map.lookup(code, shift, g_altgr && !shortcut, g_caps))
                    chars[count++] = c;
            }
            if (count)
                key = BOS_KEY_CHAR;
        }
        if (pressed && key != BOS_KEY_CHAR && key != BOS_KEY_NONE && !is_modifier(key))
            map.cancel();                           // Enter, an arrow...: a dead key is over

        out->type = pressed ? BOS_EVENT_KEY_DOWN : BOS_EVENT_KEY_UP;
        out->key = key;
        out->codepoint = chars[0];
        out->ch = chars[0] < 0x80 ? (char)chars[0] : 0;
        out->modifiers = ((g_shift_left || g_shift_right) ? BOS_MOD_SHIFT : 0)
                       | ((g_ctrl_left || g_ctrl_right) ? BOS_MOD_CTRL : 0)
                       | ((g_alt_left || g_alt_right) ? BOS_MOD_ALT : 0)
                       | (g_altgr ? BOS_MOD_ALT_GR : 0);
        if (count == 2) {
            g_pending = *out;
            g_pending.codepoint = chars[1];
            g_pending.ch = chars[1] < 0x80 ? (char)chars[1] : 0;
            g_has_pending = true;
        }
        return true;
    }
}
