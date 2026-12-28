// A small unit test framework for code from the kernel and common/, compiled
// for Linux and run by `make test`. See docs/TESTING.md.
//
//     #include "test.h"
//
//     TEST(adds_up) {
//         CHECK_EQ(add(2, 2), 4);
//         REQUIRE(ptr != nullptr);     // stops this test if it fails
//         CHECK(ptr->ready);
//     }
#pragma once
#include <cstdio>
#include <cstring>
#include <cstddef>
#include <string>
#include <type_traits>

namespace test {
    using Function = void (*)();

    // TEST() adds itself to the list the runner goes through.
    struct Registrar {
        Registrar(const char* name, Function function);
    };

    // Records a failed check, with its place and what was expected.
    void fail(const char* file, int line, const std::string& message);

    // What CHECK_EQ keeps of each side. Strings are copied right away: the
    // pointer can point into a temporary, like info("/a").name, which is gone
    // by the time they are compared.
    struct Text {
        bool        null = false;
        std::string value;
        bool operator==(const Text&) const = default;
    };
    inline Text capture(const char* s) { return s ? Text{ false, s } : Text{ true, {} }; }
    inline Text capture(const std::string& s) { return Text{ false, s }; }
    template <typename T>
    T capture(const T& value) { return value; }

    // How CHECK_EQ prints the two sides when they differ.
    inline std::string text(const Text& t) { return t.null ? "null" : "\"" + t.value + "\""; }
    inline std::string text(bool b) { return b ? "true" : "false"; }
    inline std::string text(std::nullptr_t) { return "null"; }
    template <typename T>
    std::string text(const T& value) {
        if constexpr (std::is_enum_v<T>)
            return std::to_string((long long)value);
        else if constexpr (std::is_integral_v<T> || std::is_floating_point_v<T>)
            return std::to_string(value);
        else if constexpr (std::is_pointer_v<T>) {
            char buffer[32];
            snprintf(buffer, sizeof(buffer), "%p", (const void*)value);
            return buffer;
        } else
            return "(value)";
    }

    struct Stop {};     // thrown by REQUIRE to leave the test
    struct Skip { std::string reason; };
}

// Leaves the test without failing it, e.g. if a tool it needs isn't installed.
#define SKIP(reason) throw test::Skip{ reason }

#define TEST_CONCAT2(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT2(a, b)

#define TEST(name)                                                              \
    static void test_##name();                                                  \
    static test::Registrar TEST_CONCAT(test_registrar_, name)(#name, test_##name); \
    static void test_##name()

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition))                                                       \
            test::fail(__FILE__, __LINE__, "CHECK(" #condition ")");            \
    } while (0)

#define CHECK_EQ(actual, expected)                                              \
    do {                                                                        \
        const auto test_a_ = test::capture(actual);                             \
        const auto test_b_ = test::capture(expected);                           \
        if (!(test_a_ == test_b_))                                              \
            test::fail(__FILE__, __LINE__, "CHECK_EQ(" #actual ", " #expected "): " + \
                       test::text(test_a_) + " != " + test::text(test_b_));     \
    } while (0)

#define REQUIRE(condition)                                                      \
    do {                                                                        \
        if (!(condition)) {                                                     \
            test::fail(__FILE__, __LINE__, "REQUIRE(" #condition ")");          \
            throw test::Stop{};                                                 \
        }                                                                       \
    } while (0)
