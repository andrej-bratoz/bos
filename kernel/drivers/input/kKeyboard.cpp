#include "drivers/input/kKeyboard.h"
#include "arch/x86_64/io.h"
#include "arch/x86_64/kIrq.h"

namespace {
    using namespace kernel::input;

    // ---- the 8042 PS/2 controller ------------------------------------------

    constexpr uint16_t kDataPort   = 0x60;
    constexpr uint16_t kStatusPort = 0x64;      // read: status, write: command

    constexpr uint8_t kStatusOutputFull = 0x01; // a byte is waiting for us
    constexpr uint8_t kStatusInputFull  = 0x02; // the controller hasn't taken our last byte

    constexpr uint8_t kCmdReadConfig   = 0x20;
    constexpr uint8_t kCmdWriteConfig  = 0x60;
    constexpr uint8_t kCmdDisableMouse = 0xA7;
    constexpr uint8_t kCmdDisableKbd   = 0xAD;
    constexpr uint8_t kCmdEnableKbd    = 0xAE;

    constexpr uint8_t kConfigKbdIrq      = 0x01;
    constexpr uint8_t kConfigMouseIrq    = 0x02;
    constexpr uint8_t kConfigKbdClockOff = 0x10;
    constexpr uint8_t kConfigTranslate   = 0x40; // convert scancode set 2 to set 1

    constexpr uint8_t kKbdEnableScanning = 0xF4;
    constexpr uint8_t kKeyboardIrq       = 1;

    constexpr int kSpinLimit = 100000;          // ~100 ms with io_wait()

    bool wait_status(uint8_t bit, bool set) {
        for (int i = 0; i < kSpinLimit; i++) {
            if (((inb(kStatusPort) & bit) != 0) == set)
                return true;
            io_wait();
        }
        return false;
    }

    bool send(uint16_t port, uint8_t value) {
        if (!wait_status(kStatusInputFull, false))
            return false;
        outb(port, value);
        return true;
    }

    bool receive(uint8_t* value) {
        if (!wait_status(kStatusOutputFull, true))
            return false;
        *value = inb(kDataPort);
        return true;
    }

    void drain() {
        for (int i = 0; i < 64 && (inb(kStatusPort) & kStatusOutputFull); i++) {
            inb(kDataPort);
            io_wait();
        }
    }

    // ---- scancode queue: filled by the IRQ, emptied by keyboard_poll() ------
    // One producer and one consumer, each writing only its own index, so no lock.

    constexpr uint32_t kQueueSize = 256;        // power of two
    uint8_t  g_queue[kQueueSize];
    uint32_t g_head;                            // next write, IRQ only
    uint32_t g_tail;                            // next read, consumer only

    volatile bool g_interrupt;                  // Ctrl+C was pressed
    bool g_irq_ctrl;                            // Ctrl is down, as seen by the IRQ

    void watch_for_interrupt(uint8_t code) {
        if ((code & 0x7F) == 0x1D)              // Ctrl, left or right
            g_irq_ctrl = !(code & 0x80);
        else if (code == 0x2E && g_irq_ctrl)    // C
            g_interrupt = true;
    }

    void on_key_irq() {
        if (!(inb(kStatusPort) & kStatusOutputFull))
            return;
        uint8_t code = inb(kDataPort);          // must be read, or no more IRQs come
        watch_for_interrupt(code);
        uint32_t head = g_head;
        if (head - __atomic_load_n(&g_tail, __ATOMIC_ACQUIRE) == kQueueSize)
            return;                             // full: drop the key
        g_queue[head % kQueueSize] = code;
        __atomic_store_n(&g_head, head + 1, __ATOMIC_RELEASE);
    }

    bool queue_empty() {
        return __atomic_load_n(&g_head, __ATOMIC_ACQUIRE) == g_tail;
    }

    uint8_t queue_pop() {
        uint8_t code = g_queue[g_tail % kQueueSize];
        __atomic_store_n(&g_tail, g_tail + 1, __ATOMIC_RELEASE);
        return code;
    }

    // ---- decoding scancode set 1 --------------------------------------------

    // Indexed by scancode, 0x00-0x39. 0 = not a printable key.
    constexpr char kPlain[]   = "\0\0" "1234567890-=" "\0\0" "qwertyuiop[]" "\0\0"
                                "asdfghjkl;'`" "\0" "\\zxcvbnm,./" "\0*\0 ";
    constexpr char kShifted[] = "\0\0" "!@#$%^&*()_+" "\0\0" "QWERTYUIOP{}" "\0\0"
                                "ASDFGHJKL:\"~" "\0" "|ZXCVBNM<>?" "\0*\0 ";
    static_assert(sizeof(kPlain) == 0x3A + 1 && sizeof(kShifted) == sizeof(kPlain));

