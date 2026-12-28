/* UTF-8, the encoding of all text in BinkOS: file names, the console, the keyboard.
   Shared by the kernel and programs (#include <base/utf8.h>). Plain C. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UTF8_REPLACEMENT 0xFFFDu    /* what broken input decodes to: "?" in a box */
#define UTF8_MAX_BYTES   4          /* the longest character */

/* One character from the start of s (at most `length` bytes). Stores it in *code
   and returns the bytes it used: at least 1, so a loop always moves on. A broken
   sequence (a stray continuation byte, a cut-off or overlong one, a surrogate, a
   code past U+10FFFF) gives UTF8_REPLACEMENT and uses its bytes up to the one
   that breaks it, at least 1, as Unicode recommends. 0 if length is 0. */
size_t utf8_decode(const char* s, size_t length, uint32_t* code);

/* Writes code as 1 to 4 bytes into out. 0, and nothing written, if code is not
   a character (a surrogate, or past U+10FFFF). */
size_t utf8_encode(uint32_t code, char out[UTF8_MAX_BYTES]);

/* Where the character that ends just before `position` starts: what Backspace
   removes. 0 if position is 0. A broken sequence counts as single bytes. */
size_t utf8_previous(const char* s, size_t position);

/* True if all `length` bytes of s are valid UTF-8. */
bool utf8_valid(const char* s, size_t length);

/* The number of characters in the first `length` bytes: what a monospaced font
   needs in columns. A broken part counts as one, as utf8_decode() sees it. */
size_t utf8_count(const char* s, size_t length);

/* For text that arrives a byte at a time, like the console's. Start with {0}. */
struct utf8_decoder {
    uint32_t code;      /* collected so far */
    uint8_t  needed;    /* continuation bytes still to come */
    uint8_t  total;     /* bytes of the whole sequence */
    uint8_t  low, high; /* the range of its second byte */
};

/* Feeds one byte. Returns how many characters it completes, 0 to 2, in out[]: 2
   when it breaks a sequence that was started (UTF8_REPLACEMENT for that, then
   this byte's own character, if it is one by itself). */
int utf8_feed(struct utf8_decoder* d, unsigned char byte, uint32_t out[2]);

#ifdef __cplusplus
}
#endif
