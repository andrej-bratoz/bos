/* System call ABI, shared by the kernel and user programs. Plain C.
 *
 * int $0x80 with the number in rax and arguments in rdi, rsi, rdx.
 * The result comes back in rax; a negative value is -BOS_E... (bos/error.h).
 * All other registers are preserved. Never renumber: add at the end. */
#pragma once

#define BOS_SYSCALL_VECTOR 0x80

#define BOS_SYS_EXIT       0    /* (int code)                             never returns          */
#define BOS_SYS_READ       1    /* (int fd, void* buf, size_t n)          bytes read, 0 = end    */
#define BOS_SYS_WRITE      2    /* (int fd, const void* buf, size_t n)    bytes written          */
#define BOS_SYS_OPEN       3    /* (const char* path)                     fd, read-only          */
#define BOS_SYS_CLOSE      4    /* (int fd)                               0                      */
#define BOS_SYS_SBRK       5    /* (size_t grow)                          old end of the heap    */
#define BOS_SYS_SLEEP_MS   6    /* (uint64_t ms)                          0                      */
#define BOS_SYS_UPTIME_MS  7    /* ()                                     ms since boot          */
#define BOS_SYS_MAP_FRAMEBUFFER 8 /* (struct bos_framebuffer* out)       0; the console stops drawing until exit */
#define BOS_SYS_GET_EVENT  9    /* (struct bos_event* out, int timeout_ms) 1 = event, 0 = timed out; -1 waits forever */

#define BOS_STDIN   0
#define BOS_STDOUT  1
#define BOS_STDERR  2
