// US English: the keyboard most programming examples assume.
#include "drivers/input/kLayout.h"

namespace kernel::input::layouts {
    extern const Layout us = {
        .name        = "us",
        .description = "US English",
        .plain = {
            "`1234567890-=",
            "qwertyuiop[]",
            "asdfghjkl;'\\",
            "\\zxcvbnm,./",
        },
        .shift = {
            "~!@#$%^&*()_+",
            "QWERTYUIOP{}",
            "ASDFGHJKL:\"|",
            "|ZXCVBNM<>?",
        },
        .altgr       = {},          // right Alt is Alt
        .shift_altgr = {},
        .dead        = "",
    };
}
