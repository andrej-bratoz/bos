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