    // Numeric keypad, 0x47-0x53: digits with NumLock, navigation without.
    constexpr char kKeypadChars[] = "789-456+1230.";
    constexpr Key  kKeypadNav[]   = {
        Key::Home, Key::Up, Key::PageUp, Key::None, Key::Left, Key::None, Key::Right,
        Key::None, Key::End, Key::Down, Key::PageDown, Key::Insert, Key::Delete,
    };

    bool g_shift_left, g_shift_right, g_ctrl_left, g_ctrl_right, g_alt_left, g_alt_right;
    bool g_caps, g_num = true;
    bool g_extended;        // the previous byte was the 0xE0 prefix
    int  g_skip;            // bytes left to ignore (Pause sends E1 + 2 bytes, twice)

    // Returns false if `byte` doesn't complete an event.
    bool decode(uint8_t byte, KeyEvent* out) {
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

        Key key = Key::None;
        char ch = 0;
        switch (code) {
        case 0x01: key = Key::Escape; break;
        case 0x0E: key = Key::Backspace; break;
        case 0x0F: key = Key::Tab; break;
        case 0x1C: key = Key::Enter; break;     // extended: keypad Enter
        case 0x1D: key = Key::Ctrl;  (extended ? g_ctrl_right : g_ctrl_left) = pressed; break;
        case 0x38: key = Key::Alt;   (extended ? g_alt_right : g_alt_left) = pressed; break;
        case 0x2A: key = Key::Shift; g_shift_left = pressed; break;
        case 0x36: key = Key::Shift; g_shift_right = pressed; break;
        case 0x3A: key = Key::CapsLock; if (pressed) g_caps = !g_caps; break;
        case 0x45: key = Key::NumLock;  if (pressed) g_num = !g_num; break;
        case 0x57: key = Key::F11; break;
        case 0x58: key = Key::F12; break;
        default:
            if (code >= 0x3B && code <= 0x44) {
                key = (Key)((int)Key::F1 + (code - 0x3B));
            } else if (code >= 0x47 && code <= 0x53) {
                char pad = kKeypadChars[code - 0x47];
                if (!extended && (g_num || pad == '-' || pad == '+'))
                    ch = pad;
                else
                    key = kKeypadNav[code - 0x47];
            } else if (code == 0x56 && !extended) {
                // the extra key next to left Shift on ISO keyboards
                ch = (g_shift_left || g_shift_right) ? '|' : '\\';
            } else if (code < 0x3A && (!extended || code == 0x35)) {    // E0 35: keypad '/'
                bool shift = !extended && (g_shift_left || g_shift_right);
                char plain = kPlain[code];
                if (g_caps && plain >= 'a' && plain <= 'z')
                    shift = !shift;
                ch = shift ? kShifted[code] : plain;
            }
            if (ch)
                key = Key::Char;
        }

        *out = { key, ch, pressed, g_shift_left || g_shift_right,
                 g_ctrl_left || g_ctrl_right, g_alt_left || g_alt_right };
        return true;
    }
}

namespace kernel::input {
    bool keyboard_init() {
        if (inb(kStatusPort) == 0xFF)           // nothing answers on this port
            return false;

        // Silence both devices while we change the configuration.
        if (!send(kStatusPort, kCmdDisableKbd) || !send(kStatusPort, kCmdDisableMouse))
            return false;
        drain();

        uint8_t config;
        if (!send(kStatusPort, kCmdReadConfig) || !receive(&config))
            return false;
        config |= kConfigKbdIrq | kConfigTranslate;
        config &= ~(kConfigMouseIrq | kConfigKbdClockOff);
        if (!send(kStatusPort, kCmdWriteConfig) || !send(kDataPort, config) ||
            !send(kStatusPort, kCmdEnableKbd))
            return false;

        // Tell the keyboard itself to report keys, and swallow its ACK.
        uint8_t ack;
        if (!send(kDataPort, kKbdEnableScanning) || !receive(&ack))
            return false;
        drain();

        arch::irq_enable(kKeyboardIrq, on_key_irq);
        return true;
    }

    bool keyboard_poll(KeyEvent* out) {
        while (!queue_empty())
            if (decode(queue_pop(), out))
                return true;
        return false;
    }

    void keyboard_flush() {
        KeyEvent event;
        while (keyboard_poll(&event))           // decode them, to keep track of Shift etc.
            ;
    }

    bool interrupt_pending() { return g_interrupt; }

    bool take_interrupt() {
        bool was = g_interrupt;
        g_interrupt = false;
        return was;
    }

    KeyEvent keyboard_read() {
        KeyEvent event;
        while (!keyboard_poll(&event)) {
            // A key arriving between the check and hlt must not be slept through.
            // sti takes effect only after the next instruction, so "sti; hlt"
            // can't be split by an interrupt.
            __asm__ volatile ("cli");
            if (queue_empty())
                __asm__ volatile ("sti; hlt");
            else
                __asm__ volatile ("sti");
        }
        return event;
    }
}
