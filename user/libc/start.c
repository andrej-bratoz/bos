#include <stdlib.h>
#include <unistd.h>
#include "internal.h"

extern int main(int argc, char** argv);

/* Constructors of global C++ objects */
extern void (*__init_array_start[])(void);
extern void (*__init_array_end[])(void);

static void run_main(void* argc, void* argv) {
    for (void (**f)(void) = __init_array_start; f != __init_array_end; f++)
        (*f)();
    exit(main((int)(long)argc, argv));
}

__attribute__((noreturn)) void __libc_start(int argc, char** argv) {
    __with_tls(run_main, (void*)(long)argc, argv);
}

/* Global destructors don't run: the kernel takes everything back anyway. */
void exit(int code) { __flush_files(); _exit(code); }
void abort(void)    { _exit(134); }
