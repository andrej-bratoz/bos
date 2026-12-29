# Writing programs for BinkOS

Write C (or C++) on the host, run `make run`, and start it from the prompt.

```
mkdir user/apps/greet
$EDITOR user/apps/greet/main.c
make run
> greet
```

- **One folder per program.** Every `.c`, `.cpp` and `.S` in `user/apps/greet/` is
  compiled and linked into `greet.exe`, including those in subfolders. No Makefile change
  needed. Exactly one file has `main`. The `.exe` is an ELF file, as on Linux: only the
  name is borrowed from DOS. Static libraries end in `.lib` (see below).
- **Folder name: up to 64 characters**: letters, digits, `-`, `_` or dots (not at the start or
  the end). In lower case, with `.exe` added, it becomes the program's file name: `greet` gives
  `greet.exe`, `nu.sql` gives `nu.sql.exe`. For another name, see `APP_NAME` below.
- **Data files** go into `disk/`. They end up in the root of the same disk;
  subfolders work (`fopen("maps/one.txt", "r")`). Long names and spaces are fine;
  each file can also be opened by its 8.3 alias (`ALONGF~1.TXT`).
- Programs can save files there too. See below for how the disk is kept between runs.

```c
#include <stdio.h>
#include <bos.h>

int main(int argc, char** argv) {
    printf("%s started after %lu ms\n", argv[0], uptime_ms());
    sleep_ms(500);
    return 0;
}
```

### Settings for one program: `app.mk`

Most programs don't need this. If yours does, put a file `app.mk` in its folder, with any of:

```make
# user/apps/greet/app.mk
APP_NAME    = hi                    # the program is hi.exe, not greet.exe
APP_EXCLUDE = old.c tests/%         # don't compile these; % = anything
APP_INCLUDE = . include             # search these folders for headers
APP_FLAGS   = -O0 -DVERSION=2       # more compiler flags, for C and C++
APP_LIBS    = strutil               # link with libraries from user/libex (see below)
```

Files and folders are relative to the program's own folder. `APP_INCLUDE = .` lets a file
in a subfolder write `#include "app.h"` instead of `"../app.h"`. `APP_FLAGS` come last, so
they win over the normal ones (`-O2 -Wall -Wextra`...). A change in `app.mk` recompiles
that program only.

`APP_NAME` follows the same rules as a folder name, without `.exe`. After a rename the hard disk
still has the program under its old name too, until you delete it there (`del greet.exe`).

## Libraries

Code that several programs use goes into a library: one folder in `user/libex/`, built like a
program, but into a static library `_build/user/<name>.lib` instead of a `.exe`. These are the
extra system libraries, next to `libc`: `sys.lib` (`user/libex/sys`: strings, lists, regular
expressions, INI files) is the first. Include the parts you use:
`<sys/util.h>` (automatic cleanup), `<sys/list.h>`, `<sys/utf8-string.h>`, `<sys/regex.h>`,
`<sys/ini.h>`, and the third-party `<sys/ext/cvector.h>`. A library's name follows the same
rules as a program's: `user/libex/nu.sql` becomes `nu.sql.lib`.

```
user/libex/strutil/strutil.h       declarations; use extern "C" if C programs should call C++ code
user/libex/strutil/trim.c          every .c, .cpp and .S is compiled into strutil.lib
user/apps/greet/app.mk            APP_LIBS = strutil
user/apps/greet/main.c            #include <strutil/strutil.h>
```

- **Headers** are found as `<folder/file.h>`, for every library and program: `user/libex` is on the
  include path. Inside the library, `"file.h"` works too.
- **`APP_LIBS`** in a program's `app.mk` lists the libraries it links with, by name. Only the parts
  of a library a program uses end up in it. A library that uses another one is fine, but the
  program has to list both (otherwise: `undefined reference`); the order doesn't matter.
- A library can use libc, `base/` and `gfx/`, like a program. It has no `main`.
- An optional `lib.mk` works like `app.mk`: `LIB_NAME`, `LIB_EXCLUDE`, `LIB_INCLUDE`, `LIB_FLAGS`.
  The name follows the same rules; a library may have the same name as a program.
- Changing a library rebuilds it and relinks the programs that list it, nothing else.
- `.lib` files aren't put on the disk: programs already contain what they use.

## At the prompt

`dir [folder]` and `type <file>` look at the disk. `copy <from> <to>`, `del <path>`,
`ren <from> <to>` and `mkdir <path>` change it. `mem`, `date`, `ticks`, `clear`, `demo`
and `help` do what `help` says. `keyb` lists the keyboard layouts, and `keyb si` switches
to one (the one at boot is `keyb=` in `boot/limine.conf`). Any other word runs a program:
`greet a b` starts `greet.exe` with `argv = {"greet", "a", "b"}`, and `sub/greet` one in a
folder. The prompt adds `.exe` unless the word ends in it already, so `greet.exe` works too,
and `nu.sql` starts `nu.sql.exe`. Only `.exe` files can be started from the prompt. Put an argument with spaces
in double quotes: `copy "my notes.txt" backup.txt`.

