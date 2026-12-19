#include <stdint.h>
#include "lib/kString.h"

// Implemented with rep-string instructions so GCC can't turn them back into
// calls to themselves.
extern "C" {
    void* memcpy(void* dst, const void* src, size_t n) {
        void* ret = dst;
        __asm__ volatile ("rep movsb" : "+D"(dst), "+S"(src), "+c"(n) : : "memory");
        return ret;
    }

    void* memmove(void* dst, const void* src, size_t n) {
        if (dst <= src || (const char*)dst >= (const char*)src + n)
            return memcpy(dst, src, n);
        // overlapping, copy backwards
        void* ret = dst;
        char* d = (char*)dst + n - 1;
        const char* s = (const char*)src + n - 1;
        __asm__ volatile ("std; rep movsb; cld" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
        return ret;
    }

    void* memset(void* dst, int value, size_t n) {
        void* ret = dst;
        __asm__ volatile ("rep stosb" : "+D"(dst), "+c"(n) : "a"(value) : "memory");
        return ret;
    }

    int memcmp(const void* a, const void* b, size_t n) {
        const unsigned char* x = (const unsigned char*)a;
        const unsigned char* y = (const unsigned char*)b;
        for (size_t i = 0; i < n; i++) {
            if (x[i] != y[i])
                return x[i] < y[i] ? -1 : 1;
        }
        return 0;
    }

    size_t strlen(const char* s) {
        size_t n = 0;
        while (s[n])
            n++;
        return n;
    }
}

namespace kstd {
    string::string(const char* ch) {
        m_size = strlen(ch);
        m_memory = new char[m_size + 1];
        memset(m_memory,0,m_size +1);
        memcpy(m_memory, ch, m_size);
    }
    string::string(const string& othr) {
        m_size = othr.m_size;
        m_memory = new char[othr.m_size + 1];
        memset(m_memory,0,m_size +1);
        memcpy(m_memory, othr.m_memory, m_size);
    }

    string::string(string&& othr) : m_size(othr.m_size), m_memory(othr.m_memory) {
        othr.m_size = 0;
        othr.m_memory = nullptr;
    }

    string& string::operator=(string othr) {
        // Swap buffers; othr's destructor frees our old one.
        int size = m_size;
        char* memory = m_memory;
        m_size = othr.m_size;
        m_memory = othr.m_memory;
        othr.m_size = size;
        othr.m_memory = memory;
        return *this;
    }

    string::~string() {
        if(m_memory) delete [] m_memory;
        m_size = 0;
    }

    string string::operator+(const string& s) {
        string orig(c_str());
        orig.append(s);
        return orig;
    }

    void string::operator+=(const string& s) {
        append(s);
    }

    int string::length() const { return m_size; }
    char string::at(uint32_t index) const {
        return m_memory[index]; 
    }

    void string::append(const string& other) {
        char* new_memory = new char[m_size + other.m_size + 1];
        memset(new_memory, 0, m_size + other.m_size + 1);
        memcpy(new_memory, m_memory, m_size);
        memcpy(new_memory + m_size, other.m_memory, other.m_size);
        delete [] m_memory;
        m_memory = new_memory;
        m_size = m_size + other.m_size;
    }

    char string::operator[](uint32_t value) {
        return m_memory[value];
    }

    const char* string::c_str() const { return m_memory ? m_memory : ""; }
};
