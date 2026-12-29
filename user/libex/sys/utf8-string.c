// BOS_StringUTF8: see utf8-string.h. Every function keeps three things true:
//   - str holds size_bytes bytes of valid UTF-8 and a NUL after them;
//   - length is the number of characters in them;
//   - allocated_bytes is the size of the str buffer, at least size_bytes + 1.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <base/utf8.h>
#include "utf8-string.h"

struct BOS_StringUTF8 {
    char*   str;
    size_t  size_bytes;
    size_t  allocated_bytes;
    size_t  length;
};

static const size_t kNoOffset = (size_t)-1;

// ---- helpers -------------------------------------------------------------------

// Room for `size` bytes and the NUL. Grows by doubling, so appending one
// character at a time doesn't copy the string every time.
static bool reserve(BOS_StringUTF8* s, size_t size) {
    if (size + 1 <= s->allocated_bytes)
        return true;
    size_t n = s->allocated_bytes ? s->allocated_bytes : 16;
    while (n < size + 1)
        n *= 2;
    char* p = realloc(s->str, n);
    if (!p)
        return false;
    s->str = p;
    s->allocated_bytes = n;
    return true;
}

// The next character of untrusted bytes, as it will be stored: broken UTF-8 is
// U+FFFD. Returns the bytes used, or 0 at the end or at a NUL.
static size_t next_char(const char* p, size_t n, uint32_t* code) {
    if (n == 0 || *p == '\0')
        return 0;
    return utf8_decode(p, n, code);
}

// Puts `n` untrusted bytes (or up to a NUL) at byte offset `at`, which must be
// at the start of a character.
static int insert_bytes(BOS_StringUTF8* s, size_t at, const char* p, size_t n) {
    // The text may be part of this string, and reserve() may move it.
    char* copy = NULL;
    if (s->str && p >= s->str && p < s->str + s->allocated_bytes) {
        copy = malloc(n ? n : 1);
        if (!copy)
            return -1;
        memcpy(copy, p, n);
        p = copy;
    }

    // First how much it becomes, then make room, then write it.
    size_t bytes = 0, chars = 0, used;
    uint32_t code;
    char tmp[UTF8_MAX_BYTES];
    for (size_t i = 0; (used = next_char(p + i, n - i, &code)) > 0; i += used) {
        bytes += utf8_encode(code, tmp);
        chars++;
    }
    if (!reserve(s, s->size_bytes + bytes)) {
        free(copy);
        return -1;
    }
    memmove(s->str + at + bytes, s->str + at, s->size_bytes - at + 1);     // with the NUL
    char* out = s->str + at;
    for (size_t i = 0; (used = next_char(p + i, n - i, &code)) > 0; i += used)
        out += utf8_encode(code, out);
    s->size_bytes += bytes;
    s->length += chars;
    free(copy);
    return 0;
}

// The byte offset of character `index`; index == length is the end. kNoOffset
// if it is out of range.
static size_t offset_of(const BOS_StringUTF8* s, int index) {
    if (index < 0 || (size_t)index > s->length)
        return kNoOffset;
    size_t offset = 0;
    uint32_t code;
    for (int i = 0; i < index; i++)
        offset += utf8_decode(s->str + offset, s->size_bytes - offset, &code);
    return offset;
}

// Removes the bytes [from, to), which hold `chars` characters.
static void remove_bytes(BOS_StringUTF8* s, size_t from, size_t to, size_t chars) {
    memmove(s->str + from, s->str + to, s->size_bytes - to + 1);
    s->size_bytes -= to - from;
    s->length -= chars;
}

static bool is_space(uint32_t c) {
    return c == ' ' || (c >= '\t' && c <= '\r') || c == 0xA0;
}

uint32_t BOS_CharToLower(uint32_t c) {
    if (c >= 'A' && c <= 'Z')
        return c + 32;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7)    // À-Þ, but not ×
        return c + 32;
    if (c == 0x130)                             // İ
        return 'i';
    if (c == 0x178)                             // Ÿ
        return 0xFF;
    // Latin Extended-A: pairs of capital and small letter. Where a pair starts
    // on an even code, the capital is even (Č 10C, č 10D), else it is odd (Ĺ 139).
    if ((c >= 0x100 && c <= 0x12F) || (c >= 0x132 && c <= 0x137) || (c >= 0x14A && c <= 0x177))
        return c % 2 == 0 ? c + 1 : c;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E))
        return c % 2 == 1 ? c + 1 : c;
    return c;
}

