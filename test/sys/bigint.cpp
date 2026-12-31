// Tests of BOS_BigInteger in user/libex/sys. The expected big numbers were
// computed with Python's integers; random ones are checked against the
// compiler's __int128, and big divisions by q * b + r == a.
#include "test.h"
#include <random>
#include <string>
#include <sys/bigint.h>
#include <sys/utf8-string.h>

namespace {
    // A number that frees itself, made from text.
    struct Big {
        BOS_BigInteger* n;
        explicit Big(const char* text, int base = 10) : n(BOS_BigIntFromString(text, base)) {}
        explicit Big(BOS_BigInteger* n) : n(n) {}
        Big() : n(BOS_BigIntCreate()) {}
        ~Big() { BOS_BigIntFree(&n); }
        operator BOS_BigInteger*() const { return n; }
        std::string str(int base = 10) const {
            BOS_StringUTF8* s = BOS_BigIntToString(n, base);
            std::string r = BOS_StringRaw(s);
            BOS_StringFree(&s);
            return r;
        }
    };

    std::string to_string(__int128 v) {
        if (v == 0)
            return "0";
        bool negative = v < 0;
        unsigned __int128 m = negative ? -(unsigned __int128)v : (unsigned __int128)v;
        std::string s;
        for (; m; m /= 10)
            s.insert(s.begin(), char('0' + int(m % 10)));
        return negative ? "-" + s : s;
    }

    // C's / and % on __int128, which round toward zero like BOS_BigInt.
    std::mt19937_64 g_random(2026);
}

TEST(BOS_BigInt__from_and_to_text) {
    CHECK_EQ(Big("0").str(), "0");
    CHECK_EQ(Big("-0").str(), "0");
    CHECK_EQ(Big("+42").str(), "42");
    CHECK_EQ(Big("-123456789012345678901234567890").str(), "-123456789012345678901234567890");
    CHECK_EQ(Big("ff", 16).str(), "255");
    CHECK_EQ(Big("0xDEADbeefCAFEBABE1234", 0).str(16), "deadbeefcafebabe1234");
    CHECK_EQ(Big("0b1011", 0).str(), "11");
    CHECK_EQ(Big("-0x10", 0).str(), "-16");
    CHECK_EQ(Big("zz", 36).str(), "1295");
    CHECK_EQ(Big("255").str(2), "11111111");
    CHECK_EQ(Big("1000000000").str(), "1000000000");     // a whole chunk of zeros
    CHECK_EQ(Big("10000000000000000000000000000").str(), "10000000000000000000000000000");
}

TEST(BOS_BigInt__bad_text_gives_null) {
    const char* bad[] = { "", "-", "+", "0x", "12a", "1 2", " 1", "1.5" };
    for (const char* t : bad)
        CHECK(BOS_BigIntFromString(t, 10) == nullptr);
    CHECK(BOS_BigIntFromString("2", 2) == nullptr);
    CHECK(BOS_BigIntFromString("1", 1) == nullptr);
    CHECK(BOS_BigIntFromString("1", 37) == nullptr);
    CHECK(BOS_BigIntFromString(nullptr, 10) == nullptr);
}

TEST(BOS_BigInt__machine_integers_in_and_out) {
    Big a(BOS_BigIntFromInt(INT64_MIN));
    CHECK_EQ(a.str(), "-9223372036854775808");
    BOS_i64 i = 0;
    CHECK_EQ(BOS_BigIntToInt64(a, &i), 0);
    CHECK(i == INT64_MIN);
    Big b(BOS_BigIntFromUInt(UINT64_MAX));
    CHECK_EQ(b.str(), "18446744073709551615");
    BOS_u64 u = 0;
    CHECK_EQ(BOS_BigIntToUInt64(b, &u), 0);
    CHECK(u == UINT64_MAX);
    CHECK_EQ(BOS_BigIntToInt64(b, &i), -1);             // too big
    CHECK_EQ(BOS_BigIntToUInt64(a, &u), -1);            // negative
    Big c("9223372036854775808");                       // INT64_MAX + 1
    CHECK_EQ(BOS_BigIntToInt64(c, &i), -1);
    Big d("18446744073709551616");                      // UINT64_MAX + 1
    CHECK_EQ(BOS_BigIntToUInt64(d, &u), -1);
}

TEST(BOS_BigInt__bytes_are_big_endian) {
    const BOS_u8 in[] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08 };
    Big a(BOS_BigIntFromBytes(in, sizeof in));
    CHECK_EQ(a.str(16), "102030405060708");
    BOS_u8 out[12];
    memset(out, 0xEE, sizeof out);
    CHECK_EQ(BOS_BigIntToBytes(a, out, sizeof out), (size_t)8);
    const BOS_u8 expected[] = { 0, 0, 0, 0, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08 };
    CHECK(memcmp(out, expected, sizeof out) == 0);
    CHECK_EQ(BOS_BigIntToBytes(a, out, 4), (size_t)8);   // too small: only the size
    Big zero;
    CHECK_EQ(BOS_BigIntToBytes(zero, out, sizeof out), (size_t)0);
}

