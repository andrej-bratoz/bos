#pragma once
#include <stdint.h>

// Keyboard layouts: which character each key types. The keyboard driver only
// says which key was pressed; a Layout turns that into a Unicode character.
//
// A layout is one file in layouts/, plus one line in layouts/list.h. It is
// written as the four rows of the typing area, one UTF-8 string per row and
// layer, left to right, the way the keys look. A space means "nothing in this
// layer" (the space bar is not part of the rows). `make test` checks every
// layout: the number of keys in each row, that the font has every character,
// and that every dead key combines.
//
//   row 0: the key left of 1, then 1 to 0, then the two right of 0    13 keys
//   row 1: Q to the two right of P                                    12 keys
//   row 2: A to the two right of L, then the one left of Enter        12 keys
//          (US keyboards have that one above Enter: there it is \ |)
//   row 3: the one right of left Shift (not on US keyboards), then    11 keys
//          the one right of it (Z, or Y) to the three right of M
namespace kernel::input {
    constexpr int kRows = 4;

    struct Layout {
        const char* name;               // what `keyb` takes: "si"
        const char* description;        // "Slovenian"
        const char* plain[kRows];
        const char* shift[kRows];
        const char* altgr[kRows];       // all null: right Alt is just Alt
        const char* shift_altgr[kRows]; // may be null
        // Characters that are dead keys in this layout: they type nothing, but
        // combine with the next key (´ then e: é). Space after one types the
        // accent itself. Use the accents of tools/make_compose.py.
        const char* dead;
    };

    // Every layout there is, from layouts/list.h.
    extern const Layout* const kLayouts[];
    extern const int kLayoutCount;
    const Layout* find_layout(const char* name);    // null if there is none

    // What a dead key and a letter give: from kCompose.cpp, generated.
    struct Composition {
        uint32_t accent;
        uint32_t letter;
        uint32_t result;
    };
    extern const Composition kCompositions[];
    extern const int kCompositionCount;
    uint32_t compose(uint32_t accent, uint32_t letter);    // 0 if they don't combine

    // Keys are numbered by their PS/2 scancode (set 1, without E0): the typing
    // area is 0x02-0x35 and 0x56.
    constexpr int kPositions = 0x60;

    // A layout ready to type with: what the driver uses.
    class Keymap {
    public:
        // Null if the layout is fine, else what is wrong with it.
        static const char* check(const Layout& layout);

        bool load(const Layout& layout);    // false, and nothing changes, if check() fails
        const Layout* layout() const { return m_layout; }
        bool has_altgr() const { return m_has_altgr; }

        // The character on a key in the layer these modifiers choose, dead or not.
        // 0 if there is none, or it is not a key of the typing area.
        uint32_t lookup(int position, bool shift, bool altgr, bool caps_lock) const;

        // A key press: what it types, 0 to 2 characters (a dead key followed by
        // something it doesn't combine with types both).
        int type(int position, bool shift, bool altgr, bool caps_lock, uint32_t out[2]);

        // Another key was pressed (Enter, an arrow): forget a pending dead key.
        void cancel() { m_dead = 0; }

    private:
        enum { kPlain, kShift, kAltGr, kShiftAltGr, kLayers };
        uint32_t m_keys[kPositions][kLayers] = {};
        bool     m_caps[kPositions] = {};   // Caps Lock acts as Shift: letters only
        const Layout* m_layout = nullptr;
        bool     m_has_altgr = false;
        uint32_t m_dead = 0;                // the accent of a pending dead key
        bool is_dead(uint32_t c) const;
    };
}
