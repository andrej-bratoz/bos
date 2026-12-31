// BOS_BigInteger: see bigint.h.
//
// A number is a sign and a magnitude. The magnitude is an array of 32-bit
// "limbs", the least significant first, so 2^32 + 5 is { 5, 1 }. A product of
// two limbs and a carry fits in 64 bits, which keeps every step plain C.
//
// Every number is kept normalized: no zero limbs at the top, and 0 has no
// limbs and is never negative. The magnitude routines (mag_...) work on bare
// limb arrays; the public functions add the signs. Each public operation
// builds its result in a new array and only then puts it into `result`, so a
// result may be one of its own operands, and a failure leaves it unchanged.
#include <string.h>
#include "bigint.h"

struct BOS_BigInteger {
    BOS_u32* limbs;
    size_t   length;        // limbs in use
    bool     negative;
};

typedef BOS_u32 limb;
typedef BOS_u64 wide;

// ---- magnitudes ------------------------------------------------------------------

static size_t trimmed(const limb* a, size_t n) {
    while (n > 0 && a[n - 1] == 0)
        n--;
    return n;
}

static int mag_compare(const limb* a, size_t an, const limb* b, size_t bn) {
    if (an != bn)
        return an < bn ? -1 : 1;
    for (size_t i = an; i-- > 0; )
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

// r = a + b; r has room for max(an, bn) + 1 limbs. Returns its length.
static size_t mag_add(limb* r, const limb* a, size_t an, const limb* b, size_t bn) {
    if (an < bn) {
        const limb* t = a; a = b; b = t;
        size_t tn = an; an = bn; bn = tn;
    }
    wide carry = 0;
    for (size_t i = 0; i < an; i++) {
        wide sum = (wide)a[i] + (i < bn ? b[i] : 0) + carry;
        r[i] = (limb)sum;
        carry = sum >> 32;
    }
    r[an] = (limb)carry;
    return trimmed(r, an + 1);
}

// r = a - b, where a >= b; r has room for an limbs.
static size_t mag_sub(limb* r, const limb* a, size_t an, const limb* b, size_t bn) {
    wide borrow = 0;
    for (size_t i = 0; i < an; i++) {
        wide d = (wide)a[i] - (i < bn ? b[i] : 0) - borrow;
        r[i] = (limb)d;
        borrow = (d >> 32) & 1;     // 1 if it wrapped
    }
    return trimmed(r, an);
}

// r = a * b; r has room for an + bn limbs and isn't a or b.
static size_t mag_mul(limb* r, const limb* a, size_t an, const limb* b, size_t bn) {
    memset(r, 0, (an + bn) * sizeof(limb));
    for (size_t i = 0; i < an; i++) {
        wide carry = 0;
        for (size_t j = 0; j < bn; j++) {
            wide t = (wide)a[i] * b[j] + r[i + j] + carry;
            r[i + j] = (limb)t;
            carry = t >> 32;
        }
        r[i + bn] = (limb)carry;
    }
    return trimmed(r, an + bn);
}

// q = a / d for a single limb d != 0; q has room for an limbs (and may be a).
// Returns the remainder.
static limb mag_div_small(limb* q, const limb* a, size_t an, limb d) {
    wide rest = 0;
    for (size_t i = an; i-- > 0; ) {
        wide cur = (rest << 32) | a[i];
        q[i] = (limb)(cur / d);
        rest = cur % d;
    }
    return (limb)rest;
}

static int leading_zeros(limb x) {
    return x ? __builtin_clz(x) : 32;
}

// q = u / v and r = u % v, by Knuth's Algorithm D (The Art of Computer
// Programming, vol. 2, 4.3.1), as in Hacker's Delight's divmnu. Needs
// un >= vn >= 2 and v normalized; q has room for un - vn + 1 limbs, r for vn.
// Returns false if out of memory.
static bool mag_divmod(limb* q, limb* r, const limb* u, size_t un, const limb* v, size_t vn) {
    // Shift both so that the top bit of v is set: then the estimate of each
    // quotient limb from the top two limbs is off by at most 2.
    int s = leading_zeros(v[vn - 1]);
    limb* vs = malloc(vn * sizeof(limb));
    limb* us = malloc((un + 1) * sizeof(limb));
    if (!vs || !us) {
        free(vs);
        free(us);
        return false;
    }
    for (size_t i = vn - 1; i > 0; i--)
        vs[i] = (v[i] << s) | (s ? (limb)((wide)v[i - 1] >> (32 - s)) : 0);
    vs[0] = v[0] << s;
    us[un] = s ? (limb)((wide)u[un - 1] >> (32 - s)) : 0;
    for (size_t i = un - 1; i > 0; i--)
        us[i] = (u[i] << s) | (s ? (limb)((wide)u[i - 1] >> (32 - s)) : 0);
    us[0] = u[0] << s;

    const wide base = (wide)1 << 32;
    for (size_t j = un - vn + 1; j-- > 0; ) {
        // Estimate this quotient limb from the top limbs, and correct it.
        wide top = ((wide)us[j + vn] << 32) | us[j + vn - 1];
        wide qhat = top / vs[vn - 1];
        wide rhat = top % vs[vn - 1];
        while (qhat >= base || qhat * vs[vn - 2] > ((rhat << 32) | us[j + vn - 2])) {
            qhat--;
            rhat += vs[vn - 1];
            if (rhat >= base)
                break;
        }
        // Subtract qhat * v from this part of u.
        BOS_i64 t;
        wide borrow = 0;
        for (size_t i = 0; i < vn; i++) {
            wide p = qhat * vs[i];
            t = (BOS_i64)us[i + j] - (BOS_i64)borrow - (BOS_i64)(p & 0xFFFFFFFFu);
            us[i + j] = (limb)t;
            borrow = (p >> 32) - (t >> 32);
        }
        t = (BOS_i64)us[j + vn] - (BOS_i64)borrow;
        us[j + vn] = (limb)t;
        q[j] = (limb)qhat;
        // Rarely, qhat was still one too big: add v back.
        if (t < 0) {
            q[j]--;
            wide carry = 0;
            for (size_t i = 0; i < vn; i++) {
                wide sum = (wide)us[i + j] + vs[i] + carry;
                us[i + j] = (limb)sum;
                carry = sum >> 32;
            }
            us[j + vn] += (limb)carry;
        }
    }
    // The remainder is what is left of u, shifted back.
    for (size_t i = 0; i < vn; i++)
        r[i] = (us[i] >> s) | (s ? (limb)((wide)us[i + 1] << (32 - s)) : 0);
    free(vs);
    free(us);
    return true;
}

// ---- numbers -----------------------------------------------------------------

static limb* new_limbs(size_t n) {
    return malloc((n ? n : 1) * sizeof(limb));
}

// Puts a new magnitude into r, which takes it over, and frees the old one.
static void assign(BOS_BigInteger* r, limb* limbs, size_t length, bool negative) {
    free(r->limbs);
    r->limbs = limbs;
    r->length = trimmed(limbs, length);
    r->negative = negative && r->length > 0;
}

static int set_u64(BOS_BigInteger* r, BOS_u64 value, bool negative) {
    limb* l = new_limbs(2);
    if (!l)
        return -1;
    l[0] = (limb)value;
    l[1] = (limb)(value >> 32);
    assign(r, l, 2, negative);
    return 0;
}

static BOS_u64 magnitude_of(BOS_i64 value) {
    return value < 0 ? (BOS_u64)0 - (BOS_u64)value : (BOS_u64)value;     // also for INT64_MIN
}

BOS_BigInteger* BOS_BigIntCreate(void) {
    return calloc(1, sizeof(BOS_BigInteger));
}

BOS_BigInteger* BOS_BigIntFromUInt(BOS_u64 value) {
    BOS_BigInteger* a = BOS_BigIntCreate();
    if (a && set_u64(a, value, false) != 0)
        BOS_BigIntFree(&a);
    return a;
}

BOS_BigInteger* BOS_BigIntFromInt(BOS_i64 value) {
    BOS_BigInteger* a = BOS_BigIntCreate();
    if (a && set_u64(a, magnitude_of(value), value < 0) != 0)
        BOS_BigIntFree(&a);
    return a;
}

static int digit_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return 99;
}

