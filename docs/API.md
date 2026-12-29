# What programs can call (ring 3)

Everything here works from C and C++, except `gfx` and `kstd::string`, which are C++ only. For explanations
and examples see [PROGRAMS.md](PROGRAMS.md). The headers are in `user/libc/include/`,
`include/bos/`, `common/gfx/` and `common/base/`.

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
| `int get_date(struct bos_date* out)` | Local date and time: `year` `month` `day` `hour` `minute` `second` |

The standard functions, in `time.h`:

| Function | |
|---|---|
| `time_t time(time_t* out)` | Seconds since 1970, in local time. `out` may be `NULL`. |
| `struct tm* localtime(const time_t* t)`, `gmtime`, `localtime_r` | Split into year, month, ... `gmtime` is the same: we don't know the time zone. |
| `time_t mktime(struct tm* t)` | The other way round. Corrects values out of range, so `tm_mday += 30` works. |
| `size_t strftime(char* out, size_t size, const char* format, const struct tm* t)` | `%Y %m %d %H %M %S %y %e %j %I %p %a %A %b %B %F %T %%` |

### Screen, keyboard and mouse

These belong to one process at a time, the first that asks, until it ends. Others get `EBUSY`.

| Function | |
|---|---|
| `int map_framebuffer(struct bos_framebuffer* out)` | Draw on the screen directly. Hides the text console until the program ends. |
| `int get_event(struct bos_event* out, int timeout_ms)` | Next key or mouse event: `1` = got one, `0` = none. Types and keys: `bos/event.h`. A key's character is in `codepoint` (Unicode, as the keyboard layout makes it); `ch` has it only if it is ASCII. |

### Processes

| Function | |
|---|---|
| `int spawn(const char* path, char* const argv[])` | Start a program. Returns its pid. `argv` ends with `NULL`, or is `NULL` for no arguments. |
| `int wait_process(int pid, int* code, int timeout_ms)` | Wait for a program you started; pid `-1` = any. Returns its pid, `0` = time ran out. `code` may be `NULL`. |
| `int kill_process(int pid)` | It ends with code 128, like a program that crashes. Ctrl+C at the prompt gives 130. |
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
| `FILE* fopen(const char* path, const char* mode)` | `"r"` read, `"w"` new or replaced, `"a"` add to the end, `"wx"` only if it doesn't exist. `"b"` is allowed and changes nothing. No `"+"` yet. |
| `int fclose(FILE* f)` | `0`, or `EOF` if not everything could be written. |
| `int fflush(FILE* f)` | Write out what is buffered. `NULL` = all files. |
| `size_t fread(void* out, size_t size, size_t count, FILE* f)` | |
| `size_t fwrite(const void* data, size_t size, size_t count, FILE* f)` | |
| `int fgetc(FILE* f)`, `char* fgets(char* out, int size, FILE* f)` | `fgets` keeps the `'\n'`. |
| `int fputc(int c, FILE* f)`, `int fputs(const char* s, FILE* f)` | |
| `int feof(FILE* f)`, `int ferror(FILE* f)` | |
| `int remove(const char* path)` | Delete a file or an empty directory. |
| `int rename(const char* from, const char* to)` | Rename or move a file or directory. A file replaces a file of that name; a directory can't replace anything (`EEXIST`). `EBUSY` if either is open. |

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
| `int stat(const char* path, struct stat* out)` | `st_mode` (test with `S_ISDIR`, `S_ISREG`), `st_size`, `st_mtime` (as `time()` counts, `0` = unknown). |
| `void* sbrk(intptr_t grow)` | More heap. Returns `(void*)-1` on an error. Use `malloc` instead. |
| `void _exit(int code)` | End without writing out buffered files. |

### Folders: `dirent.h`

```c
DIR* d = opendir("/saves");                 // NULL: ENOENT, or ENOTDIR for a file
struct dirent* e;
while ((e = readdir(d)))
    printf("%s %s\n", e->d_path, e->d_type == DT_DIR ? "<DIR>" : "");   // "/saves/game1.sav" 
closedir(d);
```

| Function | |
|---|---|
| `DIR* opendir(const char* path)` | `"/"` is the root. |
| `struct dirent* readdir(DIR* d)` | The next entry, `NULL` at the end. `d_name` (UTF-8, up to 255 bytes, case as created), `d_path` (the folder, `/` and `d_name`, ready for `open` or `opendir`), `d_type` (`DT_DIR` or `DT_REG`), and `d_info` with size and date. Overwritten by the next call. |
| `void rewinddir(DIR* d)` | Start from the first entry again. |
| `int closedir(DIR* d)` | |

Folders other than the root start with `.` and `..`; skip them when walking a tree.
A file added or removed while you read a folder may be missed or seen twice.

