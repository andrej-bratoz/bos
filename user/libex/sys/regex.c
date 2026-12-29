// Regular expressions: see regex.h for what they can do.
//
// A backtracking matcher in the style of Rob Pike's (The Practice of
// Programming, chapter 9), extended with classes, escapes, + and ?. It reads the
// pattern as it goes; there is no compiled form. The pattern is checked once
// up front, so the matching code can trust it.
//
// Text is read a character (code point) at a time with utf8_decode. Broken
// UTF-8 in the text reads as U+FFFD, a byte or a few at a time.
#include <string.h>
#include <base/utf8.h>
#include "regex.h"

typedef struct {
    const char* end;        // of the text
    int         flags;      // BOS_REGEX_...
    bool        whole;      // the match must reach the end of the text
} Context;

enum AtomKind { ATOM_CHAR, ATOM_ANY, ATOM_CLASS, ATOM_ESCAPE };

// One piece of the pattern: what it matches, and how often.
typedef struct {
    enum AtomKind kind;
    uint32_t      code;         // ATOM_CHAR: the character; ATOM_ESCAPE: d D w W s S
    const char*   set;          // ATOM_CLASS: the items between [ (or [^) and ]
    const char*   set_end;
    bool          negate;       // [^...]
    char          repeat;       // 0, '*', '+' or '?'
    const char*   next;         // the rest of the pattern
} Atom;

// ---- characters ------------------------------------------------------------------

// One character of the pattern, which ends at its NUL.
static const char* read_char(const char* p, uint32_t* code) {
    return p + utf8_decode(p, strlen(p), code);
}

static bool is_digit(uint32_t c) { return c >= '0' && c <= '9'; }

static bool is_space(uint32_t c) {
    return c == ' ' || (c >= '\t' && c <= '\r') || c == 0xA0;
}

static bool is_word(uint32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '_'
        || (c >= 0xC0 && c <= 0x17F && c != 0xD7 && c != 0xF7);    // À-ſ, but not × ÷
}

static bool is_class_escape(uint32_t e) {
    return e == 'd' || e == 'D' || e == 'w' || e == 'W' || e == 's' || e == 'S';
}

static bool escape_matches(uint32_t e, uint32_t c) {
    switch (e) {
    case 'd': return is_digit(c);
    case 'D': return !is_digit(c);
    case 'w': return is_word(c);
    case 'W': return !is_word(c);
    case 's': return is_space(c);
    default:  return !is_space(c);      // 'S'
    }
}

// What \e means when it isn't a class escape.
static uint32_t escaped_char(uint32_t e) {
    return e == 't' ? '\t' : e == 'n' ? '\n' : e == 'r' ? '\r' : e;
}

// ---- reading the pattern ---------------------------------------------------------

// One item of a [...] class at *p: a character, or \d and the like (*escape is
// then set). Moves *p past it. False if the pattern ends inside it.
static bool read_class_item(const char** p, uint32_t* code, uint32_t* escape) {
    *escape = 0;
    if (**p == '\0')
        return false;
    if (**p == '\\') {
        if ((*p)[1] == '\0')
            return false;
        uint32_t e;
        *p = read_char(*p + 1, &e);
        if (is_class_escape(e))
            *escape = e;
        else
            *code = escaped_char(e);
        return true;
    }
    *p = read_char(*p, code);
    return true;
}

// Reads the atom at p, and the *, + or ? after it. False if the pattern is
// invalid there.
static bool read_atom(const char* p, Atom* a) {
    memset(a, 0, sizeof(*a));
    uint32_t c;
    const char* q = read_char(p, &c);
    switch (c) {
    case '*': case '+': case '?':           // nothing to repeat
    case '(': case ')': case '|': case '{': case '}':
        return false;                       // not supported
    case '.':
        a->kind = ATOM_ANY;
        break;
    case '\\': {
        if (*q == '\0')
            return false;
        uint32_t e;
        q = read_char(q, &e);
        if (is_class_escape(e)) {
            a->kind = ATOM_ESCAPE;
            a->code = e;
        } else {
            a->kind = ATOM_CHAR;
            a->code = escaped_char(e);
        }
        break;
    }
    case '[': {
        a->kind = ATOM_CLASS;
        if (*q == '^') {
            a->negate = true;
            q++;
        }
        a->set = q;
        // A ] right at the start is a character, so "[]a]" is ] or a.
        while (*q != ']' || q == a->set) {
            uint32_t low, high, escape, escape2;
            if (!read_class_item(&q, &low, &escape))
                return false;               // no closing ]
            if (*q == '-' && q[1] != ']' && q[1] != '\0') {
                q++;
                if (!read_class_item(&q, &high, &escape2) || escape || escape2 || low > high)
                    return false;           // [\d-z], [z-a]
            }
        }
        a->set_end = q;
        q++;                                // the ]
        break;
    }
    default:
        a->kind = ATOM_CHAR;
        a->code = c;
    }
    if (*q == '*' || *q == '+' || *q == '?') {
        a->repeat = *q++;
        if (*q == '*' || *q == '+' || *q == '?')
            return false;                   // a**, a+? (lazy) and the like
    }
    a->next = q;
    return true;
}

bool BOS_RegexValid(const char* pattern) {
    if (!pattern)
        return false;
    const char* p = pattern[0] == '^' ? pattern + 1 : pattern;
    while (*p && !(p[0] == '$' && p[1] == '\0')) {
        Atom a;
        if (!read_atom(p, &a))
            return false;
        p = a.next;
    }
    return true;
}

// ---- matching --------------------------------------------------------------------