uint32_t BOS_CharToUpper(uint32_t c) {
    if (c >= 'a' && c <= 'z')
        return c - 32;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7)    // à-þ, but not ÷
        return c - 32;
    if (c == 0xFF)                              // ÿ
        return 0x178;
    if (c == 0x131)                             // ı
        return 'I';
    if ((c >= 0x100 && c <= 0x12F) || (c >= 0x132 && c <= 0x137) || (c >= 0x14A && c <= 0x177))
        return c % 2 == 1 ? c - 1 : c;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E))
        return c % 2 == 0 ? c - 1 : c;
    return c;
}

// Maps every character in place. The new one is never longer in UTF-8 than the
// old one (ı becomes I, İ becomes i, the rest keep their size), so the
// writing never overtakes the reading.
static void map_chars(BOS_StringUTF8* s, uint32_t (*map)(uint32_t)) {
    if (!s)
        return;
    size_t in = 0, out = 0;
    uint32_t code;
    char tmp[UTF8_MAX_BYTES];
    while (in < s->size_bytes) {
        in += utf8_decode(s->str + in, s->size_bytes - in, &code);
        size_t n = utf8_encode(map(code), tmp);
        memcpy(s->str + out, tmp, n);
        out += n;
    }
    s->str[out] = '\0';
    s->size_bytes = out;
}

// ---- making and freeing --------------------------------------------------------

BOS_StringUTF8* BOS_StringCreate(void) {
    BOS_StringUTF8* s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;
    if (!reserve(s, 0)) {
        free(s);
        return NULL;
    }
    s->str[0] = '\0';
    return s;
}

BOS_StringUTF8* BOS_StringInitFromBytes(const char* bytes, size_t size) {
    if (!bytes)
        return NULL;
    BOS_StringUTF8* s = BOS_StringCreate();
    if (s && insert_bytes(s, 0, bytes, size) != 0)
        BOS_StringFree(&s);
    return s;
}

BOS_StringUTF8* BOS_StringInitFromRaw(const char* ch) {
    return ch ? BOS_StringInitFromBytes(ch, strlen(ch)) : NULL;
}

static int append_format(BOS_StringUTF8* s, const char* format, va_list args) {
    va_list again;
    va_copy(again, args);
    int n = vsnprintf(NULL, 0, format, args);
    char* text = n >= 0 ? malloc((size_t)n + 1) : NULL;
    int result = -1;
    if (text) {
        vsnprintf(text, (size_t)n + 1, format, again);
        result = insert_bytes(s, s->size_bytes, text, (size_t)n);
        free(text);
    }
    va_end(again);
    return result;
}

BOS_StringUTF8* BOS_StringInitFormat(const char* format, ...) {
    if (!format)
        return NULL;
    BOS_StringUTF8* s = BOS_StringCreate();
    if (!s)
        return NULL;
    va_list args;
    va_start(args, format);
    if (append_format(s, format, args) != 0)
        BOS_StringFree(&s);
    va_end(args);
    return s;
}

BOS_StringUTF8* BOS_StringCopy(const BOS_StringUTF8* str) {
    return str ? BOS_StringInitFromBytes(str->str, str->size_bytes) : NULL;
}

BOS_StringUTF8* BOS_StringSubstring(const BOS_StringUTF8* str, int start, int count) {
    if (!str || count < 0)
        return NULL;
    size_t from = offset_of(str, start);
    if (from == kNoOffset)
        return NULL;
    if ((size_t)count > str->length - (size_t)start)
        count = (int)(str->length - (size_t)start);
    size_t to = from;
    uint32_t code;
    for (int i = 0; i < count; i++)
        to += utf8_decode(str->str + to, str->size_bytes - to, &code);
    return BOS_StringInitFromBytes(str->str + from, to - from);
}

void BOS_StringFree(BOS_StringUTF8** str) {
    if (!str || !*str)
        return;
    free((*str)->str);
    free(*str);
    *str = NULL;
}

void BOS_StringFreeData(void* str) {
    BOS_StringUTF8* s = str;
    BOS_StringFree(&s);
}

// ---- reading -------------------------------------------------------------------

const char* BOS_StringRaw(const BOS_StringUTF8* str) {
    return str ? str->str : "";
}

