#include "base/utf8.h"

/* What a first byte says: the length of the sequence (0 if it can't start one),
   the bits it carries, and the range the second byte must be in. The ranges are
   what rules out overlong forms, surrogates and codes past U+10FFFF early, so
   that a broken sequence is noticed at the first byte that breaks it. */
static unsigned lead(unsigned char c, uint32_t* bits, unsigned char* low, unsigned char* high) {
    *low = 0x80;
    *high = 0xBF;
    if (c >= 0xC2 && c <= 0xDF) { *bits = c & 0x1F; return 2; }
    if (c >= 0xE0 && c <= 0xEF) {
        *bits = c & 0x0F;
        if (c == 0xE0) *low = 0xA0;         /* below: fits in 2 bytes */
        if (c == 0xED) *high = 0x9F;        /* above: surrogates */
        return 3;
    }
    if (c >= 0xF0 && c <= 0xF4) {
        *bits = c & 0x07;
        if (c == 0xF0) *low = 0x90;         /* below: fits in 3 bytes */
        if (c == 0xF4) *high = 0x8F;        /* above: past U+10FFFF */
        return 4;
    }
    return 0;                               /* a continuation byte, C0, C1, F5-FF */
}

size_t utf8_decode(const char* s, size_t length, uint32_t* code) {
    if (length == 0)
        return 0;
    unsigned char c = (unsigned char)s[0];
    if (c < 0x80) {
        *code = c;
        return 1;
    }
    uint32_t bits;
    unsigned char low, high;
    size_t total = lead(c, &bits, &low, &high);
    if (total == 0) {
        *code = UTF8_REPLACEMENT;
        return 1;
    }
    for (size_t i = 1; i < total; i++) {
        unsigned char b = i < length ? (unsigned char)s[i] : 0;
        if (i >= length || b < low || b > high) {
            *code = UTF8_REPLACEMENT;       /* the part before this byte is one broken character */
            return i;
        }
        bits = bits << 6 | (b & 0x3F);
        low = 0x80;
        high = 0xBF;
    }
    *code = bits;
    return total;
}

size_t utf8_encode(uint32_t code, char out[UTF8_MAX_BYTES]) {
    if (code < 0x80) {
        out[0] = (char)code;
        return 1;
    }
    if (code < 0x800) {
        out[0] = (char)(0xC0 | code >> 6);
        out[1] = (char)(0x80 | (code & 0x3F));
        return 2;
    }
    if ((code >= 0xD800 && code < 0xE000) || code > 0x10FFFF)
        return 0;
    if (code < 0x10000) {
        out[0] = (char)(0xE0 | code >> 12);
        out[1] = (char)(0x80 | (code >> 6 & 0x3F));
        out[2] = (char)(0x80 | (code & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | code >> 18);
    out[1] = (char)(0x80 | (code >> 12 & 0x3F));
    out[2] = (char)(0x80 | (code >> 6 & 0x3F));
    out[3] = (char)(0x80 | (code & 0x3F));
    return 4;
}

size_t utf8_previous(const char* s, size_t position) {
    if (position == 0)
        return 0;
    size_t start = position - 1;
    for (int k = 0; k < UTF8_MAX_BYTES - 1 && start > 0 && ((unsigned char)s[start] & 0xC0) == 0x80; k++)
        start--;
    uint32_t code;
    if (utf8_decode(s + start, position - start, &code) == position - start)
        return start;
    return position - 1;                    /* broken: one byte at a time */
}

bool utf8_valid(const char* s, size_t length) {
    for (size_t i = 0; i < length;) {
        uint32_t code;
        size_t n = utf8_decode(s + i, length - i, &code);
        if (code == UTF8_REPLACEMENT &&         /* broken, unless it really is U+FFFD */
            !(n == 3 && (unsigned char)s[i] == 0xEF && (unsigned char)s[i + 1] == 0xBF &&
              (unsigned char)s[i + 2] == 0xBD))
            return false;
        i += n;
    }
    return true;
}

size_t utf8_count(const char* s, size_t length) {
    size_t count = 0;
    for (size_t i = 0; i < length; count++) {
        uint32_t code;
        i += utf8_decode(s + i, length - i, &code);
    }
    return count;
}

int utf8_feed(struct utf8_decoder* d, unsigned char byte, uint32_t out[2]) {
    int n = 0;
    if (d->needed) {
        unsigned char low = d->needed + 1 == d->total ? d->low : 0x80;
        unsigned char high = d->needed + 1 == d->total ? d->high : 0xBF;
        if (byte >= low && byte <= high) {
            d->code = d->code << 6 | (byte & 0x3F);
            if (--d->needed)
                return 0;
            out[0] = d->code;
            return 1;
        }
        out[n++] = UTF8_REPLACEMENT;        /* what came before is broken; this byte starts afresh */
        d->needed = 0;
    }
    if (byte < 0x80) {
        out[n++] = byte;
        return n;
    }
    uint32_t bits;
    unsigned total = lead(byte, &bits, &d->low, &d->high);
    if (total == 0) {
        out[n++] = UTF8_REPLACEMENT;
        return n;
    }
    d->code = bits;
    d->total = (uint8_t)total;
    d->needed = (uint8_t)(total - 1);
    return n;
}