BOS_BigInteger* BOS_BigIntFromString(const char* text, int base) {
    if (!text || base < 0 || base == 1 || base > 36)
        return NULL;
    const char* p = text;
    bool negative = false;
    if (*p == '+' || *p == '-')
        negative = *p++ == '-';
    if (base == 0) {
        base = 10;
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
        else if (p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) { base = 2; p += 2; }
    }
    size_t digits = strlen(p);
    if (digits == 0)
        return NULL;
    // Each digit is at most 6 bits (base 36), so this is enough room.
    size_t capacity = digits * 6 / 32 + 2;
    limb* l = calloc(capacity, sizeof(limb));
    if (!l)
        return NULL;
    size_t n = 0;
    for (; *p; p++) {
        int d = digit_value(*p);
        if (d >= base) {
            free(l);
            return NULL;
        }
        wide carry = (wide)d;               // l = l * base + d
        for (size_t i = 0; i < n; i++) {
            wide t = (wide)l[i] * (wide)base + carry;
            l[i] = (limb)t;
            carry = t >> 32;
        }
        if (carry)
            l[n++] = (limb)carry;
    }
    BOS_BigInteger* a = BOS_BigIntCreate();
    if (!a) {
        free(l);
        return NULL;
    }
    assign(a, l, n, negative);
    return a;
}