### `bos.h`

The same without `malloc`, with the date as `struct bos_date` (`bos/file.h`):

| Function | |
|---|---|
| `int file_info(const char* path, struct bos_file_info* out)` | `name`, `directory`, `read_only`, `size`, `modified` (`year` 0 = unknown). |
| `int read_dir(const char* path, int index, struct bos_file_info* out)` | Entry number `index`, from 0. `1` = there is one, `0` = no more, `-1` = error. |

## Text

### `stdio.h`

| Function | |
|---|---|
| `printf`, `fprintf`, `snprintf`, `vprintf`, `vfprintf`, `vsnprintf` | `%d %i %u %x %X %o %c %s %p %f %%` with width, precision, `-`, `0`, `+`, `*`, `h`, `l`, `z` |
| `puts`, `putchar`, `getchar`, `perror` | |

### `string.h`

`memcpy` `memmove` `memset` `memcmp` `strlen` `strcmp` `strncmp` `strcpy` `strncpy`
`strcat` `strchr` `strrchr` `strstr` `strdup` `strerror`

### `base/String.h` (C++ only)

`kstd::string` grows as needed: `kstd::string s("hello"); s += " world"; puts(s.c_str());`
It has `append` `c_str` `length` `at` `+` `+=` `[]`. The kernel uses the same class.

### `ctype.h`

`isdigit` `isxdigit` `isalpha` `isalnum` `isupper` `islower` `isspace` `isprint`
`ispunct` `toupper` `tolower`

## Memory and the rest: `stdlib.h`

`malloc` `calloc` `realloc` `free` `exit` `abort` `atoi` `strtol` `abs` `rand` `srand`

Also: `errno.h` (`errno` and the `E...` codes), `limits.h`, `assert.h` (`assert`, which
prints the file, line and condition and ends the program with code 134; nothing with
`NDEBUG`), and from the compiler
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
| `Font` | `g_font_console16`, 8x16, is the only one and the default. It has Latin-1, Latin Extended-A (`č ć đ š ž ł ő …`), `€` and typographic punctuation; anything else is drawn as `�`. `has(code)` tells. |

`Graphics` has:

- **Shapes:** `clear` `put_pixel` `get_pixel` `draw_hline` `draw_vline` `draw_line`
  `draw_polyline` `draw_rect` `draw_circle` `draw_ellipse` `draw_triangle` `fill_rect`
  `fill_circle` `fill_ellipse` `fill_triangle` `fill_gradient` `draw_bevel`
- **Text:** `draw_char` `draw_text` `text_width` `text_height` `set_font` `font`. Text is UTF-8;
  `draw_char` takes a Unicode code point.
- **Copying:** `blit`; `target` is the surface it draws on
- **Limiting where it draws:** `set_clip` `reset_clip` `clip`

## UTF-8: `base/utf8.h`

All text in BinkOS is UTF-8: file names, the console, what the keyboard types.
`#include <base/utf8.h>` for the functions the kernel uses too:

| Function | |
|---|---|
| `size_t utf8_decode(const char* s, size_t length, uint32_t* code)` | One character: stores its code, returns the bytes it used (at least 1). Broken input gives `UTF8_REPLACEMENT` (U+FFFD). |
| `size_t utf8_encode(uint32_t code, char out[UTF8_MAX_BYTES])` | 1 to 4 bytes; 0 if `code` is not a character. |
| `size_t utf8_previous(const char* s, size_t position)` | Where the character before `position` starts: what Backspace removes. |
| `bool utf8_valid(const char* s, size_t length)` | |
| `size_t utf8_count(const char* s, size_t length)` | Characters, which is columns on the console. |
| `int utf8_feed(struct utf8_decoder* d, unsigned char byte, uint32_t out[2])` | For text that comes a byte at a time: returns the characters this byte completes. |

## Limits

| | |
|---|---|
| Open files per process | 29 (32 handles, 0-2 are stdin, stdout and stderr) |
| Processes, threads per process | 64 each |
| Program arguments | 16, at most 4096 bytes together |
| Stack per thread | 256 KiB |
| Path length | 255 characters |
| Names of files | 255 bytes of UTF-8, like `My settings.json`; not `"*:<>?\|`, not ending in `.` or a space. Case is kept, but only A-Z is matched without it |

## Not there yet

`fseek`, `fopen` modes with `"+"`, `exec`, `math.h`, sharing memory or
sending messages between programs, and the C++ standard library.

## System calls

The functions above are thin wrappers around `int $0x80`. The numbers and arguments are in
`include/bos/syscall.h`. How to add one: [PROGRAMS.md](PROGRAMS.md#adding-a-system-call).