int BOS_StringLength(const BOS_StringUTF8* str) {
    return str ? (int)str->length : 0;
}

int BOS_StringSizeBytes(const BOS_StringUTF8* str) {
    return str ? (int)str->size_bytes : 0;
}

bool BOS_StringIsEmpty(const BOS_StringUTF8* str) {
    return !str || str->size_bytes == 0;
}

uint32_t BOS_StringCharAt(const BOS_StringUTF8* str, int index) {
    if (!str)
        return 0;
    size_t offset = offset_of(str, index);
    if (offset == kNoOffset || offset == str->size_bytes)
        return 0;
    uint32_t code;
    utf8_decode(str->str + offset, str->size_bytes - offset, &code);
    return code;
}

// ---- changing ------------------------------------------------------------------

int BOS_StringAppend(BOS_StringUTF8* str, const char* ch) {
    if (!str || !ch)
        return -1;
    return insert_bytes(str, str->size_bytes, ch, strlen(ch));
}

int BOS_StringAppendString(BOS_StringUTF8* str, const BOS_StringUTF8* other) {
    if (!str || !other)
        return -1;
    return insert_bytes(str, str->size_bytes, other->str, other->size_bytes);
}

int BOS_StringAppendChar(BOS_StringUTF8* str, uint32_t code) {
    char bytes[UTF8_MAX_BYTES];
    size_t n = utf8_encode(code, bytes);
    if (!str || n == 0 || code == 0)
        return -1;
    return insert_bytes(str, str->size_bytes, bytes, n);
}

int BOS_StringAppendFormat(BOS_StringUTF8* str, const char* format, ...) {
    if (!str || !format)
        return -1;
    va_list args;
    va_start(args, format);
    int result = append_format(str, format, args);
    va_end(args);
    return result;
}

int BOS_StringInsert(BOS_StringUTF8* str, int index, const char* ch) {
    if (!str || !ch)
        return -1;
    size_t at = offset_of(str, index);
    if (at == kNoOffset)
        return -1;
    return insert_bytes(str, at, ch, strlen(ch));
}

int BOS_StringRemove(BOS_StringUTF8* str, int index, int count) {
    if (!str || count < 0)
        return -1;
    size_t from = offset_of(str, index);
    if (from == kNoOffset)
        return -1;
    if ((size_t)count > str->length - (size_t)index)
        count = (int)(str->length - (size_t)index);
    size_t to = from;
    uint32_t code;
    for (int i = 0; i < count; i++)
        to += utf8_decode(str->str + to, str->size_bytes - to, &code);
    remove_bytes(str, from, to, (size_t)count);
    return 0;
}

void BOS_StringClear(BOS_StringUTF8* str) {
    if (!str)
        return;
    str->str[0] = '\0';
    str->size_bytes = 0;
    str->length = 0;
}

void BOS_StringTrimLeft(BOS_StringUTF8* str) {
    if (!str)
        return;
    size_t end = 0, chars = 0, used;
    uint32_t code;
    while (end < str->size_bytes
           && (used = utf8_decode(str->str + end, str->size_bytes - end, &code), is_space(code))) {
        end += used;
        chars++;
    }
    remove_bytes(str, 0, end, chars);
}

void BOS_StringTrimRight(BOS_StringUTF8* str) {
    if (!str)
        return;
    size_t start = str->size_bytes, chars = 0;
    uint32_t code;
    while (start > 0) {
        size_t previous = utf8_previous(str->str, start);
        utf8_decode(str->str + previous, start - previous, &code);
        if (!is_space(code))
            break;
        start = previous;
        chars++;
    }
    remove_bytes(str, start, str->size_bytes, chars);
}

void BOS_StringTrim(BOS_StringUTF8* str) {
    BOS_StringTrimRight(str);
    BOS_StringTrimLeft(str);
}

void BOS_StringToLower(BOS_StringUTF8* str) { map_chars(str, BOS_CharToLower); }
void BOS_StringToUpper(BOS_StringUTF8* str) { map_chars(str, BOS_CharToUpper); }

