// drivers/input/kLayout: what keys type. The first tests run on every layout in
// layouts/list.h, so a new layout is checked without writing a test for it.
#include "test.h"
#include "drivers/input/kLayout.h"
#include "gfx/Font.h"
#include "base/utf8.h"
#include <set>
#include <string>

using namespace kernel::input;

namespace {
    // Scancodes of some keys (set 1), by their place on a US keyboard.
    constexpr int kQ = 0x10, kW = 0x11, kE = 0x12, kY = 0x15, kZ = 0x2C, kA = 0x1E,
                  kS = 0x1F, kC = 0x2E, kV = 0x2F, kL = 0x26, k1 = 0x02, k2 = 0x03,
                  k9 = 0x0A, kGrave = 0x29, kRightOfL = 0x27, kRightOfP = 0x1A,
                  kRightOfPP = 0x1B, kLeftOfEnter = 0x2B, kSpace = 0x39;

    Keymap load(const char* name) {
        const Layout* l = find_layout(name);
        REQUIRE(l != nullptr);
        Keymap k;
        REQUIRE(k.load(*l));
        return k;
    }

    // Types the keys, each a press without modifiers unless given, and returns the text.
    struct Press {
        int key;
        bool shift = false, altgr = false, caps = false;
    };
    std::string type(Keymap& k, std::initializer_list<Press> presses) {
        std::string text;
        for (const Press& p : presses) {
            uint32_t out[2];
            int n = k.type(p.key, p.shift, p.altgr, p.caps, out);
            for (int i = 0; i < n; i++) {
                char bytes[UTF8_MAX_BYTES];
                text.append(bytes, utf8_encode(out[i], bytes));
            }
        }
        return text;
    }
}

TEST(every_layout_is_well_formed_and_has_a_unique_name) {
    std::set<std::string> names;
    for (int i = 0; i < kLayoutCount; i++) {
        const Layout& l = *kLayouts[i];
        const char* problem = Keymap::check(l);
        if (problem)
            printf("    layout %s: %s\n", l.name ? l.name : "?", problem);
        CHECK(problem == nullptr);
        CHECK(names.insert(l.name).second);
    }
}

TEST(the_font_has_every_character_of_every_layout) {
    for (int i = 0; i < kLayoutCount; i++) {
        Keymap k;
        REQUIRE(k.load(*kLayouts[i]));
        for (int p = 0; p < kPositions; p++)
            for (int layer = 0; layer < 4; layer++) {
                uint32_t c = k.lookup(p, layer & 1, layer & 2, false);
                if (c && !gfx::g_font_terminus16.has(c)) {
                    printf("    layout %s: no glyph for U+%04X\n", kLayouts[i]->name, c);
                    CHECK(false);
                }
            }
    }
}

TEST(broken_layouts_are_refused) {
    Layout l = *find_layout("us");
    l.plain[1] = "qwertyuiop[";             // one key short
    CHECK(Keymap::check(l) != nullptr);
    Keymap k;
    CHECK(!k.load(l));
    l = *find_layout("us");
    l.shift[0] = nullptr;
    CHECK(Keymap::check(l) != nullptr);
    l = *find_layout("us");
    l.dead = "x";                           // x is no accent
    CHECK(Keymap::check(l) != nullptr);
    l = *find_layout("us");
    l.plain[3] = "\\zxcvbnm,.\xC3";         // broken UTF-8
    CHECK(Keymap::check(l) != nullptr);
}

TEST(us_letters_shift_and_caps_lock) {
    Keymap k = load("us");
    CHECK(!k.has_altgr());
    CHECK_EQ(type(k, { { kQ }, { kW, true }, { kY }, { kZ } }), "qWyz");
    CHECK_EQ(type(k, { { k1 }, { k1, true }, { kGrave }, { kGrave, true } }), "1!`~");
    // Caps Lock: letters only; Shift with Caps Lock gives lower case again.
    CHECK_EQ(type(k, { { kA, false, false, true }, { kA, true, false, true }, { k1, false, false, true } }), "Aa1");
    CHECK_EQ(type(k, { { kLeftOfEnter }, { kLeftOfEnter, true }, { kSpace } }), "\\| ");
    // No AltGr: right Alt gives the plain character, as Alt does.
    CHECK_EQ(k.lookup(kQ, false, true, false), (uint32_t)'q');
}