A non-zero result is shown as `(exit code N)`, except 128 (the program crashed, which
is reported already) and 130 (Ctrl+C). **Ctrl+C** ends the running program and
everything it started.

## The hard disk

`make run` (or `./run_qemu.sh`) starts BinkOS from `hdd.img`, a 64 MiB disk that keeps
its files when you close QEMU. It is created the first time.

| Command | What it does |
|---|---|
| `make run` | Put the new kernel and programs on the disk, then start. Your own files stay. |
| `make run NEW_DISK=1` or `./run_qemu.sh --new-disk` | Start over with a new disk. **Everything on the old one is lost.** |
| `make run-cd` or `./run_qemu.sh --cd` | Start from the CD image. It has a copy of the disk in memory: changes are lost. |
| `make hdd`, `make new-hdd` | Only update or recreate the disk. |

- Files in `disk/` are copied only if they're missing on the hard disk. To replace one, delete
  it in BinkOS first (`del readme.txt`).
- A program you delete from `user/apps/` stays on the hard disk until you delete it there too.
- Close QEMU before you run `make hdd`; it refuses while the disk is in use.
- `make clean` doesn't touch `hdd.img`.
- From the host: `mdir -i hdd.img@@1M ::` lists it, `mcopy -i hdd.img@@1M ::/file.txt .` copies a file out.

## What you can use

The complete list of functions is in [API.md](API.md). In short:

| Header | Contents |
|---|---|
| `stdio.h` | `printf` family (with `%f`), `puts`, `putchar`, `fopen`/`fread`/`fgets`/`fgetc`, `fwrite`/`fputs`/`fflush`, `remove`, `getchar`, `perror` |
| `stdlib.h` | `malloc` family, `exit`, `atoi`, `strtol`, `rand` |
| `string.h`, `ctype.h`, `errno.h`, `limits.h`, `assert.h` | the usual basics |
| `unistd.h` | raw `read`, `write`, `open`, `close`, `unlink`, `sbrk` |
| `time.h` | `time`, `localtime`, `mktime`, `strftime` |
| `fcntl.h`, `sys/stat.h` | flags for `open` (`O_CREAT`, ...), `mkdir`, `stat` |
| `dirent.h` | `opendir`, `readdir`, `closedir`: list a folder |
| `bos.h` | `sleep_ms`, `uptime_ms`, `map_framebuffer`, `get_event`, `file_info`, `read_dir`, processes, threads, mutexes |
| `stdint.h`, `stddef.h`, `stdbool.h`, `stdarg.h` | from the compiler |

C++ works without exceptions, RTTI and the standard library. Destructors of
global objects don't run at exit. `double` and SSE work, but there's no `math.h` yet.

Not there yet: `fseek`, `exec`, and sharing memory between programs.
Every thread has a 256 KiB stack.

## Saving files

```c
FILE* f = fopen("settings.txt", "w");       // "w" = new or replaced, "a" = add to the end
if (!f) { perror("settings.txt"); return 1; }
fprintf(f, "name=%s\n", name);
if (fclose(f) != 0) perror("settings.txt");  // e.g. the disk is full
```

- **Check `fclose`.** Text is collected in a buffer first, so an error may only show up there.
  Once `fclose` succeeds, the file is on the disk.
- Names can be long and have spaces: `my settings.json` works. `EINVAL` for one with `"*:<>?\|`, one ending in `.` or a space, or one over 255 bytes.
- `fopen(path, "wx")` fails with `EEXIST` if the file is there already.
- While a file is open for writing, nobody can open it again, and an open file can't be
  removed or replaced: `EBUSY`. Keep files open only as long as you need them.
