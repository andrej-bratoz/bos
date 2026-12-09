#include <bos.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---- malloc: a free list sorted by address, on top of sbrk ---------------- */

typedef struct Block {
    size_t        size;     /* whole block including this header, multiple of 16 */
    struct Block* next;     /* only used while the block is free */
} Block;
_Static_assert(sizeof(Block) == 16, "payload must stay 16-byte aligned");

#define GROW_STEP (64 * 1024)

static Block*  free_list;
static mutex_t heap_lock = MUTEX_INIT;     /* protects the list */

static void insert_free(Block* b) {
    Block** link = &free_list;
    Block* previous = NULL;
    while (*link && *link < b) {
        previous = *link;
        link = &previous->next;
    }
    b->next = *link;
    *link = b;
    /* merge with the neighbours if they touch */
    if (b->next && (char*)b + b->size == (char*)b->next) {
        b->size += b->next->size;
        b->next = b->next->next;
    }
    if (previous && (char*)previous + previous->size == (char*)b) {
        previous->size += b->size;
        previous->next = b->next;
    }
}

static void* malloc_locked(size_t size) {
    if (size > PTRDIFF_MAX - GROW_STEP) {
        errno = ENOMEM;
        return NULL;
    }
    size_t needed = ((size ? size : 1) + sizeof(Block) + 15) & ~(size_t)15;
    for (;;) {
        for (Block** link = &free_list; *link; link = &(*link)->next) {
            Block* b = *link;
            if (b->size < needed)
                continue;
            if (b->size - needed >= 2 * sizeof(Block)) {
                Block* rest = (Block*)((char*)b + needed);
                rest->size = b->size - needed;
                rest->next = b->next;
                *link = rest;
                b->size = needed;
            } else {
                *link = b->next;
            }
            return b + 1;
        }
        size_t grow = (needed + GROW_STEP - 1) / GROW_STEP * GROW_STEP;
        /* sbrk() by the program itself may have left the end unaligned */
        size_t padding = -(uintptr_t)sbrk(0) & 15;
        char* fresh = sbrk((intptr_t)(grow + padding));
        if (fresh == (char*)-1)
            return NULL;
        Block* b = (Block*)(fresh + padding);
        b->size = grow;
        insert_free(b);
    }
}

void* malloc(size_t size) {
    mutex_lock(&heap_lock);
    void* p = malloc_locked(size);
    mutex_unlock(&heap_lock);
    return p;
}

void free(void* p) {
    if (!p)
        return;
    mutex_lock(&heap_lock);
    insert_free((Block*)p - 1);
    mutex_unlock(&heap_lock);
}

void* calloc(size_t count, size_t size) {
    size_t total;
    if (__builtin_mul_overflow(count, size, &total)) {
        errno = ENOMEM;
        return NULL;
    }
    void* p = malloc(total);
    return p ? memset(p, 0, total) : NULL;
}

void* realloc(void* p, size_t size) {
    if (!p)
        return malloc(size);
    size_t old = ((Block*)p - 1)->size - sizeof(Block);
    if (size <= old)
        return p;
    void* bigger = malloc(size);
    if (!bigger)
        return NULL;
    memcpy(bigger, p, old);
    free(p);
    return bigger;
}

/* ---- numbers -------------------------------------------------------------- */

long strtol(const char* s, char** end, int base) {
    const char* start = s;
    while (isspace((unsigned char)*s))
        s++;
    int negative = *s == '-';
    if (*s == '-' || *s == '+')
        s++;
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] | 0x20) == 'x' && isxdigit((unsigned char)s[2])) {
        base = 16;
        s += 2;
    } else if (base == 0) {
        base = *s == '0' ? 8 : 10;
    }
    /* Count downwards: LONG_MIN has no positive counterpart. */
    long value = 0;
    int any = 0, overflow = 0;
    for (;; s++) {
        int digit = isdigit((unsigned char)*s) ? *s - '0'
                  : isalpha((unsigned char)*s) ? tolower((unsigned char)*s) - 'a' + 10 : 99;
        if (digit >= base)
            break;
        any = 1;
        if (__builtin_mul_overflow(value, (long)base, &value) ||
            __builtin_sub_overflow(value, (long)digit, &value))
            overflow = 1;
    }
    if (end)
        *end = (char*)(any ? s : start);
    if (overflow || (!negative && value == LONG_MIN))
        return negative ? LONG_MIN : LONG_MAX;
    return negative ? value : -value;
}

int atoi(const char* s) { return (int)strtol(s, NULL, 10); }
int abs(int v)          { return v < 0 ? -v : v; }

/* One sequence per thread, so threads can't disturb each other's. */
static __thread uint64_t random_state = 1;

void srand(unsigned seed) { random_state = seed; }

int rand(void) {
    random_state = random_state * 6364136223846793005ull + 1442695040888963407ull;
    return (int)(random_state >> 33);
}