TEST(slovenian_letters_and_altgr) {
    Keymap k = load("si");
    CHECK(k.has_altgr());
    CHECK_EQ(type(k, { { kY }, { kZ }, { kRightOfP }, { kRightOfPP }, { kL } }), "zyšđl");
    CHECK_EQ(type(k, { { kRightOfL }, { kRightOfL + 1 }, { kLeftOfEnter } }), "čćž");
    CHECK_EQ(type(k, { { kRightOfP, true }, { kRightOfL, true }, { kLeftOfEnter, true } }), "ŠČŽ");
    // Caps Lock makes them capitals too, as letters.
    CHECK_EQ(type(k, { { kRightOfPP, false, false, true }, { kRightOfL + 1, false, false, true } }), "ĐĆ");
    CHECK_EQ(type(k, { { kE, false, true }, { kQ, false, true }, { kW, false, true }, { kV, false, true } }), "€\\|@");
    CHECK_EQ(type(k, { { k2, true }, { k9, true } }), "\")");
    // ~ ^ ` are not dead here: they type at once.
    CHECK_EQ(type(k, { { k1, false, true }, { 0x04, false, true }, { 0x08, false, true } }), "~^`");
}

TEST(dead_keys_combine_with_the_next_letter) {
    Keymap k = load("si");
    // AltGr+2 is ˇ, AltGr+9 is ´, Shift+the key left of 1 is ¨, the key left of 1 is ¸.
    CHECK_EQ(type(k, { { k2, false, true }, { kC } }), "č");
    CHECK_EQ(type(k, { { k2, false, true }, { kS, true } }), "Š");
    CHECK_EQ(type(k, { { k9, false, true }, { kC } }), "ć");
    CHECK_EQ(type(k, { { k9, false, true }, { kE } }), "é");
    CHECK_EQ(type(k, { { kGrave, true }, { kA } }), "ä");
    CHECK_EQ(type(k, { { kGrave }, { kC } }), "ç");
    CHECK_EQ(type(k, { { 0x06, false, true }, { kA } }), "å");     // AltGr+5: °
    CHECK_EQ(type(k, { { 0x0B, false, true }, { 0x18 } }), "ő");    // AltGr+0: ˝, then o
    CHECK_EQ(type(k, { { 0x07, false, true }, { kA, true } }), "Ą");  // AltGr+6: ˛
}

TEST(dead_keys_on_their_own) {
    Keymap k = load("si");
    // Space types the accent itself.
    CHECK_EQ(type(k, { { k9, false, true }, { kSpace } }), "´");
    // Something it doesn't combine with: both.
    CHECK_EQ(type(k, { { k9, false, true }, { k1 } }), "´1");
    CHECK_EQ(type(k, { { k2, false, true }, { kQ } }), "ˇq");
    // Two dead keys: both accents.
    CHECK_EQ(type(k, { { k9, false, true }, { k2, false, true } }), "´ˇ");
    // A key with nothing on it keeps the dead key waiting; cancel() drops it.
    CHECK_EQ(type(k, { { k2, false, true }, { kA, false, true }, { kC } }), "č");
    type(k, { { k2, false, true } });
    k.cancel();
    CHECK_EQ(type(k, { { kC } }), "c");
}

TEST(accents_in_either_form_compose) {
    CHECK_EQ(compose('^', 'a'), 0xE2u);
    CHECK_EQ(compose(0x2C6, 'a'), 0xE2u);     // ˆ
    CHECK_EQ(compose(0x2DA, 'a'), 0xE5u);     // ˚
    CHECK_EQ(compose(0xB4, '1'), 0u);
}
