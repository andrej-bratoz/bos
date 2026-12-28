#pragma once
#include <stddef.h>

namespace kernel::console {
    // Read a line from the keyboard with echo and backspace. Stores it as UTF-8,
    // without the newline, terminated. Returns its length, or -1 if Ctrl+C was pressed
    // or the process is being killed.
    int read_line(char* out, size_t capacity);
}
