#pragma once
#define KERNEL_MODE_DEBUG

namespace kernel {
    // Prints to serial and, once it exists, to the screen. For panics only.
    struct PanicPrinter {
        __attribute__((format(printf, 2, 3)))
        void print(const char* fmt, ...);
    };

    __attribute__((noreturn, format(printf, 1, 2)))
    void kPanic(const char* fmt, ...);
}

// KERNEL_PANIC("message %d", args...)
#define KERNEL_PANIC(msg, ...) \
    kernel::kPanic("* KERNEL PANIC! *\n%s:%d: " msg "\n", __FILE__, __LINE__ __VA_OPT__(,) __VA_ARGS__)

// KERNEL_PANIC_ON(condition, "message %d", args...)
#ifdef KERNEL_MODE_DEBUG
#   define KERNEL_PANIC_ON(cond, msg, ...) \
        do { if (cond) kernel::kPanic("* KERNEL PANIC! *\n%s:%d: [%s]: " msg "\n", \
                                      __FILE__, __LINE__, #cond __VA_OPT__(,) __VA_ARGS__); } while (0)
#else
#   define KERNEL_PANIC_ON(cond, msg, ...) \
        do { if (cond) kernel::kPanic("* KERNEL PANIC! *\n\t" msg "\n" __VA_OPT__(,) __VA_ARGS__); } while (0)
#endif
