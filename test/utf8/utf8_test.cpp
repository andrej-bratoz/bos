// common/base/utf8: decoding, encoding, and the byte-at-a-time decoder, which
// must see broken input exactly as utf8_decode() does.
#include "test.h"
#include "base/utf8.h"
#include <random>
#include <string>
#include <vector>

namespace {
    constexpr uint32_t kBad = UTF8_REPLACEMENT;

    // Every character in s, as utf8_decode() sees it.
    std::vector<uint32_t> decode_all(const std::string& s) {
        std::vector<uint32_t> out;
        for (size_t i = 0; i < s.size();) {
            uint32_t code;
            size_t n = utf8_decode(s.data() + i, s.size() - i, &code);
            if (n == 0 || i + n > s.size())
                return { 0xDEAD };              // never: a loop would stop or overrun
            out.push_back(code);
            i += n;
        }
        return out;
    }

    // The same through utf8_feed(), a byte at a time; a cut-off end counts as broken.
    std::vector<uint32_t> feed_all(const std::string& s) {
        utf8_decoder d = {};
        std::vector<uint32_t> out;
        for (unsigned char c : s) {
            uint32_t got[2];
            int n = utf8_feed(&d, c, got);
            out.insert(out.end(), got, got + n);
        }
        if (d.needed)
            out.push_back(kBad);
        return out;
    }

    std::string encode(uint32_t code) {
        char buffer[UTF8_MAX_BYTES];
        return std::string(buffer, utf8_encode(code, buffer));
    }
}

TEST(ascii_and_european_letters_decode) {
    CHECK(decode_all("az") == (std::vector<uint32_t>{ 'a', 'z' }));
    CHECK(decode_all("é") == std::vector<uint32_t>{ 0xE9 });
    CHECK(decode_all("čćđšž") == (std::vector<uint32_t>{ 0x10D, 0x107, 0x111, 0x161, 0x17E }));
    CHECK(decode_all("€") == std::vector<uint32_t>{ 0x20AC });
    CHECK(decode_all("😀") == std::vector<uint32_t>{ 0x1F600 });
}

TEST(encoding_gives_back_what_decoding_read) {
    for (uint32_t code : { 0x00u, 0x41u, 0x7Fu, 0x80u, 0xE9u, 0x7FFu, 0x800u, 0x10Du, 0x20ACu,
                           0xD7FFu, 0xE000u, 0xFFFDu, 0xFFFFu, 0x10000u, 0x1F600u, 0x10FFFFu }) {
        std::string s = encode(code);
        CHECK_EQ(s.size(), code < 0x80 ? 1u : code < 0x800 ? 2u : code < 0x10000 ? 3u : 4u);
        CHECK(decode_all(s) == std::vector<uint32_t>{ code });
    }
}

TEST(surrogates_and_too_big_codes_are_not_encoded) {
    CHECK_EQ(encode(0xD800), "");
    CHECK_EQ(encode(0xDFFF), "");
    CHECK_EQ(encode(0x110000), "");
}

TEST(broken_input_becomes_replacement_characters) {
    // A stray continuation byte, and bytes that can never start a character.
    CHECK(decode_all("a\x80" "b") == (std::vector<uint32_t>{ 'a', kBad, 'b' }));
    CHECK(decode_all("\xC0\xC1\xF5\xFF") == (std::vector<uint32_t>{ kBad, kBad, kBad, kBad }));
    // Overlong: '/' in 2 bytes, U+07FF in 3. The lead is broken, then each continuation.
    CHECK(decode_all("\xC0\xAF") == (std::vector<uint32_t>{ kBad, kBad }));
    CHECK(decode_all("\xE0\x9F\xBF") == (std::vector<uint32_t>{ kBad, kBad, kBad }));
    // A surrogate (U+D800) and a code past U+10FFFF.
    CHECK(decode_all("\xED\xA0\x80") == (std::vector<uint32_t>{ kBad, kBad, kBad }));
    CHECK(decode_all("\xF4\x90\x80\x80") == (std::vector<uint32_t>{ kBad, kBad, kBad, kBad }));
    // Cut off: the started part is one broken character, the next one is fine.
    CHECK(decode_all("\xE2\x82" "a") == (std::vector<uint32_t>{ kBad, 'a' }));
    CHECK(decode_all("\xF0\x9F\x98") == std::vector<uint32_t>{ kBad });
}

TEST(validity) {
    CHECK(utf8_valid("", 0));
    CHECK(utf8_valid("Čaj in kava.txt", strlen("Čaj in kava.txt")));
    CHECK(utf8_valid("\xEF\xBF\xBD", 3));               // U+FFFD written out is fine
    CHECK(!utf8_valid("\xF0\x9F\x98" "a", 4));          // broken at the 4th byte: 3 bytes, U+FFFD
    CHECK(!utf8_valid("a\x80", 2));
    CHECK(!utf8_valid("\xC3", 1));
}

TEST(counting_characters) {
    CHECK_EQ(utf8_count("abc", 3), 3u);
    CHECK_EQ(utf8_count("čaj", strlen("čaj")), 3u);
    CHECK_EQ(utf8_count("a\x80\x80" "b", 4), 4u);
    CHECK_EQ(utf8_count("\xE2\x82", 2), 1u);
}

TEST(previous_steps_back_one_character) {
    std::string s = "ač€😀";                // 1 + 2 + 3 + 4 bytes
    CHECK_EQ(utf8_previous(s.data(), s.size()), 6u);
    CHECK_EQ(utf8_previous(s.data(), 6), 3u);
    CHECK_EQ(utf8_previous(s.data(), 3), 1u);
    CHECK_EQ(utf8_previous(s.data(), 1), 0u);
    CHECK_EQ(utf8_previous(s.data(), 0), 0u);
    // Broken: one byte at a time.
    CHECK_EQ(utf8_previous("a\x80\x80", 3), 2u);
    CHECK_EQ(utf8_previous("\x80\x80\x80\x80\x80", 5), 4u);
}

TEST(feeding_bytes_agrees_with_decoding) {
    std::vector<std::string> samples = {
        "", "hello", "čćđšž ČĆĐŠŽ", "€ – „…“", "😀", "a\x80" "b", "\xC0\xAF", "\xE0\x9F\xBF",
        "\xED\xA0\x80", "\xF4\x90\x80\x80", "\xE2\x82" "a", "\xE2\x82\xC3\xA9", "\xF0\x9F\x98",
    };
    for (const std::string& s : samples)
        CHECK(feed_all(s) == decode_all(s));
    // And on random bytes, mostly from the interesting part of the range.
    std::mt19937 random(12345);
    const unsigned char pool[] = { 'a', 0x80, 0x9F, 0xA0, 0xBF, 0xC0, 0xC2, 0xC3, 0xDF, 0xE0,
                                   0xE2, 0xED, 0xEF, 0xF0, 0xF4, 0xF5, 0xFF };
    for (int round = 0; round < 20000; round++) {
        std::string s;
        for (int i = random() % 8; i > 0; i--)
            s += (char)pool[random() % sizeof(pool)];
        if (feed_all(s) != decode_all(s)) {
            CHECK(feed_all(s) == decode_all(s));
            break;
        }
        // Anything valid also comes back unchanged through encoding.
        if (utf8_valid(s.data(), s.size())) {
            std::string again;
            for (uint32_t code : decode_all(s))
                again += encode(code);
            CHECK_EQ(again, s);
        }
    }
}
