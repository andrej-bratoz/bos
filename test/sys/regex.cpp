// Tests of the regular expressions in user/libex/sys.
#include "test.h"
#include <sys/regex.h>
#include <sys/utf8-string.h>

namespace {
    bool match(const char* pattern, const char* text, int flags = 0) {
        return BOS_RegexMatch(pattern, text, flags);
    }

    // "index:length" of the first match, "none", or "invalid".
    struct Found { char text[32]; };
    Found find(const char* pattern, const char* text, int start = 0, int flags = 0) {
        Found f;
        int length = -1;
        int index = BOS_RegexSearch(pattern, text, flags, start, &length);
        if (index == -2)
            snprintf(f.text, sizeof f.text, "invalid");
        else if (index == -1)
            snprintf(f.text, sizeof f.text, "none");
        else
            snprintf(f.text, sizeof f.text, "%d:%d", index, length);
        return f;
    }
}

TEST(literals_and_dot) {
    CHECK(match("abc", "abc"));
    CHECK(!match("abc", "abcd"));           // the whole text
    CHECK(!match("abc", "ab"));
    CHECK(match("a.c", "abc"));
    CHECK(match("a.c", "ačc"));             // . is one character, not one byte
    CHECK(!match("a.c", "ac"));
    CHECK(match("", ""));
    CHECK(!match("", "a"));
}

TEST(repeats) {
    CHECK(match("ab*c", "ac"));
    CHECK(match("ab*c", "abbbc"));
    CHECK(match("ab+c", "abc"));
    CHECK(!match("ab+c", "ac"));
    CHECK(match("ab?c", "ac"));
    CHECK(match("ab?c", "abc"));
    CHECK(!match("ab?c", "abbc"));
    CHECK(match("a.*z", "a and then z"));
    CHECK(match(".*", ""));
    CHECK(match("č+", "ččč"));
    CHECK(match("x*x*x*y", "xxxxxxxxy"));   // backtracking finds the split
}

TEST(a_long_repeat) {
    // More than fit in the first buffer of positions, so it grows.
    char text[5001];
    memset(text, 'a', 5000);
    text[5000] = '\0';
    CHECK(match("a*", text));
    CHECK(match("a*a", text));
    CHECK(!match("a*b", text));
    CHECK_EQ(find("a+", text).text, "0:5000");
}

TEST(classes) {
    CHECK(match("[abc]+", "cab"));
    CHECK(!match("[abc]", "d"));
    CHECK(match("[a-z0-9_]+", "file_2"));
    CHECK(!match("[a-z]+", "File"));
    CHECK(match("[^,;]+", "abc"));
    CHECK(!match("[^,;]+", "a,b"));
    CHECK(match("[čćšžđ]+", "žđč"));
    CHECK(match("[]x]+", "]x]"));           // ] first is a character
    CHECK(match("[a-]+", "a-a"));           // - last is a character
    CHECK(match("[\\]\\\\]+", "]\\"));
    CHECK(match("[\\d.]+", "3.14"));
}

TEST(escapes) {
    CHECK(match("\\d+", "2026"));
    CHECK(!match("\\d", "x"));
    CHECK(match("\\D\\D", "ab"));
    CHECK(match("\\w+", "Žabica_9"));        // Latin letters are word characters
    CHECK(!match("\\w", "-"));
    CHECK(match("a\\sb", "a\tb"));
    CHECK(match("a\\Sb", "a-b"));
    CHECK(match("a\\.b", "a.b"));
    CHECK(!match("a\\.b", "axb"));
    CHECK(match("\\*\\+\\?\\(\\)\\[\\{\\}\\|\\$\\^\\\\", "*+?()[{}|$^\\"));
    CHECK(match("a\\tb\\n", "a\tb\n"));
}

TEST(anchors_in_search) {
    CHECK_EQ(find("^ab", "abab").text, "0:2");
    CHECK_EQ(find("^b", "ab").text, "none");
    CHECK_EQ(find("ab$", "abab").text, "2:2");
    CHECK_EQ(find("^$", "").text, "0:0");
    CHECK_EQ(find("a^b", "a^b").text, "0:3");   // ^ elsewhere is a character
    CHECK_EQ(find("a$b", "a$b").text, "0:3");
    CHECK_EQ(find("^a", "aa", 1).text, "none");
}

TEST(search_gives_character_positions) {
    CHECK_EQ(find("čaj", "Kava ali čaj?").text, "9:3");
    CHECK_EQ(find("\\d+", "leto 2026, ne 1999").text, "5:4");
    CHECK_EQ(find("\\d+", "leto 2026, ne 1999", 9).text, "14:4");
    CHECK_EQ(find("x", "abc").text, "none");
    CHECK_EQ(find("", "abc", 3).text, "3:0");
    CHECK_EQ(find("a", "abc", 4).text, "none");
    CHECK_EQ(find("b*", "abc").text, "0:0");    // matches nothing at 0, first
}

TEST(ignoring_case) {
    int i = BOS_REGEX_IGNORE_CASE;
    CHECK(match("čaj", "ČAJ", i));
    CHECK(!match("čaj", "ČAJ"));
    CHECK(match("[a-z]+", "Hello", i));
    CHECK(match("[^a]", "B", i));
    CHECK(!match("[^a]", "A", i));
    CHECK(match("ŠĐ", "šđ", i));
    CHECK_EQ(find("ž", "ABŽ", 0, i).text, "2:1");
}

TEST(invalid_patterns) {
    const char* bad[] = { "*a", "a**", "a+?", "^*", "(a)", "a|b", "a{2}", "[abc", "[z-a]",
                          "[\\d-z]", "a\\", "[", "[]" };
    for (const char* p : bad) {
        CHECK(!BOS_RegexValid(p));
        CHECK(!match(p, "a"));
        CHECK_EQ(find(p, "a").text, "invalid");
    }
    CHECK(!BOS_RegexValid(nullptr));
    CHECK(BOS_RegexValid("^[a-z_][a-z0-9_]*\\.ini$"));
}

TEST(on_strings) {
    BOS_StringUTF8* s = BOS_StringInitFromRaw("ključ = vrednost");
    int length = 0;
    CHECK(BOS_StringMatches(s, "\\w+\\s*=\\s*\\w+", 0));
    CHECK_EQ(BOS_StringSearch(s, "=\\s*", 0, 0, &length), 6);
    CHECK_EQ(length, 2);
    CHECK(!BOS_StringMatches(nullptr, ".*", 0));
    BOS_StringFree(&s);
}

TEST(char_case) {
    CHECK_EQ(BOS_CharToLower(0x10C), 0x10Du);       // Č -> č
    CHECK_EQ(BOS_CharToUpper(0x111), 0x110u);       // đ -> Đ
    CHECK_EQ(BOS_CharToUpper('7'), (uint32_t)'7');
}
