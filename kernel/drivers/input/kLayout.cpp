#include "drivers/input/kLayout.h"
#include "base/cstring.h"
#include "base/utf8.h"

namespace kernel::input::layouts {
#define LAYOUT(name) extern const Layout name;
#include "drivers/input/layouts/list.h"
#undef LAYOUT
}

namespace {
    using namespace kernel::input;

    // The scancodes of each row, left to right (see kLayout.h).
    constexpr uint8_t kRow0[] = { 0x29, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D };
    constexpr uint8_t kRow1[] = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B };
    constexpr uint8_t kRow2[] = { 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2B };
    constexpr uint8_t kRow3[] = { 0x56, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35 };
    struct Row {
        const uint8_t* keys;
        int count;
    };
    constexpr Row kRowKeys[kRows] = {
        { kRow0, sizeof(kRow0) }, { kRow1, sizeof(kRow1) }, { kRow2, sizeof(kRow2) }, { kRow3, sizeof(kRow3) },
    };
    constexpr int kMaxRow = sizeof(kRow0);
    constexpr int kSpaceBar = 0x39;

    // Some accents have two forms; the compose table uses the first.
    uint32_t canonical_accent(uint32_t c) {
        switch (c) {
        case 0x2C6: return '^';     // ˆ
        case 0x2DC: return '~';     // ˜
        case 0x2DA: return 0xB0;    // ˚ -> °
        default:    return c;
        }
    }

    // Letters, for Caps Lock: ASCII, and Latin-1 to Latin Extended-B but × and ÷.
    bool is_letter(uint32_t c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7);
    }

    // A row's string into exactly `count` characters, 0 for a space. Null is a
    // row with nothing on it. False if the count is wrong or the UTF-8 broken.
    bool decode_row(const char* s, int count, uint32_t* out) {
        for (int i = 0; i < count; i++)
            out[i] = 0;
        if (!s)
            return true;
        size_t length = strlen(s);
        int n = 0;
        for (size_t i = 0; i < length;) {
            uint32_t c;
            size_t used = utf8_decode(s + i, length - i, &c);
            if (c == UTF8_REPLACEMENT || n == count)
                return false;
            out[n++] = c == ' ' ? 0 : c;
            i += used;
        }
        return n == count;
    }

    // The layers of a layout, in Keymap's order.
    const char* const* layer_rows(const Layout& l, int layer) {
        const char* const* layers[] = { l.plain, l.shift, l.altgr, l.shift_altgr };
        return layers[layer];
    }
}

namespace kernel::input {
    const Layout* const kLayouts[] = {
#define LAYOUT(name) &layouts::name,
#include "drivers/input/layouts/list.h"
#undef LAYOUT
    };
    const int kLayoutCount = sizeof(kLayouts) / sizeof(kLayouts[0]);

    const Layout* find_layout(const char* name) {
        for (const Layout* l : kLayouts)
            if (strcmp(l->name, name) == 0)
                return l;
        return nullptr;
    }

    uint32_t compose(uint32_t accent, uint32_t letter) {
        accent = canonical_accent(accent);
        for (int i = 0; i < kCompositionCount; i++)
            if (kCompositions[i].accent == accent && kCompositions[i].letter == letter)
                return kCompositions[i].result;
        return 0;
    }

    const char* Keymap::check(const Layout& l) {
        static const char* const kBadRow[] = {
            "plain: a row has the wrong number of keys, or broken UTF-8",
            "shift: a row has the wrong number of keys, or broken UTF-8",
            "altgr: a row has the wrong number of keys, or broken UTF-8",
            "shift_altgr: a row has the wrong number of keys, or broken UTF-8",
        };
        if (!l.name || !*l.name || !l.description)
            return "it needs a name and a description";
        uint32_t row[kMaxRow];
        for (int layer = 0; layer < kLayers; layer++) {
            const char* const* rows = layer_rows(l, layer);
            for (int r = 0; r < kRows; r++) {
                if (layer <= kShift && !rows[r])
                    return "plain and shift need all four rows";
                if (!decode_row(rows[r], kRowKeys[r].count, row))
                    return kBadRow[layer];
            }
        }
        if (!l.dead)
            return "dead must be a string, \"\" if there are none";
        size_t length = strlen(l.dead);
        for (size_t i = 0; i < length;) {
            uint32_t accent;
            i += utf8_decode(l.dead + i, length - i, &accent);
            if (accent == UTF8_REPLACEMENT)
                return "dead: broken UTF-8";
            bool combines = false;
            for (int k = 0; k < kCompositionCount && !combines; k++)
                combines = kCompositions[k].accent == canonical_accent(accent);
            if (!combines)
                return "dead: a dead key that combines with nothing (see tools/make_compose.py)";
        }
        return nullptr;
    }

    bool Keymap::load(const Layout& l) {
        if (check(l))
            return false;
        for (auto& key : m_keys)
            for (uint32_t& c : key)
                c = 0;
        m_has_altgr = false;
        uint32_t row[kMaxRow];
        for (int layer = 0; layer < kLayers; layer++) {
            const char* const* rows = layer_rows(l, layer);
            for (int r = 0; r < kRows; r++) {
                decode_row(rows[r], kRowKeys[r].count, row);
                for (int k = 0; k < kRowKeys[r].count; k++)
                    m_keys[kRowKeys[r].keys[k]][layer] = row[k];
                if (layer >= kAltGr && rows[r])
                    m_has_altgr = true;
            }
        }
        for (int layer = 0; layer < kLayers; layer++)
            m_keys[kSpaceBar][layer] = ' ';
        for (int p = 0; p < kPositions; p++)
            m_caps[p] = is_letter(m_keys[p][kPlain]) && m_keys[p][kShift];
        m_layout = &l;
        m_dead = 0;
        return true;
    }

    bool Keymap::is_dead(uint32_t c) const {
        const char* s = m_layout->dead;
        size_t length = strlen(s);
        for (size_t i = 0; i < length;) {
            uint32_t accent;
            i += utf8_decode(s + i, length - i, &accent);
            if (accent == c)
                return true;
        }
        return false;
    }

    uint32_t Keymap::lookup(int position, bool shift, bool altgr, bool caps_lock) const {
        if (position < 0 || position >= kPositions || !m_layout)
            return 0;
        altgr = altgr && m_has_altgr;
        if (caps_lock && !altgr && m_caps[position])
            shift = !shift;
        int layer = altgr ? (shift ? kShiftAltGr : kAltGr) : (shift ? kShift : kPlain);
        return m_keys[position][layer];
    }

    int Keymap::type(int position, bool shift, bool altgr, bool caps_lock, uint32_t out[2]) {
        uint32_t c = lookup(position, shift, altgr, caps_lock);
        if (!c)
            return 0;                       // nothing on this key: a pending dead key waits on
        if (m_dead) {
            uint32_t accent = m_dead;
            m_dead = 0;
            uint32_t combined = c == ' ' ? accent : is_dead(c) ? 0 : compose(accent, c);
            if (combined) {
                out[0] = combined;
                return 1;
            }
            out[0] = accent;                // they don't combine: both
            out[1] = c;
            return 2;
        }
        if (is_dead(c)) {
            m_dead = c;
            return 0;
        }
        out[0] = c;
        return 1;
    }
}
