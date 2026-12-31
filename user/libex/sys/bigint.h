// bigint.h: integers of any size, BOS_BigInteger
// Part of sys.lib (user/libex/sys).
//
// Signed, as large as memory allows. Arithmetic works like the C operators on
// int, without overflow: division rounds toward zero, and the remainder has
// the sign of the dividend (-7 / 2 = -3, -7 % 2 = -1).
//
// The operations write their result into an existing number, which may be one
// of the operands, so a loop needs no new allocations:
//
//     BOS_AUTO_BIGINT f = BOS_BigIntFromInt(1);
//     BOS_AUTO_BIGINT i = BOS_BigIntCreate();
//     for (int n = 2; n <= 100; n++) {
//         BOS_BigIntSetInt(i, n);
//         BOS_BigIntMul(f, f, i);                  // f = f * i
//     }
//     BOS_AUTO_STRING s = BOS_BigIntToString(f, 10);   // 100! = 9332621544...
//
// Functions that return int give 0, or -1 on an error: out of memory, division
// by zero, an argument that is NULL or out of range. The result is then left
// as it was. The ones that make a new number give NULL. Free every new number
// with BOS_BigIntFree().
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "util.h"
#include "utf8-string.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BOS_BigInteger BOS_BigInteger;

// ---- making and freeing ----
BOS_BigInteger* BOS_BigIntCreate(void);                         // 0
BOS_BigInteger* BOS_BigIntFromInt(BOS_i64 value);
BOS_BigInteger* BOS_BigIntFromUInt(BOS_u64 value);
// Digits in base 2 to 36 (letters in either case), with an optional + or -.
// Base 0 reads the base from a prefix: 0x (16), 0b (2), else 10. NULL if the
// text isn't a number: empty, a digit too big for the base, anything else.
BOS_BigInteger* BOS_BigIntFromString(const char* text, int base);
// An unsigned number, most significant byte first, as in hashes and keys.
BOS_BigInteger* BOS_BigIntFromBytes(const BOS_u8* bytes, size_t size);
BOS_BigInteger* BOS_BigIntCopy(const BOS_BigInteger* a);
void            BOS_BigIntFree(BOS_BigInteger** a);             // and sets *a to NULL

// ---- setting ----
int BOS_BigIntSet(BOS_BigInteger* result, const BOS_BigInteger* a);
int BOS_BigIntSetInt(BOS_BigInteger* result, BOS_i64 value);

// ---- reading ----
bool   BOS_BigIntIsZero(const BOS_BigInteger* a);
bool   BOS_BigIntIsNegative(const BOS_BigInteger* a);
int    BOS_BigIntSign(const BOS_BigInteger* a);                 // -1, 0 or 1
size_t BOS_BigIntBitLength(const BOS_BigInteger* a);            // of |a|; 0 for 0
// The value, if it fits; -1 if it doesn't (or is negative, for the unsigned one).
int    BOS_BigIntToInt64(const BOS_BigInteger* a, BOS_i64* out);
int    BOS_BigIntToUInt64(const BOS_BigInteger* a, BOS_u64* out);
// In base 2 to 36, lower-case letters, "-" in front if negative. NULL on an error.
BOS_StringUTF8* BOS_BigIntToString(const BOS_BigInteger* a, int base);
// |a|, most significant byte first. Returns how many bytes it needs (0 for 0).
// If that fits in `size`, writes it to the end of out[0..size) and fills the
// front with zeros, so a fixed width like 32 bytes comes out padded.
size_t BOS_BigIntToBytes(const BOS_BigInteger* a, BOS_u8* out, size_t size);

// ---- comparing ----
int BOS_BigIntCompare(const BOS_BigInteger* a, const BOS_BigInteger* b);    // <0, 0, >0
int BOS_BigIntCompareInt(const BOS_BigInteger* a, BOS_i64 b);

// ---- arithmetic: result = ... ----
int BOS_BigIntAdd(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b);
int BOS_BigIntSub(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b);
int BOS_BigIntMul(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b);
// quotient = a / b and remainder = a % b; either may be NULL. -1 if b is 0.
int BOS_BigIntDivMod(BOS_BigInteger* quotient, BOS_BigInteger* remainder,
                     const BOS_BigInteger* a, const BOS_BigInteger* b);
int BOS_BigIntNeg(BOS_BigInteger* result, const BOS_BigInteger* a);         // -a
int BOS_BigIntAbs(BOS_BigInteger* result, const BOS_BigInteger* a);         // |a|
// |a| shifted, keeping the sign of a: -5 >> 1 is -2 (not -3 as with >> on int).
int BOS_BigIntShiftLeft(BOS_BigInteger* result, const BOS_BigInteger* a, size_t bits);
int BOS_BigIntShiftRight(BOS_BigInteger* result, const BOS_BigInteger* a, size_t bits);
int BOS_BigIntPow(BOS_BigInteger* result, const BOS_BigInteger* base, BOS_u32 exponent);
// (base ^ exponent) mod modulus, in [0, modulus): the core of RSA and
// Diffie-Hellman. -1 if exponent < 0 or modulus <= 0.
int BOS_BigIntPowMod(BOS_BigInteger* result, const BOS_BigInteger* base,
                     const BOS_BigInteger* exponent, const BOS_BigInteger* modulus);
// The greatest common divisor of |a| and |b|; gcd(0, 0) is 0.
int BOS_BigIntGcd(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b);

#define BOS_AUTO_BIGINT BOS_CLEANUP(BOS_BigIntFree) BOS_BigInteger*

#ifdef __cplusplus
}
#endif
