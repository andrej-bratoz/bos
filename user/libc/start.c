#include <stdlib.h>
#include <unistd.h>

extern int main(int argc, char** argv);

/* Constructors of global C++ objects */
extern void (*__init_array_start[])(void);
extern void (*__init_array_end[])(void);

__attribute__((noreturn)) void __libc_start(int argc, char** argv) {
    for (void (**f)(void) = __init_array_start; f != __init_array_end; f++)
        (*f)();
    exit(main(argc, argv));
}

/* Global destructors don't run: the kernel takes everything back anyway. */
void exit(int code) { _exit(code); }
void abort(void)    { _exit(134); }