BOS_BigInteger* BOS_BigIntFromBytes(const BOS_u8* bytes, size_t size) {
    if (!bytes && size)
        return NULL;
    size_t n = (size + 3) / 4;
    limb* l = calloc(n ? n : 1, sizeof(limb));
    BOS_BigInteger* a = l ? BOS_BigIntCreate() : NULL;
    if (!a) {
        free(l);
        return NULL;
    }
    for (size_t i = 0; i < size; i++) {         // byte i from the end goes to bit 8*i
        size_t k = size - 1 - i;
        l[i / 4] |= (limb)bytes[k] << (8 * (i % 4));
    }
    assign(a, l, n, false);
    return a;
}

BOS_BigInteger* BOS_BigIntCopy(const BOS_BigInteger* a) {
    BOS_BigInteger* c = a ? BOS_BigIntCreate() : NULL;
    if (c && BOS_BigIntSet(c, a) != 0)
        BOS_BigIntFree(&c);
    return c;
}

void BOS_BigIntFree(BOS_BigInteger** a) {
    if (!a || !*a)
        return;
    free((*a)->limbs);
    free(*a);
    *a = NULL;
}

int BOS_BigIntSet(BOS_BigInteger* result, const BOS_BigInteger* a) {
    if (!result || !a)
        return -1;
    if (result == a)
        return 0;
    limb* l = new_limbs(a->length);
    if (!l)
        return -1;
    if (a->length)
        memcpy(l, a->limbs, a->length * sizeof(limb));
    assign(result, l, a->length, a->negative);
    return 0;
}

int BOS_BigIntSetInt(BOS_BigInteger* result, BOS_i64 value) {
    return result ? set_u64(result, magnitude_of(value), value < 0) : -1;
}

// ---- reading -----------------------------------------------------------------

bool BOS_BigIntIsZero(const BOS_BigInteger* a) { return !a || a->length == 0; }
bool BOS_BigIntIsNegative(const BOS_BigInteger* a) { return a && a->negative; }

int BOS_BigIntSign(const BOS_BigInteger* a) {
    return BOS_BigIntIsZero(a) ? 0 : a->negative ? -1 : 1;
}

size_t BOS_BigIntBitLength(const BOS_BigInteger* a) {
    if (BOS_BigIntIsZero(a))
        return 0;
    return a->length * 32 - (size_t)leading_zeros(a->limbs[a->length - 1]);
}