- A program that crashes or gets Ctrl+C loses what was still in the buffer. `fflush` writes it earlier.
- `mkdir("saves", 0)` makes a directory, `remove(path)` deletes a file or an empty directory.
- `opendir`/`readdir` list a folder, `stat` tells a file from a folder (`S_ISDIR`): see [API.md](API.md#folders-direnth).
- Started from the CD (`make run-cd`), everything works but is forgotten at power-off.

`user/apps/note` is a small example.

## Date and time

```c
time_t now = time(NULL);
char text[40];
strftime(text, sizeof(text), "%A, %d %B %Y, %H:%M", localtime(&now));   // Sunday, 20 December 2026, 18:43
```

It comes from the PC's own clock, which doesn't know its time zone: we take it as local
time, and `run_qemu.sh` sets it to the local time of your computer. On another
virtual machine, or a PC that also runs Linux, the clock may be set to UTC instead.
To measure how long something takes, use `uptime_ms()`.

## Drawing on the screen

`map_framebuffer` puts the real framebuffer into your program's memory:

```c
struct bos_framebuffer fb;
if (map_framebuffer(&fb) != 0)
    return 1;
uint32_t* row = (uint32_t*)((char*)fb.pixels + y * fb.pitch);   // pitch is in bytes
row[x] = (r << fb.red_shift) | (g << fb.green_shift) | (b << fb.blue_shift);
```

- The text console is hidden until your program ends, then repainted. Until
  then `printf` only shows up on serial, which is handy for debugging.
- Draw into a `malloc`ed back buffer and copy it over when a frame is complete.
  Drawing directly flickers, and reading the framebuffer is very slow on real hardware.
- In C++ you don't have to do this by hand: the kernel's own drawing code
  (`common/gfx`: `Color`, `Rect`, `Surface`, `Bitmap`, `Graphics`) works in programs too.
  It is C++ only; from C, write pixels as above.
- `user/apps/windows` is a complete example: overlapping windows
  you can raise, drag and switch with Tab.

```cpp
#include <bos.h>
#include <gfx/Graphics.h>

gfx::Graphics g(gfx::Surface::wrap(fb));
g.fill_rect({ 10, 10, 200, 100 }, gfx::colors::Face);
g.draw_text(20, 20, "Hello", gfx::colors::Black);
```

## Keyboard and mouse events

```c
struct bos_event e;
while (get_event(&e, -1) == 1) {            // -1 = wait, 0 = just check, 20 = wait up to 20 ms
    if (e.type == BOS_EVENT_KEY_DOWN && e.key == BOS_KEY_ESCAPE) break;
    if (e.type == BOS_EVENT_KEY_DOWN && e.key == BOS_KEY_CHAR)   type_char(e.codepoint);
    if (e.type == BOS_EVENT_MOUSE_DOWN && e.button == BOS_BUTTON_LEFT) click(e.x, e.y);
}
```

All types, keys and fields are in `include/bos/event.h`.

- A key's character is `codepoint`: Unicode, made by the keyboard layout with
  Shift, AltGr, Caps Lock and dead keys (on a Slovenian keyboard ˇ then c gives
  `č`). `ch` holds it too, but only if it is ASCII, else 0.
- `modifiers` has `BOS_MOD_ALT_GR` for AltGr, which is not Alt: it types characters.
  A dead key gives a key-down event with `BOS_KEY_NONE`; the character comes with
  the next key.

- `x`, `y` and `buttons` are valid in **every** event. The pointer starts in the
  centre of the screen and can't leave it. Drawing it is up to you.
- Handle everything that's waiting before you redraw (see `windows`), or a slow
  program falls behind the mouse.
- The first event is usually the Enter key being released, from starting the program.
- Ctrl+C still ends the program, so you can't use it as a shortcut yet.
- In QEMU the pointer follows the host's exactly, without capturing the mouse.

## Starting other programs

```c
char* args[] = { "hello", "one", NULL };
int pid = spawn("hello.exe", args);         // runs at the same time as you
int code;
wait_process(pid, &code, -1);               // pid -1 = whichever ends first
```

- Every process has its own memory. A crash only ends that one, with code 128.
- Call `wait_process` for everything you start, or its entry is kept until you exit.
- When the program you started at the prompt ends, whatever it left running ends too.
- The screen and `get_event` belong to **one** process: the first that asks. Others get
  `EBUSY`, also when reading the keyboard, until that process ends.

## Threads

```c
int worker(void* arg) { ...; return 5; }

int id = thread_create(worker, arg);
int result;
thread_join(id, &result);

mutex_t m = MUTEX_INIT;
mutex_lock(&m);  shared++;  mutex_unlock(&m);
```

- Threads share all memory, so protect what several of them change. `malloc` and `stdio` already do.
- `errno` is separate for every thread. Your own variables can be too: `static _Thread_local int x;`.
- The program ends when `main` returns, even if other threads are still running.
- At most 64 threads per process (unjoined ones count) and 64 processes.
- `futex_wait`/`futex_wake` are there for building your own locks and queues.

`user/apps/parallel` shows both.

## When it crashes

```
greet.exe crashed: Page Fault at 400219, writing address 0
```

Only the program ends, not the system. To get the source line on the host:

```
addr2line -e _build/user/debug/greet.exe 400219
```

Everything a program prints also goes to the serial port, so with `make run`
you can copy it from the host terminal.

## Adding a system call

1. Give it the next number in `include/bos/syscall.h`.
2. Handle it in `kernel/syscall/kSyscall.cpp`. Never touch a program's pointer
   directly: copy through `mm::copy_from_user` and `mm::copy_to_user`
   (`mm/kUserMemory.h`), which fail with `-BOS_EFAULT` instead of crashing.
3. Add a wrapper in `user/libc/syscall.c` and declare it in a header.
