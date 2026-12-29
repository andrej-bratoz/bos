// Tests of BOS_StringUTF8 in user/libex/sys.
#include "test.h"
#include <sys/list.h>
#include <sys/utf8-string.h>

namespace {
    // A string that frees itself at the end of the test, so that the leak
    // checker stays quiet even when a REQUIRE ends the test early.
    struct Str {
        BOS_StringUTF8* s;
        Str(BOS_StringUTF8* s) : s(s) {}
        ~Str() { BOS_StringFree(&s); }
        operator BOS_StringUTF8*() const { return s; }
        const char* raw() const { return BOS_StringRaw(s); }
    };

    struct List {
        BOS_ListNode* l;
        ~List() { BOS_ListFree(&l); }
    };

    const char* part(BOS_ListNode* node, int n) {
        for (; node && n > 0; n--)
            node = node->next;
        return node ? BOS_StringRaw((BOS_StringUTF8*)node->data) : nullptr;
    }
}

TEST(length_counts_characters_not_bytes) {
    Str s = BOS_StringInitFromRaw("čaj");
    REQUIRE(s.s != nullptr);
    CHECK_EQ(BOS_StringLength(s), 3);
    CHECK_EQ(BOS_StringSizeBytes(s), 4);
    CHECK_EQ(s.raw(), "čaj");
    CHECK_EQ(BOS_StringCharAt(s, 0), 0x10Du);
    CHECK_EQ(BOS_StringCharAt(s, 2), (uint32_t)'j');
    CHECK_EQ(BOS_StringCharAt(s, 3), 0u);
    CHECK_EQ(BOS_StringCharAt(s, -1), 0u);
}

TEST(broken_utf8_becomes_the_replacement_character) {
    Str s = BOS_StringInitFromRaw("a\xFF" "b\xC3");
    CHECK_EQ(s.raw(), "a\xEF\xBF\xBD" "b\xEF\xBF\xBD");
    CHECK_EQ(BOS_StringLength(s), 4);
}

TEST(bytes_stop_at_a_nul) {
    Str s = BOS_StringInitFromBytes("ab\0cd", 5);
    CHECK_EQ(s.raw(), "ab");
    CHECK_EQ(BOS_StringSizeBytes(s), 2);
}

TEST(an_empty_string) {
    Str s = BOS_StringCreate();
    CHECK(BOS_StringIsEmpty(s));
    CHECK_EQ(s.raw(), "");
    CHECK_EQ(BOS_StringLength(s), 0);
    CHECK(BOS_StringIsEmpty(nullptr));
    CHECK_EQ(BOS_StringRaw(nullptr), "");
}

TEST(append_grows_the_string) {
    Str s = BOS_StringCreate();
    for (int i = 0; i < 100; i++)
        CHECK_EQ(BOS_StringAppend(s, "šž"), 0);
    CHECK_EQ(BOS_StringLength(s), 200);
    CHECK_EQ(BOS_StringSizeBytes(s), 400);
    CHECK(BOS_StringEndsWith(s, "šžšž"));
}

TEST(append_can_take_its_own_text) {
    Str s = BOS_StringInitFromRaw("ab");
    CHECK_EQ(BOS_StringAppend(s, BOS_StringRaw(s)), 0);
    CHECK_EQ(BOS_StringAppendString(s, s), 0);
    CHECK_EQ(s.raw(), "abababab");
}

TEST(append_char_and_format) {
    Str s = BOS_StringCreate();
    CHECK_EQ(BOS_StringAppendChar(s, 0x20AC), 0);           // €
    CHECK_EQ(BOS_StringAppendFormat(s, " %d %s", 42, "đ"), 0);
    CHECK_EQ(s.raw(), "€ 42 đ");
    CHECK_EQ(BOS_StringLength(s), 6);
    CHECK_EQ(BOS_StringAppendChar(s, 0xD800), -1);          // a surrogate isn't a character
    CHECK_EQ(BOS_StringAppendChar(s, 0), -1);
    Str f = BOS_StringInitFormat("%s-%03d", "č", 7);
    CHECK_EQ(f.raw(), "č-007");
}

TEST(insert_and_remove_count_characters) {
    Str s = BOS_StringInitFromRaw("čaj");
    CHECK_EQ(BOS_StringInsert(s, 1, "ž"), 0);
    CHECK_EQ(s.raw(), "čžaj");
    CHECK_EQ(BOS_StringInsert(s, 4, "!"), 0);                // at the end
    CHECK_EQ(s.raw(), "čžaj!");
    CHECK_EQ(BOS_StringInsert(s, 6, "x"), -1);
    CHECK_EQ(BOS_StringRemove(s, 0, 2), 0);
    CHECK_EQ(s.raw(), "aj!");
    CHECK_EQ(BOS_StringRemove(s, 1, 100), 0);               // cut at the end
    CHECK_EQ(s.raw(), "a");
    CHECK_EQ(BOS_StringLength(s), 1);
    CHECK_EQ(BOS_StringRemove(s, 2, 1), -1);
    BOS_StringClear(s);
    CHECK(BOS_StringIsEmpty(s));
}

