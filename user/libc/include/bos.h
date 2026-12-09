/* Things only BinkOS has. */
#pragma once
#include <stdint.h>
#include <bos/date.h>
#include <bos/event.h>
#include <bos/file.h>
#include <bos/framebuffer.h>

#ifdef __cplusplus
extern "C" {
#endif

void     sleep_ms(uint64_t ms);
uint64_t uptime_ms(void);       /* since boot, in steps of 10 ms */
int      get_date(struct bos_date* out);    /* local date and time; see also time.h */

/* ---- files ------------------------------------------------------------------ */

/* Name, size, folder or not, and date of a file or folder ("/" is the root).
   Returns 0, or -1 with errno set (ENOENT). */
int file_info(const char* path, struct bos_file_info* out);

/* The index-th entry of a folder, from 0: returns 1, or 0 when there are no
   more, or -1 with errno set (ENOENT, ENOTDIR). Loop until it isn't 1.
   Folders other than the root start with "." and "..". opendir/readdir
   (dirent.h) do the same the usual way. */
int read_dir(const char* path, int index, struct bos_file_info* out);

/* Take over the screen and draw on it directly. The text console stays hidden
   until the program ends; printf still reaches the serial port.
   Screen and events belong to one process at a time, the first that asks for
   either, until it ends; others get EBUSY. Returns 0, or -1 with errno set. */
int map_framebuffer(struct bos_framebuffer* out);

/* Get the next keyboard or mouse event (see bos/event.h).
   timeout_ms: -1 = wait for one, 0 = don't wait, otherwise wait at most that long.
   Returns 1 if there is an event, 0 if not, -1 with errno set on an error.
   getchar() and friends take keys from the same stream, so use one or the other. */
int get_event(struct bos_event* out, int timeout_ms);

/* ---- processes ------------------------------------------------------------- */

/* Start a program, e.g. spawn("hello.elf", NULL). argv works as in main(), ends
   with NULL, and may be NULL for no arguments. Returns the process id, or -1. */
int spawn(const char* path, char* const argv[]);

/* Wait until a program you started ends; pid -1 = any of them. timeout_ms as in
   get_event. Returns its pid and stores its exit code (code may be NULL),
   0 if the time ran out, or -1 (ECHILD: there is nothing to wait for).
   Call this for every program you start, or its entry is kept. */
int wait_process(int pid, int* code, int timeout_ms);

int kill_process(int pid);      /* exit code 128 */
int get_pid(void);

/* ---- threads --------------------------------------------------------------- */

/* Run function(arg) in a new thread of this process. Returns its id, or -1.
   The program ends when main() returns, even if other threads are still running. */
int  thread_create(int (*function)(void*), void* arg);
int  thread_join(int id, int* result);      /* wait for it to end; result may be NULL */
__attribute__((noreturn)) void thread_exit(int result);
void thread_yield(void);

/* Only one thread at a time gets past mutex_lock. Waiting uses no CPU time.
   Start with `mutex_t m = MUTEX_INIT;`. Not recursive. */
typedef struct { int state; } mutex_t;
#define MUTEX_INIT { 0 }
void mutex_lock(mutex_t* m);
int  mutex_trylock(mutex_t* m);             /* 1 = got it, 0 = someone else has it */
void mutex_unlock(mutex_t* m);

/* What mutexes are made of, for building your own (semaphores, queues, ...).
   futex_wait sleeps only if *p still equals `expected`, until futex_wake(p).
   0 = woken; -1 = EAGAIN (different value) or ETIMEDOUT. Always re-check your
   condition afterwards. futex_wake wakes up to `count` threads and returns how many. */
int futex_wait(int* p, int expected, int timeout_ms);
int futex_wake(int* p, int count);

///////////////////////

#ifdef __cplusplus
}

#endif
