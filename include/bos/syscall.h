/* System call ABI, shared by the kernel and user programs. Plain C.
 *
 * int $0x80 with the number in rax and up to six arguments in rdi, rsi, rdx,
 * r10, r8, r9 (r10 instead of rcx, which the faster `syscall` instruction
 * would overwrite). The result comes back in rax; a negative value is
 * -BOS_E... (bos/error.h).
 * All other registers are preserved. Never renumber: add at the end. */
#pragma once

#define BOS_SYSCALL_VECTOR 0x80

#define BOS_SYS_EXIT       0    /* (int code)                             never returns          */
#define BOS_SYS_READ       1    /* (int fd, void* buf, size_t n)          bytes read, 0 = end    */
#define BOS_SYS_WRITE      2    /* (int fd, const void* buf, size_t n)    bytes written          */
#define BOS_SYS_OPEN       3    /* (const char* path, int flags)          fd; BOS_O_...          */
#define BOS_SYS_CLOSE      4    /* (int fd)                               0, once it is on the disk */
#define BOS_SYS_SBRK       5    /* (size_t grow)                          old end of the heap    */
#define BOS_SYS_SLEEP_MS   6    /* (uint64_t ms)                          0                      */
#define BOS_SYS_UPTIME_MS  7    /* ()                                     ms since boot          */
#define BOS_SYS_MAP_FRAMEBUFFER 8 /* (struct bos_framebuffer* out)       0; the console stops drawing until exit */
#define BOS_SYS_GET_EVENT  9    /* (struct bos_event* out, int timeout_ms) 1 = event, 0 = timed out; -1 waits forever */
#define BOS_SYS_SPAWN          10 /* (const char* path, char* const argv[]) pid; argv ends with NULL */
#define BOS_SYS_WAIT           11 /* (int pid, int* code, int timeout_ms) pid, 0 = timed out; pid -1 = any child */
#define BOS_SYS_KILL           12 /* (int pid)                            0                      */
#define BOS_SYS_GET_PID        13 /* ()                                   pid                    */
#define BOS_SYS_THREAD_CREATE  14 /* (void (*entry)(a, b), a, b)          thread id; entry must not return */
#define BOS_SYS_THREAD_EXIT    15 /* (int result)                         never returns          */
#define BOS_SYS_THREAD_JOIN    16 /* (int id, int* result)                0                      */
#define BOS_SYS_YIELD          17 /* ()                                   0                      */
#define BOS_SYS_SET_TLS        18 /* (void* base)                         0; base of the FS segment */
#define BOS_SYS_FUTEX_WAIT     19 /* (int* p, int expected, int timeout_ms) 0 = woken; sleeps only if *p == expected */
#define BOS_SYS_FUTEX_WAKE     20 /* (int* p, int count)                  threads woken          */
#define BOS_SYS_REMOVE         21 /* (const char* path)                   0; a file or an empty directory */
#define BOS_SYS_MKDIR          22 /* (const char* path)                   0                      */
#define BOS_SYS_GET_DATE       23 /* (struct bos_date* out)               0; BOS_EIO = no clock     */
#define BOS_SYS_FILE_INFO      24 /* (const char* path, struct bos_file_info* out) 0              */
#define BOS_SYS_READ_DIR       25 /* (const char* path, uint64_t index, struct bos_file_info* out) 1 = entry, 0 = no more */
#define BOS_SYS_RENAME         26 /* (const char* from, const char* to)  0; a file replaces a file; neither may be open */

/* For BOS_SYS_OPEN: one of the first three, plus any of the others. A file that is
 * open for writing can't be opened again, by anyone, until it is closed: BOS_EBUSY. */
#define BOS_O_RDONLY   0x000
#define BOS_O_WRONLY   0x001
#define BOS_O_RDWR     0x002
#define BOS_O_CREAT    0x040    /* create it if it doesn't exist */
#define BOS_O_EXCL     0x080    /* with CREAT: fail if it does exist */
#define BOS_O_TRUNC    0x200    /* throw away the old contents */
#define BOS_O_APPEND   0x400    /* always write at the end */

#define BOS_STDIN   0
#define BOS_STDOUT  1
#define BOS_STDERR  2
