#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void* memcpy(void* dst, const void* src, size_t n) {
    void* d = dst;
    __asm__ volatile ("rep movsb" : "+D"(d), "+S"(src), "+c"(n) : : "memory");
    return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
    if ((uintptr_t)dst - (uintptr_t)src >= n)       /* also true if dst is before src */
        return memcpy(dst, src, n);
    unsigned char* d = dst;
    const unsigned char* s = src;
    while (n--)
        d[n] = s[n];
    return dst;
}

void* memset(void* dst, int value, size_t n) {
    void* d = dst;
    __asm__ volatile ("rep stosb" : "+D"(d), "+c"(n) : "a"(value) : "memory");
    return dst;
}

int memcmp(const void* a, const void* b, size_t n) {
    const unsigned char *x = a, *y = b;
    for (; n; n--, x++, y++)
        if (*x != *y)
            return *x - *y;
    return 0;
}

size_t strlen(const char* s) {
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}

int strcmp(const char* a, const char* b) { return strncmp(a, b, SIZE_MAX); }

int strncmp(const char* a, const char* b, size_t n) {
    for (; n; n--, a++, b++) {
        if (*a != *b)
            return (unsigned char)*a - (unsigned char)*b;
        if (!*a)
            break;
    }
    return 0;
}

char* strcpy(char* dst, const char* src) {
    memcpy(dst, src, strlen(src) + 1);
    return dst;
}

char* strncpy(char* dst, const char* src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++)
        dst[i] = src[i];
    for (; i < n; i++)
        dst[i] = '\0';
    return dst;
}

char* strcat(char* dst, const char* src) {
    strcpy(dst + strlen(dst), src);
    return dst;
}

char* strchr(const char* s, int c) {
    for (;; s++) {
        if (*s == (char)c)
            return (char*)s;
        if (!*s)
            return NULL;
    }
}

char* strrchr(const char* s, int c) {
    const char* last = NULL;
    for (;; s++) {
        if (*s == (char)c)
            last = s;
        if (!*s)
            return (char*)last;
    }
}

char* strstr(const char* s, const char* what) {
    size_t n = strlen(what);
    for (;; s++) {
        if (strncmp(s, what, n) == 0)
            return (char*)s;
        if (!*s)
            return NULL;
    }
}

char* strdup(const char* s) {
    size_t n = strlen(s) + 1;
    char* copy = malloc(n);
    return copy ? memcpy(copy, s, n) : NULL;
}

char* strerror(int error) {
    switch (error) {
    case 0:       return "no error";
    case ENOENT:  return "no such file";
    case ESRCH:   return "no such process or thread";
    case EINTR:   return "interrupted";
    case EIO:     return "disk error";
    case ENOEXEC: return "not a program";
    case EBADF:   return "bad file descriptor";
    case ECHILD:  return "no such child process";
    case EAGAIN:  return "try again";
    case ENOMEM:  return "out of memory";
    case EACCES:  return "file is read-only";
    case EFAULT:  return "bad address";
    case EBUSY:   return "in use";
    case EEXIST:  return "already exists";
    case EISDIR:  return "is a directory";
    case EINVAL:  return "invalid argument";
    case EMFILE:  return "too many open files";
    case ENOSPC:  return "disk full";
    case ENOTEMPTY: return "directory is not empty";
    case ENOSYS:  return "no such system call";
    case ETIMEDOUT: return "timed out";
    default:      return "unknown error";
    }
}