int BOS_BigIntToUInt64(const BOS_BigInteger* a, BOS_u64* out) {
    if (!a || !out || a->negative || a->length > 2)
        return -1;
    *out = (a->length > 0 ? a->limbs[0] : 0) | (a->length > 1 ? (BOS_u64)a->limbs[1] << 32 : 0);
    return 0;
}

int BOS_BigIntToInt64(const BOS_BigInteger* a, BOS_i64* out) {
    BOS_u64 m;
    if (!a || !out || a->length > 2)
        return -1;
    BOS_BigInteger positive = { a->limbs, a->length, false };
    BOS_BigIntToUInt64(&positive, &m);
    if (a->negative) {
        if (m > (BOS_u64)1 << 63)
            return -1;
        *out = m == (BOS_u64)1 << 63 ? (BOS_i64)(-0x7FFFFFFFFFFFFFFFLL - 1) : -(BOS_i64)m;
    } else {
        if (m > 0x7FFFFFFFFFFFFFFFULL)
            return -1;
        *out = (BOS_i64)m;
    }
    return 0;
}

BOS_StringUTF8* BOS_BigIntToString(const BOS_BigInteger* a, int base) {
    if (!a || base < 2 || base > 36)
        return NULL;
    if (a->length == 0)
        return BOS_StringInitFromRaw("0");
    // Divide by the largest power of the base that fits in a limb, and turn
    // each remainder into that many digits: far fewer big divisions.
    limb chunk = (limb)base;
    int per_chunk = 1;
    while ((wide)chunk * (wide)base <= 0xFFFFFFFFu) {
        chunk *= (limb)base;
        per_chunk++;
    }
    size_t max_digits = BOS_BigIntBitLength(a) + 2;     // base 2 is the longest
    char* text = malloc(max_digits + 1);
    limb* work = new_limbs(a->length);
    if (!text || !work) {
        free(text);
        free(work);
        return NULL;
    }
    memcpy(work, a->limbs, a->length * sizeof(limb));
    size_t n = a->length, pos = max_digits;
    text[pos] = '\0';
    while (n > 0) {
        limb rest = mag_div_small(work, work, n, chunk);
        n = trimmed(work, n);
        for (int i = 0; i < per_chunk && (n > 0 || rest > 0); i++) {
            text[--pos] = "0123456789abcdefghijklmnopqrstuvwxyz"[rest % (limb)base];
            rest /= (limb)base;
        }
    }
    if (a->negative)
        text[--pos] = '-';
    BOS_StringUTF8* s = BOS_StringInitFromRaw(text + pos);
    free(text);
    free(work);
    return s;
}

size_t BOS_BigIntToBytes(const BOS_BigInteger* a, BOS_u8* out, size_t size) {
    size_t needed = (BOS_BigIntBitLength(a) + 7) / 8;
    if (!out || size < needed)
        return needed;
    memset(out, 0, size - needed);
    for (size_t i = 0; i < needed; i++)
        out[size - 1 - i] = (BOS_u8)(a->limbs[i / 4] >> (8 * (i % 4)));
    return needed;
}

// ---- comparing ---------------------------------------------------------------

int BOS_BigIntCompare(const BOS_BigInteger* a, const BOS_BigInteger* b) {
    int sa = BOS_BigIntSign(a), sb = BOS_BigIntSign(b);
    if (sa != sb)
        return sa < sb ? -1 : 1;
    int c = mag_compare(a ? a->limbs : NULL, a ? a->length : 0, b ? b->limbs : NULL, b ? b->length : 0);
    return sa < 0 ? -c : c;
}

int BOS_BigIntCompareInt(const BOS_BigInteger* a, BOS_i64 b) {
    BOS_u64 m = magnitude_of(b);
    limb l[2] = { (limb)m, (limb)(m >> 32) };
    BOS_BigInteger other = { l, trimmed(l, 2), b < 0 };
    return BOS_BigIntCompare(a, &other);
}

// ---- arithmetic --------------------------------------------------------------

