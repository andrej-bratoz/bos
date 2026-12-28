#include <bos.h>
#include <bos/syscall.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

__thread int errno;

/* Up to six arguments, in the registers bos/syscall.h names. */
static long syscall6(long number, long a, long b, long c, long d, long e, long f) {
    register long r10 __asm__("r10") = d;
    register long r8  __asm__("r8")  = e;
    register long r9  __asm__("r9")  = f;
    long result;
    __asm__ volatile ("int %1"
                      : "=a"(result)
                      : "i"(BOS_SYSCALL_VECTOR), "a"(number), "D"(a), "S"(b), "d"(c),
                        "r"(r10), "r"(r8), "r"(r9)
                      : "memory");
    return result;
}

static long syscall3(long number, long a, long b, long c) { return syscall6(number, a, b, c, 0, 0, 0); }

/* Turns the kernel's -BOS_E... into the C convention. */
static long check(long result) {
    if (result < 0) {
        errno = (int)-result;
        return -1;
    }
    return result;
}

ssize_t read(int fd, void* buffer, size_t size)        { return check(syscall3(BOS_SYS_READ, fd, (long)buffer, (long)size)); }
ssize_t write(int fd, const void* buffer, size_t size) { return check(syscall3(BOS_SYS_WRITE, fd, (long)buffer, (long)size)); }
int open(const char* path, int flags)                  { return (int)check(syscall3(BOS_SYS_OPEN, (long)path, flags, 0)); }
int close(int fd)                                      { return (int)check(syscall3(BOS_SYS_CLOSE, fd, 0, 0)); }
int remove(const char* path)                           { return (int)check(syscall3(BOS_SYS_REMOVE, (long)path, 0, 0)); }
int unlink(const char* path)                           { return remove(path); }
int rename(const char* from, const char* to)          { return (int)check(syscall3(BOS_SYS_RENAME, (long)from, (long)to, 0)); }
int mkdir(const char* path, mode_t mode)               { (void)mode; return (int)check(syscall3(BOS_SYS_MKDIR, (long)path, 0, 0)); }
int file_info(const char* path, struct bos_file_info* out) { return (int)check(syscall3(BOS_SYS_FILE_INFO, (long)path, (long)out, 0)); }
int read_dir(const char* path, int index, struct bos_file_info* out) {
    if (index < 0) {
        errno = EINVAL;
        return -1;
    }
    return (int)check(syscall3(BOS_SYS_READ_DIR, (long)path, index, (long)out));
}

void* sbrk(intptr_t grow) {
    if (grow < 0) {
        errno = EINVAL;
        return (void*)-1;
    }
    return (void*)check(syscall3(BOS_SYS_SBRK, grow, 0, 0));
}

void _exit(int code) {
    syscall3(BOS_SYS_EXIT, code, 0, 0);
    __builtin_unreachable();
}

void     sleep_ms(uint64_t ms) { syscall3(BOS_SYS_SLEEP_MS, (long)ms, 0, 0); }
uint64_t uptime_ms(void)       { return (uint64_t)syscall3(BOS_SYS_UPTIME_MS, 0, 0, 0); }
int      get_date(struct bos_date* out) { return (int)check(syscall3(BOS_SYS_GET_DATE, (long)out, 0, 0)); }

int map_framebuffer(struct bos_framebuffer* out) { return (int)check(syscall3(BOS_SYS_MAP_FRAMEBUFFER, (long)out, 0, 0)); }
int get_event(struct bos_event* out, int timeout_ms)      { return (int)check(syscall3(BOS_SYS_GET_EVENT, (long)out, timeout_ms, 0)); }

int spawn(const char* path, char* const argv[])           { return (int)check(syscall3(BOS_SYS_SPAWN, (long)path, (long)argv, 0)); }
int wait_process(int pid, int* code, int timeout_ms)      { return (int)check(syscall3(BOS_SYS_WAIT, pid, (long)code, timeout_ms)); }
int kill_process(int pid)                                 { return (int)check(syscall3(BOS_SYS_KILL, pid, 0, 0)); }
int get_pid(void)                                         { return (int)syscall3(BOS_SYS_GET_PID, 0, 0, 0); }

int  thread_join(int id, int* result)                     { return (int)check(syscall3(BOS_SYS_THREAD_JOIN, id, (long)result, 0)); }
void thread_yield(void)                                   { syscall3(BOS_SYS_YIELD, 0, 0, 0); }
int  futex_wait(int* p, int expected, int timeout_ms)     { return (int)check(syscall3(BOS_SYS_FUTEX_WAIT, (long)p, expected, timeout_ms)); }
int  futex_wake(int* p, int count)                        { return (int)check(syscall3(BOS_SYS_FUTEX_WAKE, (long)p, count, 0)); }

void thread_exit(int result) {
    syscall3(BOS_SYS_THREAD_EXIT, result, 0, 0);
    __builtin_unreachable();
}

/* For thread.c */
int __thread_create(void (*entry)(void*, void*), void* a, void* b) {
    return (int)check(syscall3(BOS_SYS_THREAD_CREATE, (long)entry, (long)a, (long)b));
}
void __set_tls(void* base) { syscall3(BOS_SYS_SET_TLS, (long)base, 0, 0); }
