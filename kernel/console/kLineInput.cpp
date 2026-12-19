#include "console/kLineInput.h"
#include "console/kConsole.h"
#include "drivers/input/kKeyboard.h"

namespace kernel::console {
    int read_line(char* out, size_t capacity) {
        size_t length = 0;
        for (;;) {
            input::KeyEvent e = input::keyboard_read();
            if (!e.pressed)
                continue;
            if (e.key == input::Key::Enter) {
                putc('\n');
                out[length] = '\0';
                return (int)length;
            }
            if (e.key == input::Key::Backspace && length > 0) {
                length--;
                print("\b \b");
            } else if (e.key == input::Key::Char && e.ctrl && (e.ch == 'c' || e.ch == 'C')) {
                return -1;
            } else if (e.key == input::Key::Char && !e.ctrl && !e.alt && length + 1 < capacity) {
                out[length++] = e.ch;
                putc(e.ch);
            }
        }
    }
}
