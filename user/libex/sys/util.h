// util.h: automatic cleanup and other GCC helpers for C
// Part of sys.lib (user/libex/sys).
#pragma once
#include <stdio.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BOS_GCC_LAMBDA(return_type, body_and_args) \
  ({ return_type __fn__ body_and_args __fn__; })

// Automatic cleanup
//
// A variable declared with one of these is freed when it goes out of scope:
// at the closing }, at a return, a break or a goto out of the block. This uses
// GCC's (and Clang's) cleanup attribute, so it works in C; C++ has destructors.
//
//     bool is_ini_name(const char* name) {
//         BOS_AUTO_STRING s = BOS_StringInitFromRaw(name);
//         BOS_StringToLower(s);
//         return BOS_StringEndsWith(s, ".ini");      // s is freed after this
//     }
//
// Always give the variable a value where it is declared, if only NULL: the
// cleanup runs on whatever is in it. NULL is fine, nothing is freed. To keep
// the object after all, e.g. to return it, take it out with BOS_TAKE, which
// leaves NULL behind:
//
//     BOS_AUTO_STRING s = BOS_StringCreate();
//     if (BOS_StringAppend(s, "...") != 0)
//         return NULL;                                // s is freed
//     return BOS_TAKE(s);                             // s is kept
//
// BOS_AUTO_FILE ignores what fclose returns. For a file you write, call fclose
// yourself and check it (the disk may be full), then set the variable to NULL.
#define BOS_CLEANUP(function) __attribute__((cleanup(function)))

// For one kind of object each; the others are in its header:
// BOS_AUTO_LIST (list.h), BOS_AUTO_STRING (utf8-string.h), BOS_AUTO_INI_OBJ (ini.h).

#define BOS_AUTO_FREE       BOS_CLEANUP(BOS_FreeAt)         // BOS_AUTO_FREE char* p = malloc(10);
#define BOS_AUTO_FILE       BOS_CLEANUP(BOS_CloseFileAt) FILE*

// The value of a BOS_AUTO_... variable, which is set to NULL so that it isn't freed.
#define BOS_TAKE(variable) \
    ({ __typeof__(variable) bos_taken__ = (variable); (variable) = NULL; bos_taken__; })

// What BOS_AUTO_FREE and BOS_AUTO_FILE call, with the address of the variable.
static inline void BOS_FreeAt(void* variable) { free(*(void**)variable); }
static inline void BOS_CloseFileAt(FILE** file) { if (*file) fclose(*file); }

// types

typedef unsigned char BOS_u8;
typedef char BOS_i8;

typedef unsigned short BOS_u16;
typedef short BOS_i16;

typedef unsigned int BOS_u32;
typedef int BOS_i32;

typedef unsigned long long BOS_u64;
typedef long long BOS_i64;



#ifdef __cplusplus
}
#endif
