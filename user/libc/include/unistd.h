/* Thin wrappers around the system calls. On failure: -1, with errno set. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef long ssize_t;

ssize_t read(int fd, void* buffer, size_t size);
ssize_t write(int fd, const void* buffer, size_t size);
int     open(const char* path, int flags);      /* flags are ignored: read-only */
int     close(int fd);
void*   sbrk(intptr_t grow);                    /* can't shrink */
__attribute__((noreturn)) void _exit(int code);

#ifdef __cplusplus
}
#endif