// result = a + b, with b's sign flipped if `subtract`.
static int add_signed(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b, bool subtract) {
    if (!result || !a || !b)
        return -1;
    bool bneg = b->negative != subtract;
    size_t big = a->length > b->length ? a->length : b->length;
    limb* r = new_limbs(big + 1);
    if (!r)
        return -1;
    size_t n;
    bool negative;
    if (a->negative == bneg) {                  // same signs: add the magnitudes
        n = mag_add(r, a->limbs, a->length, b->limbs, b->length);
        negative = a->negative;
    } else if (mag_compare(a->limbs, a->length, b->limbs, b->length) >= 0) {
        n = mag_sub(r, a->limbs, a->length, b->limbs, b->length);
        negative = a->negative;
    } else {
        n = mag_sub(r, b->limbs, b->length, a->limbs, a->length);
        negative = bneg;
    }
    assign(result, r, n, negative);
    return 0;
}

int BOS_BigIntAdd(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b) {
    return add_signed(result, a, b, false);
}

int BOS_BigIntSub(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b) {
    return add_signed(result, a, b, true);
}

int BOS_BigIntMul(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b) {
    if (!result || !a || !b)
        return -1;
    limb* r = new_limbs(a->length + b->length);
    if (!r)
        return -1;
    size_t n = mag_mul(r, a->limbs, a->length, b->limbs, b->length);
    assign(result, r, n, a->negative != b->negative);
    return 0;
}

int BOS_BigIntDivMod(BOS_BigInteger* quotient, BOS_BigInteger* remainder,
                     const BOS_BigInteger* a, const BOS_BigInteger* b) {
    if (!a || !b || b->length == 0 || (!quotient && !remainder))
        return -1;
    size_t qn = a->length >= b->length ? a->length - b->length + 1 : 1;
    limb* q = new_limbs(qn);
    limb* r = new_limbs(b->length);
    if (!q || !r) {
        free(q);
        free(r);
        return -1;
    }
    size_t rn;
    if (mag_compare(a->limbs, a->length, b->limbs, b->length) < 0) {
        q[0] = 0;                               // |a| < |b|: 0, and a is left over
        qn = 1;
        if (a->length)                          // a zero has no limbs, not even an address
            memcpy(r, a->limbs, a->length * sizeof(limb));
        rn = a->length;
    } else if (b->length == 1) {
        r[0] = mag_div_small(q, a->limbs, a->length, b->limbs[0]);
        rn = 1;
    } else if (!mag_divmod(q, r, a->limbs, a->length, b->limbs, b->length)) {
        free(q);
        free(r);
        return -1;
    } else {
        rn = b->length;
    }
    // Rounded toward zero: the quotient is negative if the signs differ, the
    // remainder has the sign of a. Both are set before either is assigned,
    // since a or b may be one of them.
    bool qneg = a->negative != b->negative, rneg = a->negative;
    if (quotient)
        assign(quotient, q, qn, qneg);
    else
        free(q);
    if (remainder)
        assign(remainder, r, rn, rneg);
    else
        free(r);
    return 0;
}

int BOS_BigIntNeg(BOS_BigInteger* result, const BOS_BigInteger* a) {
    if (BOS_BigIntSet(result, a) != 0)
        return -1;
    result->negative = !result->negative && result->length > 0;
    return 0;
}

int BOS_BigIntAbs(BOS_BigInteger* result, const BOS_BigInteger* a) {
    if (BOS_BigIntSet(result, a) != 0)
        return -1;
    result->negative = false;
    return 0;
}

int BOS_BigIntShiftLeft(BOS_BigInteger* result, const BOS_BigInteger* a, size_t bits) {
    if (!result || !a)
        return -1;
    size_t limbs = bits / 32;
    int s = (int)(bits % 32);
    size_t n = a->length + limbs + 1;
    limb* r = calloc(n, sizeof(limb));
    if (!r)
        return -1;
    for (size_t i = 0; i < a->length; i++) {
        wide v = (wide)a->limbs[i] << s;
        r[i + limbs] |= (limb)v;
        r[i + limbs + 1] |= (limb)(v >> 32);
    }
    assign(result, r, n, a->negative);
    return 0;
}

