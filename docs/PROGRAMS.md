# Writing programs for BinkOS

Write C (or C++) on the host, run `make run`, and start it from the prompt.

```
mkdir user/apps/greet
$EDITOR user/apps/greet/main.c
make run
> greet
```

- **One folder per program.** Every `.c`, `.cpp` and `.S` in `user/apps/greet/` is
  compiled and linked into `GREET.ELF`. No Makefile change needed.
- **Folder name: at most 8 characters**, letters and digits only. It becomes the file name on a FAT disk.
- **Data files** go into `disk/`. They end up in the root of the same disk;
  subfolders work (`fopen("maps/one.txt", "r")`). Keep those names 8.3 too:
  longer ones only show up under their short alias (`ALONGF~1.TXT`).
- The disk is **read-only** and 16 MiB (`DISK_MB` in the `Makefile`). It's rebuilt by `make`, so
  a change needs a reboot of BinkOS.

```c
#include <stdio.h>
#include <bos.h>

int main(int argc, char** argv) {
    printf("%s started after %lu ms\n", argv[0], uptime_ms());
    sleep_ms(500);
    return 0;
}
```

## At the prompt

`dir [folder]` and `type <file>` look at the disk. Any other word runs a program:
`greet a b` starts `GREET.ELF` with `argv = {"greet", "a", "b"}`. A non-zero
result is shown as `(exit code N)`. **Ctrl+C** ends a running program.

## What you can use

| Header | Contents |
|---|---|
| `stdio.h` | `printf` family (with `%f`), `puts`, `putchar`, `fopen`/`fread`/`fgets`/`fgetc` (reading only), `getchar`, `perror` |
| `stdlib.h` | `malloc` family, `exit`, `atoi`, `strtol`, `rand` |
| `string.h`, `ctype.h`, `errno.h`, `limits.h` | the usual basics |
| `unistd.h` | raw `read`, `write`, `open`, `close`, `sbrk` |
| `bos.h` | `sleep_ms`, `uptime_ms` |
| `stdint.h`, `stddef.h`, `stdbool.h`, `stdarg.h` | from the compiler |

C++ works without exceptions, RTTI and the standard library. Destructors of
global objects don't run at exit. `double` and SSE work, but there's no `math.h` yet.

Not there yet: writing files, `fseek`, reading single keys without Enter,
graphics, and starting a program from a program. The stack is 256 KiB.

## When it crashes

```
greet.ELF crashed: Page Fault at 400219, writing address 0
```

Only the program ends, not the system. To get the source line on the host:

```
addr2line -e _build/user/debug/greet.elf 400219
```

Everything a program prints also goes to the serial port, so with `make run`
you can copy it from the host terminal.

## Adding a system call

1. Give it the next number in `include/bos/syscall.h`.
2. Handle it in `kernel/syscall/kSyscall.cpp`. Check every pointer with
   `mm::vmm_user_accessible` before touching it.
3. Add a wrapper in `user/libc/syscall.c` and declare it in a header.
