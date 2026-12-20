#pragma once
#include <stdint.h>

namespace kstd {
    struct string {
        string() : m_size(0), m_memory(nullptr) {}
        string(const char* ch);
        string(char ch);
        string(const string& othr);
        string(string&& othr);
        // By value: the argument is already a copy (or a moved temporary),
        // so one operator covers both and self-assignment is safe.
        string& operator=(string othr);
        ~string();
        char at(uint32_t index) const;
        void append(const string& other);
        const char* c_str() const;
        int length() const;
        bool equals(const kstd::string& other) const;
        //
        string operator+(const string& s);
        void operator+=(const string& s);
        char operator[](uint32_t value);
        bool operator==(const string& s);
        bool operator!=(const string& s);

        private:
        int m_size = 0;
        char* m_memory = nullptr;
    };
}