TEST(substring_and_copy) {
    Str s = BOS_StringInitFromRaw("Ljubljana čez");
    Str a = BOS_StringSubstring(s, 10, 3);
    CHECK_EQ(a.raw(), "čez");
    Str b = BOS_StringSubstring(s, 10, 50);
    CHECK_EQ(b.raw(), "čez");
    Str c = BOS_StringSubstring(s, 13, 1);
    CHECK_EQ(c.raw(), "");
    CHECK(BOS_StringSubstring(s, 14, 1) == nullptr);
    Str d = BOS_StringCopy(s);
    CHECK(BOS_StringEquals(d, s));
    CHECK(d.s != s.s);
}

TEST(trim_removes_whitespace_at_the_ends) {
    Str s = BOS_StringInitFromRaw(" \t\xC2\xA0 čaj z medom \r\n");
    BOS_StringTrimLeft(s);
    CHECK_EQ(s.raw(), "čaj z medom \r\n");
    BOS_StringTrimRight(s);
    CHECK_EQ(s.raw(), "čaj z medom");
    CHECK_EQ(BOS_StringLength(s), 11);
    Str t = BOS_StringInitFromRaw("   ");
    BOS_StringTrim(t);
    CHECK(BOS_StringIsEmpty(t));
}

TEST(case_of_european_letters) {
    Str s = BOS_StringInitFromRaw("Čaj ŠĐŽ ćÉÿ ß Ĺĺ ı 1€");
    BOS_StringToUpper(s);
    CHECK_EQ(s.raw(), "ČAJ ŠĐŽ ĆÉŸ ß ĹĹ I 1€");
    BOS_StringToLower(s);
    CHECK_EQ(s.raw(), "čaj šđž ćéÿ ß ĺĺ i 1€");
    CHECK_EQ(BOS_StringLength(s), 21);
    CHECK_EQ(BOS_StringSizeBytes(s), (int)strlen("čaj šđž ćéÿ ß ĺĺ i 1€"));
}

TEST(compare_and_prefixes) {
    Str a = BOS_StringInitFromRaw("abc");
    Str b = BOS_StringInitFromRaw("abd");
    Str c = BOS_StringInitFromRaw("abč");
    CHECK(BOS_StringCompare(a, b) < 0);
    CHECK(BOS_StringCompare(b, c) < 0);                     // by code point: d < č
    CHECK(BOS_StringEqualsRaw(a, "abc"));
    CHECK(!BOS_StringEqualsRaw(a, "ab"));
    CHECK(BOS_StringStartsWith(c, "ab"));
    CHECK(BOS_StringEndsWith(c, "bč"));
    CHECK(!BOS_StringEndsWith(a, "xabc"));
    CHECK(BOS_StringStartsWith(a, ""));
}

TEST(find_gives_a_character_index) {
    Str s = BOS_StringInitFromRaw("čaj, čaj");
    CHECK_EQ(BOS_StringFind(s, "aj", 0), 1);
    CHECK_EQ(BOS_StringFind(s, "aj", 2), 6);
    CHECK_EQ(BOS_StringFind(s, "kava", 0), -1);
    CHECK_EQ(BOS_StringFind(s, "aj", 9), -1);
    CHECK(BOS_StringContains(s, ", č"));
}

TEST(replace_every_match) {
    Str s = BOS_StringInitFromRaw("čaj in čaj");
    CHECK_EQ(BOS_StringReplace(s, "čaj", "kava"), 2);
    CHECK_EQ(s.raw(), "kava in kava");
    CHECK_EQ(BOS_StringReplace(s, "kava", ""), 2);
    CHECK_EQ(s.raw(), " in ");
    CHECK_EQ(BOS_StringLength(s), 4);
    CHECK_EQ(BOS_StringReplace(s, "x", "y"), 0);
    CHECK_EQ(BOS_StringReplace(s, "", "y"), -1);
}

TEST(split_and_join) {
    Str s = BOS_StringInitFromRaw("a,,čb,");
    List parts{BOS_StringSplit(s, ",")};
    REQUIRE(parts.l != nullptr);
    CHECK_EQ(BOS_ListLength(parts.l), 4);
    CHECK_EQ(part(parts.l, 0), "a");
    CHECK_EQ(part(parts.l, 1), "");
    CHECK_EQ(part(parts.l, 2), "čb");
    CHECK_EQ(part(parts.l, 3), "");
    Str joined = BOS_StringJoin(parts.l, " | ");
    CHECK_EQ(joined.raw(), "a |  | čb | ");
}

TEST(split_by_nothing_gives_characters) {
    Str s = BOS_StringInitFromRaw("čž!");
    List chars{BOS_StringSplit(s, "")};
    CHECK_EQ(BOS_ListLength(chars.l), 3);
    CHECK_EQ(part(chars.l, 1), "ž");
    Str e = BOS_StringCreate();
    List one{BOS_StringSplit(e, ",")};
    CHECK_EQ(BOS_ListLength(one.l), 1);
    CHECK_EQ(part(one.l, 0), "");
}

TEST(free_sets_the_pointer_to_null) {
    BOS_StringUTF8* s = BOS_StringInitFromRaw("x");
    BOS_StringFree(&s);
    CHECK(s == nullptr);
    BOS_StringFree(&s);         // twice is harmless
}
