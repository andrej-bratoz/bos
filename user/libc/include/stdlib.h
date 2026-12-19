#pragma once
#include <stddef.h>

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX     0x7FFFFFFF

#ifdef __cplusplus
extern "C" {
#endif

__attribute__((noreturn)) void exit(int code);
__attribute__((noreturn)) void abort(void);

void* malloc(size_t size);
void* calloc(size_t count, size_t size);
void* realloc(void* p, size_t size);
void  free(void* p);

int   atoi(const char* s);
long  strtol(const char* s, char** end, int base);
int   abs(int v);

int   rand(void);
void  srand(unsigned seed);

#ifdef __cplusplus
}
#endif
