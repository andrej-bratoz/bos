/* assert(condition): if it is false, print where to stderr and end the program
   with abort() (exit code 134). With NDEBUG defined before the #include, it
   does nothing and the condition is not evaluated, as in standard C. */
#ifdef __cplusplus
extern "C" {
#endif

__attribute__((noreturn)) void __bos_assert_failed(const char* condition, const char* file,
                                                   int line, const char* function);

#ifdef __cplusplus
}
#endif

/* No #pragma once: like the standard header, it may be included again after
   NDEBUG changes. */
#undef assert
#ifdef NDEBUG
#define assert(condition) ((void)0)
#else
#define assert(condition) \
    ((condition) ? (void)0 : __bos_assert_failed(#condition, __FILE__, __LINE__, __func__))
#endif

#if !defined(__cplusplus) && !defined(static_assert)
#define static_assert _Static_assert
#endif