int BOS_StringReplace(BOS_StringUTF8* str, const char* from, const char* to) {
    if (!str || !from || !to || !*from)
        return -1;
    // Built anew and swapped in at the end, so a failure leaves str as it was.
    BOS_StringUTF8* result = BOS_StringCreate();
    if (!result)
        return -1;
    size_t from_size = strlen(from), to_size = strlen(to);
    int count = 0;
    const char* rest = str->str;
    const char* match;
    while ((match = strstr(rest, from)) != NULL) {
        if (insert_bytes(result, result->size_bytes, rest, (size_t)(match - rest)) != 0
            || insert_bytes(result, result->size_bytes, to, to_size) != 0) {
            BOS_StringFree(&result);
            return -1;
        }
        rest = match + from_size;
        count++;
    }
    if (insert_bytes(result, result->size_bytes, rest, strlen(rest)) != 0) {
        BOS_StringFree(&result);
        return -1;
    }
    BOS_StringUTF8 old = *str;
    *str = *result;
    *result = old;
    BOS_StringFree(&result);        // frees the old text
    return count;
}

// ---- comparing and searching ---------------------------------------------------

// UTF-8 sorts like the code points it encodes, so comparing bytes is enough.
int BOS_StringCompare(const BOS_StringUTF8* a, const BOS_StringUTF8* b) {
    return strcmp(BOS_StringRaw(a), BOS_StringRaw(b));
}

bool BOS_StringEquals(const BOS_StringUTF8* a, const BOS_StringUTF8* b) {
    return BOS_StringCompare(a, b) == 0;
}

bool BOS_StringEqualsRaw(const BOS_StringUTF8* str, const char* ch) {
    return ch && strcmp(BOS_StringRaw(str), ch) == 0;
}

bool BOS_StringStartsWith(const BOS_StringUTF8* str, const char* ch) {
    if (!str || !ch)
        return false;
    size_t n = strlen(ch);
    return n <= str->size_bytes && memcmp(str->str, ch, n) == 0;
}

bool BOS_StringEndsWith(const BOS_StringUTF8* str, const char* ch) {
    if (!str || !ch)
        return false;
    size_t n = strlen(ch);
    return n <= str->size_bytes && memcmp(str->str + str->size_bytes - n, ch, n) == 0;
}

int BOS_StringFind(const BOS_StringUTF8* str, const char* ch, int start) {
    if (!str || !ch)
        return -1;
    size_t from = offset_of(str, start);
    if (from == kNoOffset)
        return -1;
    const char* match = strstr(str->str + from, ch);
    if (!match)
        return -1;
    return start + (int)utf8_count(str->str + from, (size_t)(match - (str->str + from)));
}

bool BOS_StringContains(const BOS_StringUTF8* str, const char* ch) {
    return BOS_StringFind(str, ch, 0) >= 0;
}

// ---- lists of strings ----------------------------------------------------------

BOS_ListNode* BOS_StringSplit(const BOS_StringUTF8* str, const char* separator) {
    if (!str || !separator)
        return NULL;
    BOS_ListNode* list = NULL;
    BOS_ListNode* last = NULL;
    size_t separator_size = strlen(separator);
    const char* rest = str->str;
    const char* end = str->str + str->size_bytes;
    for (;;) {
        // The next part ends at the separator, or after one character if the
        // separator is empty, or at the end.
        const char* stop;
        if (separator_size == 0) {
            uint32_t code;
            stop = rest + utf8_decode(rest, (size_t)(end - rest), &code);
        } else {
            stop = strstr(rest, separator);
            if (!stop)
                stop = end;
        }
        BOS_StringUTF8* part = BOS_StringInitFromBytes(rest, (size_t)(stop - rest));
        BOS_ListNode* node = part ? BOS_ListCreate(part, BOS_StringFreeData) : NULL;
        if (!node) {
            BOS_StringFree(&part);
            BOS_ListFree(&list);
            return NULL;
        }
        if (last)
            last->next = node;      // keeping the last node makes this linear
        else
            list = node;
        last = node;
        if (stop == end)
            return list;
        rest = stop + separator_size;
        if (separator_size == 0 && rest == end)
            return list;
    }
}

BOS_StringUTF8* BOS_StringJoin(const BOS_ListNode* list, const char* separator) {
    if (!separator)
        return NULL;
    BOS_StringUTF8* result = BOS_StringCreate();
    for (const BOS_ListNode* node = list; node && result; node = node->next) {
        if ((node != list && BOS_StringAppend(result, separator) != 0)
            || BOS_StringAppendString(result, node->data) != 0)
            BOS_StringFree(&result);
    }
    return result;
}