TEST(BOS_BigInt__arithmetic_on_big_numbers) {
    Big a("123456789012345678901234567890123456789");
    Big b("987654321098765432109876543210");
    Big r;
    BOS_BigIntMul(r, a, b);
    CHECK_EQ(r.str(), "121932631137021795226185032733744855963362292333223746380111126352690");
    BOS_BigIntAdd(r, a, b);
    CHECK_EQ(r.str(), "123456789999999999999999999999999999999");
    BOS_BigIntSub(r, b, a);
    CHECK_EQ(r.str(), "-123456788024691357802469135780246913579");
}

TEST(BOS_BigInt__division_rounds_toward_zero) {
    Big x("-98765432109876543210987654321098765432109876543210");
    Big y("12345678901234567891");
    Big q, r;
    CHECK_EQ(BOS_BigIntDivMod(q, r, x, y), 0);
    CHECK_EQ(q.str(), "-8000000072900000662822006025841");
    CHECK_EQ(r.str(), "-1910889498061671879");
    Big seven("-7"), two("2");
    BOS_BigIntDivMod(q, r, seven, two);
    CHECK_EQ(q.str(), "-3");
    CHECK_EQ(r.str(), "-1");
    Big zero;
    CHECK_EQ(BOS_BigIntDivMod(q, r, x, zero), -1);
    CHECK_EQ(q.str(), "-3");                            // unchanged
}

