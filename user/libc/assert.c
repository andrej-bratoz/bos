#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void __bos_assert_failed(const char* condition, const char* file, int line, const char* function) {
    fflush(stdout);         /* so what came before appears first */
    fprintf(stderr, "%s:%d: %s: assertion failed: %s\n", file, line, function, condition);
    abort();
}
