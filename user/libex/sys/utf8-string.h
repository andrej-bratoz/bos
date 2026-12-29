// utf8-string.h: BOS_StringUTF8, a growable UTF-8 string
// Part of sys.lib (user/libex/sys).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "util.h"
#include "list.h"

#ifdef __cplusplus
extern "C" {
#endif

// String
//
// A growable string of UTF-8 text. It is always valid UTF-8 and ends with a NUL,
// so BOS_StringRaw() can go straight to printf or open(): bytes that aren't
// UTF-8 become U+FFFD when they come in, and text stops at a NUL byte.
//
// Positions and counts are in characters (code points), not bytes: in "čaj",
// 'a' is at 1. Finding a position walks the string from the start.
//
// Functions that return int give 0, or -1 if a position is out of range, an
// argument is NULL or memory ran out; the string is then unchanged. The ones
// that make a new string give NULL for the same reasons. Free every new string
// with BOS_StringFree().
typedef struct BOS_StringUTF8 BOS_StringUTF8;

// ---- making and freeing ----
BOS_StringUTF8* BOS_StringCreate(void);                                     // ""
BOS_StringUTF8* BOS_StringInitFromRaw(const char* ch);                      // a copy of a C string
BOS_StringUTF8* BOS_StringInitFromBytes(const char* bytes, size_t size);    // up to size bytes, or a NUL
BOS_StringUTF8* BOS_StringInitFormat(const char* format, ...) __attribute__((format(printf, 1, 2)));
BOS_StringUTF8* BOS_StringCopy(const BOS_StringUTF8* str);
BOS_StringUTF8* BOS_StringSubstring(const BOS_StringUTF8* str, int start, int count);   // count is cut at the end
void            BOS_StringFree(BOS_StringUTF8** str);                       // and sets *str to NULL
void            BOS_StringFreeData(void* str);      // a BOS_ListFreeFn, for lists of strings

// ---- reading ----
const char* BOS_StringRaw(const BOS_StringUTF8* str);       // valid until the string changes; "" for NULL
int         BOS_StringLength(const BOS_StringUTF8* str);    // characters
int         BOS_StringSizeBytes(const BOS_StringUTF8* str); // bytes, without the NUL
bool        BOS_StringIsEmpty(const BOS_StringUTF8* str);
uint32_t    BOS_StringCharAt(const BOS_StringUTF8* str, int index);     // 0 if out of range

// ---- changing ----
int  BOS_StringAppend(BOS_StringUTF8* str, const char* ch);
int  BOS_StringAppendString(BOS_StringUTF8* str, const BOS_StringUTF8* other);
int  BOS_StringAppendChar(BOS_StringUTF8* str, uint32_t code);          // -1 if code isn't a character
int  BOS_StringAppendFormat(BOS_StringUTF8* str, const char* format, ...) __attribute__((format(printf, 2, 3)));
int  BOS_StringInsert(BOS_StringUTF8* str, int index, const char* ch); // index = length appends
int  BOS_StringRemove(BOS_StringUTF8* str, int index, int count);      // count is cut at the end
void BOS_StringClear(BOS_StringUTF8* str);
// Whitespace is the ASCII kind (space, \t, \n, \v, \f, \r) and the no-break space U+00A0.
void BOS_StringTrim(BOS_StringUTF8* str);
void BOS_StringTrimLeft(BOS_StringUTF8* str);
void BOS_StringTrimRight(BOS_StringUTF8* str);
// Case of ASCII, Latin-1 and Latin Extended-A: "Čaj ß" -> "čaj ß" / "ČAJ ß".
void BOS_StringToLower(BOS_StringUTF8* str);
void BOS_StringToUpper(BOS_StringUTF8* str);
int  BOS_StringReplace(BOS_StringUTF8* str, const char* from, const char* to);  // how many, or -1

// ---- single characters (code points) ----
// Case of ASCII, Latin-1 and Latin Extended-A, as BOS_StringToLower/ToUpper use it.
uint32_t BOS_CharToLower(uint32_t code);
uint32_t BOS_CharToUpper(uint32_t code);

// ---- comparing and searching ----
int  BOS_StringCompare(const BOS_StringUTF8* a, const BOS_StringUTF8* b);  // <0, 0, >0, by code point
bool BOS_StringEquals(const BOS_StringUTF8* a, const BOS_StringUTF8* b);
bool BOS_StringEqualsRaw(const BOS_StringUTF8* str, const char* ch);
bool BOS_StringStartsWith(const BOS_StringUTF8* str, const char* ch);
bool BOS_StringEndsWith(const BOS_StringUTF8* str, const char* ch);
int  BOS_StringFind(const BOS_StringUTF8* str, const char* ch, int start);  // index of the first match from start, or -1
bool BOS_StringContains(const BOS_StringUTF8* str, const char* ch);

// ---- lists of strings ----
// The parts between the separators, as a list of BOS_StringUTF8* that frees
// them (BOS_ListFree). "a,,b" gives "a", "" and "b"; an empty separator
// gives every character. Never empty: NULL means out of memory.
BOS_ListNode* BOS_StringSplit(const BOS_StringUTF8* str, const char* separator);
// The strings of a list like that, with separator between them.
BOS_StringUTF8*     BOS_StringJoin(const BOS_ListNode* list, const char* separator);

#define BOS_AUTO_STRING     BOS_CLEANUP(BOS_StringFree) BOS_StringUTF8*

#ifdef __cplusplus
}
#endif