TEST(BOS_BigInt__division_that_needs_the_add_back_step) {
    // Knuth's estimate of a quotient limb is one too big here, which happens
    // about once in 2^32 random divisions.
    const BOS_u8 u[] = { 0x7f, 0xff, 0xff, 0xff, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    const BOS_u8 v[] = { 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
    Big a(BOS_BigIntFromBytes(u, sizeof u)), b(BOS_BigIntFromBytes(v, sizeof v));
    CHECK_EQ(a.str(), "170141183420855150474555134919112130560");
    Big q, r;
    BOS_BigIntDivMod(q, r, a, b);
    CHECK_EQ(q.str(), "4294967294");
    CHECK_EQ(r.str(), "39614081257132168792477007874");
}

TEST(BOS_BigInt__results_may_be_operands) {
    Big a("1000000000000000000000"), b("3");
    BOS_BigIntMul(a, a, a);
    CHECK_EQ(a.str(), "1000000000000000000000000000000000000000000");
    BOS_BigIntDivMod(a, b, a, b);                       // a = a / 3, b = a % 3
    CHECK_EQ(a.str(), "333333333333333333333333333333333333333333");
    CHECK_EQ(b.str(), "1");
    BOS_BigIntSub(a, a, a);
    CHECK(BOS_BigIntIsZero(a));
    CHECK_EQ(BOS_BigIntSign(a), 0);
}

TEST(BOS_BigInt__random_numbers_agree_with_int128) {
    for (int i = 0; i < 2000; i++) {
        BOS_i64 x = (BOS_i64)g_random(), y = (BOS_i64)g_random() >> (g_random() % 63);
        if (y == 0)
            y = 1;
        Big a(BOS_BigIntFromInt(x)), b(BOS_BigIntFromInt(y)), r, q;
        __int128 X = x, Y = y;
        BOS_BigIntAdd(r, a, b);
        CHECK_EQ(r.str(), to_string(X + Y));
        BOS_BigIntSub(r, a, b);
        CHECK_EQ(r.str(), to_string(X - Y));
        BOS_BigIntMul(r, a, b);
        CHECK_EQ(r.str(), to_string(X * Y));
        BOS_BigIntDivMod(q, r, a, b);
        CHECK_EQ(q.str(), to_string(X / Y));
        CHECK_EQ(r.str(), to_string(X % Y));
        CHECK_EQ(BOS_BigIntCompare(a, b), x < y ? -1 : x > y ? 1 : 0);
        CHECK_EQ(BOS_BigIntCompareInt(a, y), x < y ? -1 : x > y ? 1 : 0);
    }
}

TEST(BOS_BigInt__big_random_divisions_add_up) {
    for (int i = 0; i < 500; i++) {
        BOS_u8 ab[64], bb[40];
        size_t an = 1 + g_random() % sizeof ab, bn = 1 + g_random() % sizeof bb;
        for (auto& c : ab) c = (BOS_u8)g_random();
        for (auto& c : bb) c = (BOS_u8)g_random();
        if (i % 3 == 0)
            memset(bb + 1, 0xFF, bn - 1);               // dividends near a limb's top are the hard case
        Big a(BOS_BigIntFromBytes(ab, an)), b(BOS_BigIntFromBytes(bb, bn)), q, r, check;
        if (BOS_BigIntIsZero(b))
            continue;
        if (i % 2)
            BOS_BigIntNeg(a, a);
        REQUIRE(BOS_BigIntDivMod(q, r, a, b) == 0);
        BOS_BigIntMul(check, q, b);
        BOS_BigIntAdd(check, check, r);
        CHECK_EQ(BOS_BigIntCompare(check, a), 0);       // q * b + r == a
        Big ra, rb;
        BOS_BigIntAbs(ra, r);
        BOS_BigIntAbs(rb, b);
        CHECK(BOS_BigIntCompare(ra, rb) < 0);           // |r| < |b|
        CHECK(BOS_BigIntIsZero(r) || BOS_BigIntIsNegative(r) == BOS_BigIntIsNegative(a));
    }
}

TEST(BOS_BigInt__shifts) {
    Big a("1");
    Big r;
    BOS_BigIntShiftLeft(r, a, 256);
    CHECK_EQ(r.str(), "115792089237316195423570985008687907853269984665640564039457584007913129639936");
    CHECK_EQ(BOS_BigIntBitLength(r), (size_t)257);
    Big two128("340282366920938463463374607431768211456");
    BOS_BigIntShiftRight(r, two128, 70);
    CHECK_EQ(r.str(), "288230376151711744");
    BOS_BigIntShiftRight(r, two128, 200);
    CHECK(BOS_BigIntIsZero(r));
    Big m5("-5");
    BOS_BigIntShiftRight(r, m5, 1);
    CHECK_EQ(r.str(), "-2");
    BOS_BigIntShiftLeft(r, m5, 33);
    CHECK_EQ(r.str(), "-42949672960");
}

TEST(BOS_BigInt__factorial_and_power) {
    Big f(BOS_BigIntFromInt(1)), i;
    for (int n = 2; n <= 100; n++) {
        BOS_BigIntSetInt(i, n);
        BOS_BigIntMul(f, f, i);
    }
    CHECK_EQ(f.str(), "93326215443944152681699238856266700490715968264381621468592963895217599993229915608941463976156518286253697920827223758251185210916864000000000000000000000000");
    Big seven("7"), r;
    BOS_BigIntPow(r, seven, 77);
    CHECK_EQ(r.str(), "118181386580595879976868414312001964434038548836769923458287039207");
    BOS_BigIntPow(r, seven, 0);
    CHECK_EQ(r.str(), "1");
}

TEST(BOS_BigInt__power_modulo) {
    Big m(BOS_BigIntFromInt(1)), r;
    BOS_BigIntShiftLeft(m, m, 127);
    Big one("1");
    BOS_BigIntSub(m, m, one);                           // 2^127 - 1, a prime
    Big e(BOS_BigIntFromInt(1)), small("12345"), three("3");
    BOS_BigIntShiftLeft(e, e, 100);
    BOS_BigIntAdd(e, e, small);
    CHECK_EQ(BOS_BigIntPowMod(r, three, e, m), 0);
    CHECK_EQ(r.str(), "34243782685938118225183972751151946055");
    // Fermat: a^(p-1) mod p is 1 for a prime p.
    Big p1;
    BOS_BigIntSub(p1, m, one);
    BOS_BigIntPowMod(r, three, p1, m);
    CHECK_EQ(r.str(), "1");
    Big minus2("-2"), seven("7"), five("5"), zero;
    BOS_BigIntPowMod(r, minus2, five, seven);           // -32 mod 7, in [0, 7)
    CHECK_EQ(r.str(), "3");
    BOS_BigIntPowMod(r, seven, zero, one);              // anything mod 1 is 0
    CHECK_EQ(r.str(), "0");
    CHECK_EQ(BOS_BigIntPowMod(r, seven, minus2, five), -1);
    CHECK_EQ(BOS_BigIntPowMod(r, seven, five, zero), -1);
}

TEST(BOS_BigInt__greatest_common_divisor) {
    Big a, b, r, t;
    // 2^64 * 3^20 * 5^7 and 2^40 * 3^30 * 7^5: the gcd is 2^40 * 3^20.
    Big two("2"), three("3"), five("5"), seven("7");
    BOS_BigIntPow(a, two, 64); BOS_BigIntPow(t, three, 20); BOS_BigIntMul(a, a, t);
    BOS_BigIntPow(t, five, 7); BOS_BigIntMul(a, a, t);
    BOS_BigIntPow(b, two, 40); BOS_BigIntPow(t, three, 30); BOS_BigIntMul(b, b, t);
    BOS_BigIntPow(t, seven, 5); BOS_BigIntMul(b, b, t);
    BOS_BigIntNeg(b, b);
    CHECK_EQ(BOS_BigIntGcd(r, a, b), 0);
    CHECK_EQ(r.str(), "3833759992447475122176");
    Big zero;
    BOS_BigIntGcd(r, zero, zero);
    CHECK_EQ(r.str(), "0");
    BOS_BigIntGcd(r, zero, seven);
    CHECK_EQ(r.str(), "7");
}
