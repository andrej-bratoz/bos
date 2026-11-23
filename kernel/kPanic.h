#pragma once
#define KENREL_MODER_DEBUG

__attribute__((noreturn, format(printf, 1, 2)))
void kPanic(const char* fmt, ...);

#define KERNEL_PANIC(...) kPanic("* " __FILE__ ":" _STR(__LINE__) ": " __VA_ARGS__ " *\n")
#define _STR(x) _STR2(x)
#define _STR2(x) #x

#ifdef KENREL_MODER_DEBUG
#   define KERNEL_PANIC_ON(cond, ...) if((cond)) {kPanic("* KERNEL PANIC! *\n" __FILE__ ":" _STR(__LINE__) ": [" _STR(cond) "]: " __VA_ARGS__ "\n");}
#else
#   define KERNEL_PANIC_ON(cond, ...) if((cond)) {kPanic("* KERNEL PANIC! *\n\t" __VA_ARGS__ " \n");}
#endif