int BOS_BigIntShiftRight(BOS_BigInteger* result, const BOS_BigInteger* a, size_t bits) {
    if (!result || !a)
        return -1;
    size_t limbs = bits / 32;
    int s = (int)(bits % 32);
    size_t n = a->length > limbs ? a->length - limbs : 0;
    limb* r = new_limbs(n);
    if (!r)
        return -1;
    for (size_t i = 0; i < n; i++) {
        wide v = a->limbs[i + limbs];
        if (i + limbs + 1 < a->length)
            v |= (wide)a->limbs[i + limbs + 1] << 32;
        r[i] = (limb)(v >> s);
    }
    assign(result, r, n, a->negative);
    return 0;
}

int BOS_BigIntPow(BOS_BigInteger* result, const BOS_BigInteger* base, BOS_u32 exponent) {
    if (!result || !base)
        return -1;
    // Square and multiply: base^13 = base^8 * base^4 * base^1.
    BOS_AUTO_BIGINT r = BOS_BigIntFromInt(1);
    BOS_AUTO_BIGINT b = BOS_BigIntCopy(base);
    if (!r || !b)
        return -1;
    for (; exponent; exponent >>= 1) {
        if ((exponent & 1) && BOS_BigIntMul(r, r, b) != 0)
            return -1;
        if (exponent > 1 && BOS_BigIntMul(b, b, b) != 0)
            return -1;
    }
    return BOS_BigIntSet(result, r);
}

int BOS_BigIntPowMod(BOS_BigInteger* result, const BOS_BigInteger* base,
                     const BOS_BigInteger* exponent, const BOS_BigInteger* modulus) {
    if (!result || !base || !exponent || !modulus
        || exponent->negative || BOS_BigIntSign(modulus) <= 0)
        return -1;
    BOS_AUTO_BIGINT r = BOS_BigIntFromInt(1);
    BOS_AUTO_BIGINT b = BOS_BigIntCreate();
    if (!r || !b || BOS_BigIntDivMod(NULL, b, base, modulus) != 0)
        return -1;
    if (b->negative && BOS_BigIntAdd(b, b, modulus) != 0)
        return -1;                              // base mod m, in [0, m)
    // Left to right over the bits of the exponent: square, and multiply
    // where the bit is 1, reducing after every step to keep the numbers small.
    for (size_t bit = BOS_BigIntBitLength(exponent); bit-- > 0; ) {
        if (BOS_BigIntMul(r, r, r) != 0 || BOS_BigIntDivMod(NULL, r, r, modulus) != 0)
            return -1;
        if ((exponent->limbs[bit / 32] >> (bit % 32)) & 1) {
            if (BOS_BigIntMul(r, r, b) != 0 || BOS_BigIntDivMod(NULL, r, r, modulus) != 0)
                return -1;
        }
    }
    // 1 mod 1 is 0: the loop doesn't run for exponent 0.
    if (BOS_BigIntDivMod(NULL, r, r, modulus) != 0)
        return -1;
    return BOS_BigIntSet(result, r);
}

int BOS_BigIntGcd(BOS_BigInteger* result, const BOS_BigInteger* a, const BOS_BigInteger* b) {
    if (!result || !a || !b)
        return -1;
    // Euclid: gcd(x, y) = gcd(y, x mod y), until y is 0.
    BOS_AUTO_BIGINT x = BOS_BigIntCreate();
    BOS_AUTO_BIGINT y = BOS_BigIntCreate();
    BOS_AUTO_BIGINT t = BOS_BigIntCreate();
    if (!x || !y || !t || BOS_BigIntAbs(x, a) != 0 || BOS_BigIntAbs(y, b) != 0)
        return -1;
    while (y->length > 0) {
        if (BOS_BigIntDivMod(NULL, t, x, y) != 0)
            return -1;
        BOS_BigInteger swap = *x;               // x, y, t = y, t, x
        *x = *y;
        *y = *t;
        *t = swap;
    }
    return BOS_BigIntSet(result, x);
}