static bool class_contains(const Atom* a, uint32_t c) {
    const char* q = a->set;
    while (q < a->set_end) {
        uint32_t low, high, escape, escape2;
        read_class_item(&q, &low, &escape);
        if (escape) {
            if (escape_matches(escape, c))
                return true;
        } else if (*q == '-' && q + 1 < a->set_end) {
            q++;
            read_class_item(&q, &high, &escape2);
            if (c >= low && c <= high)
                return true;
        } else if (c == low) {
            return true;
        }
    }
    return false;
}

static bool atom_matches(const Atom* a, uint32_t c, const Context* ctx) {
    bool ignore_case = ctx->flags & BOS_REGEX_IGNORE_CASE;
    switch (a->kind) {
    case ATOM_ANY:
        return true;
    case ATOM_ESCAPE:
        return escape_matches(a->code, c);
    case ATOM_CHAR:
        return c == a->code
            || (ignore_case && BOS_CharToLower(c) == BOS_CharToLower(a->code));
    default: {      // ATOM_CLASS
        bool in = class_contains(a, c)
            || (ignore_case && (class_contains(a, BOS_CharToLower(c))
                                || class_contains(a, BOS_CharToUpper(c))));
        return in != a->negate;
    }
    }
}

// Where the text is after the atom matched one character at t, or NULL.
static const char* match_one(const Atom* a, const char* t, const Context* ctx) {
    if (t >= ctx->end)
        return NULL;
    uint32_t c;
    size_t used = utf8_decode(t, (size_t)(ctx->end - t), &c);
    return atom_matches(a, c, ctx) ? t + used : NULL;
}

static const char* match_here(const char* p, const char* t, const Context* ctx);

// a* and a+: take as many as possible, then give them back one at a time until
// the rest of the pattern matches. Where each one ended is remembered, since
// UTF-8 can't reliably be read backwards when it is broken.
static const char* match_repeat(const Atom* a, const char* t, const Context* ctx) {
    const char* small[64];
    const char** ends = small;
    size_t count = 0, capacity = 64;
    ends[count++] = t;
    const char* next;
    while ((next = match_one(a, ends[count - 1], ctx)) != NULL) {
        if (count == capacity) {
            capacity *= 2;
            const char** bigger = ends == small ? malloc(capacity * sizeof(*ends))
                                                : realloc(ends, capacity * sizeof(*ends));
            if (!bigger)
                break;              // out of memory: try with what we have
            if (ends == small)
                memcpy(bigger, small, sizeof(small));
            ends = bigger;
        }
        ends[count++] = next;
    }
    size_t minimum = a->repeat == '+' ? 1 : 0;
    const char* result = NULL;
    for (size_t k = count; k-- > minimum && !result; )
        result = match_here(a->next, ends[k], ctx);
    if (ends != small)
        free(ends);
    return result;
}

// Matches the pattern p at t. Returns where the match ends, or NULL.
static const char* match_here(const char* p, const char* t, const Context* ctx) {
    if (*p == '\0')
        return !ctx->whole || t == ctx->end ? t : NULL;
    if (p[0] == '$' && p[1] == '\0')
        return t == ctx->end ? t : NULL;
    Atom a;
    read_atom(p, &a);
    switch (a.repeat) {
    case '*':
    case '+':
        return match_repeat(&a, t, ctx);
    case '?': {
        const char* after = match_one(&a, t, ctx);
        const char* result = after ? match_here(a.next, after, ctx) : NULL;
        return result ? result : match_here(a.next, t, ctx);
    }
    default: {
        const char* after = match_one(&a, t, ctx);
        return after ? match_here(a.next, after, ctx) : NULL;
    }
    }
}

// ---- the functions -------------------------------------------------------------

static int search(const char* pattern, const char* text, int flags, int start,
                  int* match_length, bool whole) {
    if (!BOS_RegexValid(pattern))
        return -2;
    if (!text || start < 0)
        return -1;
    Context ctx = { text + strlen(text), flags, whole };
    bool anchored = pattern[0] == '^';
    const char* p = anchored ? pattern + 1 : pattern;

    const char* t = text;
    uint32_t c;
    for (int i = 0; i < start; i++) {
        if (t == ctx.end)
            return -1;
        t += utf8_decode(t, (size_t)(ctx.end - t), &c);
    }
    for (int index = start; ; index++) {
        const char* end = match_here(p, t, &ctx);
        if (end) {
            if (match_length)
                *match_length = (int)utf8_count(t, (size_t)(end - t));
            return index;
        }
        if (anchored || whole || t == ctx.end)
            return -1;
        t += utf8_decode(t, (size_t)(ctx.end - t), &c);
    }
}

bool BOS_RegexMatch(const char* pattern, const char* text, int flags) {
    return search(pattern, text, flags, 0, NULL, true) == 0;
}

int BOS_RegexSearch(const char* pattern, const char* text, int flags, int start, int* match_length) {
    if (pattern && pattern[0] == '^' && start > 0)
        return BOS_RegexValid(pattern) ? -1 : -2;   // ^ is the start of the text
    return search(pattern, text, flags, start, match_length, false);
}

bool BOS_StringMatches(const BOS_StringUTF8* str, const char* pattern, int flags) {
    return str && BOS_RegexMatch(pattern, BOS_StringRaw(str), flags);
}

int BOS_StringSearch(const BOS_StringUTF8* str, const char* pattern, int flags, int start, int* match_length) {
    if (!str)
        return -1;
    return BOS_RegexSearch(pattern, BOS_StringRaw(str), flags, start, match_length);
}
