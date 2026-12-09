#include <bos.h>
#include <limits.h>
#include <string.h>
#include "internal.h"

/* ---- thread-local storage --------------------------------------------------- */

/* From user.ld: the initial values of all _Thread_local variables. */
extern const char __tls_start[], __tls_file_size[], __tls_size[];

/* Guarantees that the block is never empty and aligned to TLS_ALIGN. */
#define TLS_ALIGN 64
__attribute__((used, aligned(TLS_ALIGN))) static __thread int tls_anchor = 1;

/* The compiler reads variable v at %fs:(negative offset of v), so the block ends
   where FS points. At %fs:0 itself it expects FS's own address. The block lives
   on the thread's stack and disappears together with it. */
__attribute__((noreturn, noinline)) void __with_tls(void (*next)(void*, void*), void* a, void* b) {
    size_t file_size = (size_t)__tls_file_size;
    size_t size = ((size_t)__tls_size + TLS_ALIGN - 1) & ~(size_t)(TLS_ALIGN - 1);
    char* block = __builtin_alloca_with_align(size + sizeof(void*), TLS_ALIGN * 8);
    memcpy(block, __tls_start, file_size);
    memset(block + file_size, 0, size - file_size);
    void** self = (void**)(block + size);
    *self = self;
    __set_tls(self);
    next(a, b);
    __builtin_unreachable();
}

/* ---- threads ---------------------------------------------------------------- */

static void run_function(void* function, void* arg) {
    thread_exit(((int (*)(void*))function)(arg));
}

static void thread_start(void* function, void* arg) {
    __with_tls(run_function, function, arg);
}

int thread_create(int (*function)(void*), void* arg) {
    return __thread_create(thread_start, (void*)function, arg);
}

/* ---- mutex ------------------------------------------------------------------ */

/* 0 = free, 1 = locked, 2 = locked and someone may be waiting. Without
   contention neither function needs a system call. */

int mutex_trylock(mutex_t* m) {
    int expected = 0;
    return __atomic_compare_exchange_n(&m->state, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}

void mutex_lock(mutex_t* m) {
    if (mutex_trylock(m))
        return;
    /* Also take it as 2: there may be others waiting besides us. */
    while (__atomic_exchange_n(&m->state, 2, __ATOMIC_ACQUIRE) != 0)
        futex_wait(&m->state, 2, -1);
}

void mutex_unlock(mutex_t* m) {
    if (__atomic_exchange_n(&m->state, 0, __ATOMIC_RELEASE) == 2)
        futex_wake(&m->state, 1);
}
