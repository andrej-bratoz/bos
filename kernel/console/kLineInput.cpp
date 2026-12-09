#include "console/kLineInput.h"
#include "console/kConsole.h"
#include "drivers/input/kInput.h"

namespace kernel::console {
    int read_line(char* out, size_t capacity) {
        size_t length = 0;
        for (;;) {
            bos_event e = input::read_key();
            if (e.type == 0)
                return -1;
            bool ctrl = e.modifiers & BOS_MOD_CTRL;
            bool alt  = e.modifiers & BOS_MOD_ALT;
            if (e.key == BOS_KEY_ENTER) {
                putc('\n');
                out[length] = '\0';
                return (int)length;
            }
            if (e.key == BOS_KEY_BACKSPACE && length > 0) {
                length--;
                print("\b \b");
            } else if (e.key == BOS_KEY_CHAR && ctrl && (e.ch == 'c' || e.ch == 'C')) {
                return -1;
            } else if (e.key == BOS_KEY_CHAR && !ctrl && !alt && length + 1 < capacity) {
                out[length++] = e.ch;
                putc(e.ch);
            }
        }
    }
}
