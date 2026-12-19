#pragma once
#include <stddef.h>

// The compiler may emit calls to these on its own (struct copies, zeroing),
// so they must exist with C linkage even in a freestanding kernel.
extern "C" {
    void*  memcpy(void* dst, const void* src, size_t n);
    void*  memmove(void* dst, const void* src, size_t n);
    void*  memset(void* dst, int value, size_t n);
    int    memcmp(const void* a, const void* b, size_t n);
    size_t strlen(const char* s);
}


namespace kstd {
    struct string {
        string() : m_size(0), m_memory(nullptr) {}
        string(const char* ch);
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
        //
        string operator+(const string& s);
        void operator+=(const string& s);
        char operator[](uint32_t value);

        private:
        int m_size = 0;
        char* m_memory = nullptr;
    };
};