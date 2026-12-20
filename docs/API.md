# What programs can call (ring 3)

Everything here works from C and C++, except `gfx`, which is C++ only. For explanations
and examples see [PROGRAMS.md](PROGRAMS.md). The headers are in `user/libc/include/`,
`include/bos/` and `common/gfx/`.

**Errors:** unless noted otherwise, functions that return a number return `-1` on an error,
those that return a pointer return `NULL`, and `errno` says why. `perror("what")` prints it.

**Timeouts** (`timeout_ms`): `-1` = wait forever, `0` = don't wait, else milliseconds.
The clock runs in steps of 10 ms.

## BinkOS itself: `bos.h`

### Time

| Function | |
|---|---|
| `void sleep_ms(uint64_t ms)` | |
| `uint64_t uptime_ms(void)` | since boot |

### Screen, keyboard and mouse

These belong to one process at a time, the first that asks, until it ends. Others get `EBUSY`.

| Function | |
|---|---|
| `int map_framebuffer(struct bos_framebuffer* out)` | Draw on the screen directly. Hides the text console until the program ends. |
| `int get_event(struct bos_event* out, int timeout_ms)` | Next key or mouse event: `1` = got one, `0` = none. Types and keys: `bos/event.h`. |

### Processes

| Function | |
|---|---|
| `int spawn(const char* path, char* const argv[])` | Start a program. Returns its pid. `argv` ends with `NULL`, or is `NULL` for no arguments. |
| `int wait_process(int pid, int* code, int timeout_ms)` | Wait for a program you started; pid `-1` = any. Returns its pid, `0` = time ran out. `code` may be `NULL`. |
| `int kill_process(int pid)` | It ends with code 128. |
| `int get_pid(void)` | |

### Threads

| Function | |
|---|---|
| `int thread_create(int (*function)(void*), void* arg)` | Returns the thread's id. |
| `int thread_join(int id, int* result)` | Wait for it to end. `result` may be `NULL`. |
| `void thread_exit(int result)` | Doesn't return. |
| `void thread_yield(void)` | Let others run. |
| `mutex_t m = MUTEX_INIT;` | |
| `void mutex_lock(mutex_t* m)` | Not recursive. |
| `int mutex_trylock(mutex_t* m)` | `1` = got it, `0` = someone else has it |
| `void mutex_unlock(mutex_t* m)` | |
| `int futex_wait(int* p, int expected, int timeout_ms)` | Sleep while `*p == expected`, until woken. For building your own locks. |
| `int futex_wake(int* p, int count)` | Returns how many threads were woken. |

## Files

### `stdio.h`

| Function | |
|---|---|
| `FILE* fopen(const char* path, const char* mode)` | `"r"` read, `"w"` new or replaced, `"a"` add to the end, `"wx"` only if it doesn't exist. No `"+"` yet. |
| `int fclose(FILE* f)` | `0`, or `EOF` if not everything could be written. |
| `int fflush(FILE* f)` | Write out what is buffered. `NULL` = all files. |
| `size_t fread(void* out, size_t size, size_t count, FILE* f)` | |
| `size_t fwrite(const void* data, size_t size, size_t count, FILE* f)` | |
| `int fgetc(FILE* f)`, `char* fgets(char* out, int size, FILE* f)` | `fgets` keeps the `'\n'`. |
| `int fputc(int c, FILE* f)`, `int fputs(const char* s, FILE* f)` | |
| `int feof(FILE* f)`, `int ferror(FILE* f)` | |
| `int remove(const char* path)` | Delete a file or an empty directory. |

### `unistd.h`, `fcntl.h`, `sys/stat.h`

The same without buffering, using file numbers. 0, 1 and 2 are `stdin`, `stdout` and `stderr`.

