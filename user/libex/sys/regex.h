// regex.h: small regular expressions on UTF-8 text
// Part of sys.lib (user/libex/sys).
#pragma once
#include <stdbool.h>
#include "utf8-string.h"

#ifdef __cplusplus
extern "C" {
#endif

// Regular expressions
//
// A small, practical subset, matched character by character, so "č" is one
// character for "." and inside [...]:
//
//   x        the character x; anything not listed below stands for itself
//   .        any character
//   [abc]    one of them; ranges [a-z0-9], negated [^,;], and the escapes below
//   \d \D    a digit 0-9, or not
//   \w \W    a word character, or not: a letter (ASCII, Latin-1, Latin Extended-A),
//            a digit or _
//   \s \S    whitespace (as BOS_StringTrim sees it), or not
//   \t \n \r a tab, a new line, a carriage return
//   \x       x itself, for the special ones: \. \* \[ \\ ...
//   a* a+ a? none or more, one or more, none or one of a; as many as possible
//   ^ $      at the very start: the beginning of the text; at the very end: its end
//
// Groups, alternation and counts ( ) | { } are not supported: a pattern with
// them is invalid (escape them to mean the characters). Positions and lengths
// are in characters, like the rest of the string functions.
#define BOS_REGEX_IGNORE_CASE 1     // flags: "Č" matches "č", [a-z] matches "Q"

bool BOS_RegexValid(const char* pattern);
// Whether the whole text matches. False for an invalid pattern too.
bool BOS_RegexMatch(const char* pattern, const char* text, int flags);
// The first match at or after character `start`: its index, with its length in
// *match_length (may be NULL). -1 if there is none, -2 if the pattern is invalid.
int  BOS_RegexSearch(const char* pattern, const char* text, int flags, int start, int* match_length);
// The same for a BOS_StringUTF8.
bool BOS_StringMatches(const BOS_StringUTF8* str, const char* pattern, int flags);
int  BOS_StringSearch(const BOS_StringUTF8* str, const char* pattern, int flags, int start, int* match_length);

#ifdef __cplusplus
}
#endif
