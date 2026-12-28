// Slovenian, as Windows has it (Croatian is the same). ~ ^ ` type themselves
// at once, which is kinder to programmers; add them to `dead` to make them dead
// keys, as Windows does.
#include "drivers/input/kLayout.h"

namespace kernel::input::layouts {
    extern const Layout si = {
        .name        = "si",
        .description = "Slovenian",
        .plain = {
            "¸1234567890'+",
            "qwertzuiopšđ",
            "asdfghjklčćž",
            "<yxcvbnm,.-",
        },
        .shift = {
            "¨!\"#$%&/()=?*",
            "QWERTZUIOPŠĐ",
            "ASDFGHJKLČĆŽ",
            ">YXCVBNM;:_",
        },
        .altgr = {
            " ~ˇ^˘°˛`˙´˝¨¸",
            "\\|€       ÷×",
            "   []  łŁ ß¤",
            "    @{}§   ",
        },
        .shift_altgr = {},
        .dead        = "¸¨ˇ˘°˛˙´˝",
    };
}