| Function | |
|---|---|
| `int open(const char* path, int flags)` | `O_RDONLY`, `O_WRONLY` or `O_RDWR`, plus `O_CREAT`, `O_EXCL`, `O_TRUNC`, `O_APPEND` |
| `ssize_t read(int fd, void* buffer, size_t size)` | Bytes read, `0` at the end. |
| `ssize_t write(int fd, const void* buffer, size_t size)` | Bytes written. |
| `int close(int fd)` | What was written is on the disk then. |
| `int unlink(const char* path)` | Same as `remove`. |
| `int mkdir(const char* path, mode_t mode)` | `mode` is ignored. |
| `void* sbrk(intptr_t grow)` | More heap. Returns `(void*)-1` on an error. Use `malloc` instead. |
| `void _exit(int code)` | End without writing out buffered files. |

## Text

### `stdio.h`

| Function | |
|---|---|
| `printf`, `fprintf`, `snprintf`, `vprintf`, `vfprintf`, `vsnprintf` | `%d %i %u %x %X %o %c %s %p %f %%` with width, precision, `-`, `0`, `+`, `*`, `h`, `l`, `z` |
| `puts`, `putchar`, `getchar`, `perror` | |

### `string.h`

`memcpy` `memmove` `memset` `memcmp` `strlen` `strcmp` `strncmp` `strcpy` `strncpy`
`strcat` `strchr` `strrchr` `strstr` `strdup` `strerror`

### `ctype.h`

`isdigit` `isxdigit` `isalpha` `isalnum` `isupper` `islower` `isspace` `isprint`
`ispunct` `toupper` `tolower`

## Memory and the rest: `stdlib.h`

`malloc` `calloc` `realloc` `free` `exit` `abort` `atoi` `strtol` `abs` `rand` `srand`

Also: `errno.h` (`errno` and the `E...` codes), `limits.h`, and from the compiler
`stdint.h`, `stddef.h`, `stdbool.h`, `stdarg.h`.

## Drawing: `gfx/Graphics.h` (C++ only)

The kernel's own drawing code, in namespace `gfx`.

| Type | |
|---|---|
| `Color` | `Color(r, g, b)`, `Color::hex(0xRRGGBB)`, `Color::lerp(a, b, t)`; ready-made ones in `gfx::colors` |
| `Point`, `Rect` | `Rect{ x, y, w, h }` with `right` `bottom` `empty` `contains` `intersect` `offset` `inset` |
| `Surface` | Pixels that belong to someone else. `Surface::wrap(fb)` is the screen. |
| `Bitmap` | Pixels of its own, for drawing off-screen. Check `valid()`, draw on `surface()`. |
| `Graphics` | Draws on a `Surface`; see below. |
| `Font` | `g_font_terminus16`, 8x16, is the only one and the default. |

`Graphics` has:

- **Shapes:** `clear` `put_pixel` `get_pixel` `draw_hline` `draw_vline` `draw_line`
  `draw_polyline` `draw_rect` `draw_circle` `draw_ellipse` `draw_triangle` `fill_rect`
  `fill_circle` `fill_ellipse` `fill_triangle` `fill_gradient` `draw_bevel`
- **Text:** `draw_char` `draw_text` `text_width` `text_height` `set_font` `font`
- **Copying:** `blit`; `target` is the surface it draws on
- **Limiting where it draws:** `set_clip` `reset_clip` `clip`

## Limits

| | |
|---|---|
| Open files per process | 16 |
| Processes, threads per process | 64 each |
| Program arguments | 16, at most 4096 bytes together |
| Stack per thread | 256 KiB |
| Path length | 255 characters |
| Names of new files | 8.3, like `settings.txt` |

## Not there yet

`fseek`, renaming files, listing a directory, the current date, `math.h`, sharing memory or
sending messages between programs, and the C++ standard library.

## System calls

The functions above are thin wrappers around `int $0x80`. The numbers and arguments are in
`include/bos/syscall.h`. How to add one: [PROGRAMS.md](PROGRAMS.md#adding-a-system-call).
