/* Shared between the files of libc, not for programs. */
#pragma once

/* Gives the calling thread its _Thread_local variables, then calls next(a, b),
   which must not return. */
__attribute__((noreturn)) void __with_tls(void (*next)(void*, void*), void* a, void* b);

int  __thread_create(void (*entry)(void*, void*), void* a, void* b);
void __set_tls(void* base);

void __flush_files(void);     /* at exit: write out what is still buffered */
