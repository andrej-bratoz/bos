# BinkOS architecture

BinkOS is a small x86_64 OS. It **boots like MS-DOS**: a text console, a prompt,
and a FAT filesystem. Unlike DOS, every program runs in **ring 3** behind a
system-call boundary, in its own address space, and several run at once. A
program can also take over the screen, keyboard and mouse and draw on the screen
itself, which is how the `windows` program shows overlapping windows. The
directory layout is meant to keep the system-call boundary clean.

For explanations of the code that already exists (and what to read about
it), see [LEARNING.md](LEARNING.md). To write programs, see [PROGRAMS.md](PROGRAMS.md)
and [API.md](API.md).

## Layers

```
 ┌────────────────────────────────────────────┐
 │ user/apps: hello, cat, note, parallel,     │   ring 3: programs
 │            setup, windows                  │
 ├────────────────────────────────────────────┤
 │ user/libc                                  │   ring 3: libraries
 │ common/gfx, common/base   drawing, font, strings   (compiled into both rings)
 ╞════════════════ syscall ═══════════════════╡   include/bos/  (shared ABI)
 │ kernel/console  text console, built-in prompt
 │ kernel/proc     processes, threads, scheduler, ELF loader
 │ kernel/fs  kernel/mm  kernel/syscall  kernel/core (handles)
 │ kernel/drivers  video (framebuffer), serial, input (kbd, mouse), timer, pci, disk
 │ kernel/arch/x86_64   GDT/TSS, IDT, PIC/APIC, paging, context switch, user copies
 └────────────────────────────────────────────┘   ring 0
```

## Directory layout

```
bos/
├── Makefile                 top level: kernel -> userland -> ISO, plus run / clean
├── boot/                    everything the bootloader needs, nothing the kernel compiles
│   ├── limine.conf
│   └── limine/              vendored Limine binaries + host tool
├── include/
│   └── bos/                 SHARED kernel <-> user ABI headers (C-compatible only):
│                            syscall numbers, error codes, file info, dates,
│                            input events and key codes, the framebuffer
├── common/                  freestanding code compiled into BOTH kernel and user
│   ├── platform.h           what that code needs from each side: memory, fatal errors
│   ├── gfx/                 Color, Rect, Surface/Bitmap, Graphics (drawing + text), fonts/
│   └── base/                mem*/str* functions and UTF-8 (C), kstd::string and a list (C++)
├── kernel/                  ring 0, freestanding C++, linked at 0xffffffff80000000
│   ├── Makefile
│   ├── linker.ld
│   ├── boot/                bootloader glue: Limine requests, entry point -> kernel_main
│   ├── arch/x86_64/         everything CPU-specific (port I/O, GDT, IDT, PIC, APIC, paging,
│                            interrupt stubs, context switch, copies from and to programs)
│   ├── core/                kernel_main, init order, panic, kernel::Object (what handles point to)
│   ├── lib/                 kernel-only helpers (kernel printf, new/delete, the kernel side of platform.h)
│   ├── drivers/             hardware drivers, one folder per device class
│   │   ├── serial/
│   │   ├── video/           raw framebuffer only: pointer, pitch, size, format
│   │   ├── input/           PS/2 keyboard + mouse -> one event queue; keyboard layouts
│   │   │   └── layouts/     one file per layout, listed in list.h
│   │   ├── timer/           PIT timer: ticks, sleep; RTC: date and time
│   │   ├── pci/             finds devices
│   │   └── disk/            SATA disks (AHCI), interrupt-driven (MSI)
│   ├── mm/                  physical frame allocator, virtual memory, kernel heap
│   ├── fs/                  block devices and their cache, partitions, the VFS, FAT16, open files
│   ├── proc/                processes, threads and scheduler, ELF loader, kernel::Mutex
│   ├── syscall/             syscall table + handlers (numbers come from include/bos)
│   ├── console/             text console on the framebuffer (the "DOS" screen), built-in prompt,
│                            the console as a handle (stdin/stdout/stderr)
│   └── gfx/                 the `demo` command; the drawing code is in common/gfx
├── disk/                    files copied to the BinkOS disk as they are
├── user/                    ring 3, never includes anything from kernel/
│   ├── crt/                 crt0 (_start -> main -> exit syscall)
│   ├── libc/                minimal libc on top of syscalls
│   ├── libcxx/              the user side of common/platform.h
│   ├── libex/<name>/        extra system libraries, each a <name>.lib: sys.lib (strings,
│                            lists, regex, INI files), later e.g. crypto.lib
│   ├── shell/     (future)  the COMMAND.COM equivalent (console, later also in a window)
│   └── apps/<name>/         one folder per program
├── test/                    unit tests, run on the host with `make test` (see TESTING.md)
├── tools/                   host-side helpers: make_hdd.sh (the hard disk image),
│                            psf2cpp.py (console font -> C++ table), make_compose.py
│                            (what dead keys and letters combine to)
└── docs/
```

## Rules

1. **`kernel/` and `user/` never include each other.** Anything both sides need
   (syscall numbers, struct layouts, error codes, GUI message ids) goes in
   `include/bos/`. Those headers must be plain C-compatible: fixed-width types,
   no classes and no kernel pointers. Code that both sides need goes in
   `common/` and gets compiled twice, once with the kernel flags and once with
   the user flags. It can't include anything from `kernel/` or `user/`: what it
   needs from them is declared in `common/platform.h` and implemented by each side.
2. **CPU-specific code lives only in `kernel/arch/x86_64/`.** Inline asm,
   `inb`/`outb`, MSRs and descriptor tables belong there.
3. **Includes are rooted at `kernel/`**, e.g. `#include "drivers/serial/kSerial.h"`.
   Shared headers are included as `#include <bos/syscall.h>`, and code from
   `common/` as `#include "gfx/Graphics.h"`.
4. **Any `.c`/`.cpp`/`.S` under `kernel/` gets compiled automatically.** Adding
   a new file or folder needs no Makefile change.
5. **Bootloader specifics stay in `kernel/boot/`.** `kernel_main` never sees a
   Limine type.
6. **Drivers don't draw.** `drivers/video` only describes the framebuffer.
   Anything that draws goes through `gfx`. The console, the `demo` command and a
   program that maps the framebuffer are what write to the screen.

7. **System calls are plain C.** Their arguments are integers, handles and
   pointers to plain C structs from `include/bos/`: no classes or callbacks
   cross the boundary, and the kernel checks every one. `libc` and `bos.h` are
   C too; C++-only code like `gfx` sits on top and is optional.

## Extension points

Where new things plug in, so that adding them doesn't mean reworking what's there:

- **Something programs read, write or wait on** (pipes, windows, message queues,
  devices): derive from `kernel::Object` (`core/kObject.h`) and give it to the
  program with `proc::add_handle`. `read`, `write` and `close` already work on it;
  new calls take the handle as their first argument. Handles 0-2 are shared with
  the process that called `spawn`, which is how a shell redirects them.
- **A filesystem**: a `FileSystem` driver plus one line in `fs/kVfs.cpp`; see
  [FILESYSTEMS.md](FILESYSTEMS.md).
- **A system call**: the next number in `include/bos/syscall.h`, a case in
  `dispatch` (up to six arguments), a wrapper in `user/libc`.
- **Memory a process doesn't own** (device memory, pages shared with others): map it
  with `mm::kMapBorrowed`, so tearing down the process leaves it alone. Whoever owns
  the frames frees them, e.g. the object behind the handle the program mapped it from.
- **Kernel data used across a block()** (a driver waiting for an interrupt):
  `kernel::Mutex` (`proc/kMutex.h`). The VFS takes one around every call already.
- **A device that interrupts**: `arch::irq_enable` for the legacy IRQs 0-15, or
  `arch::msi_allocate` and `pci::enable_msi` for a PCI device. The driver waits
  with `sched::block` and the handler calls `sched::wake`, as `drivers/disk/kAhci.cpp` does.
- **A keyboard layout**: a file in `drivers/input/layouts/` (copy `si.cpp`: four
  rows per layer, written as the keys look) and its name in `layouts/list.h`.
  `make test` checks it: row lengths, glyphs in the font, dead keys that combine.
- **Characters the console can show**: `CHARSET` in `tools/psf2cpp.py`, then run it
  and `tools/make_compose.py` again. Text is UTF-8 everywhere already.
- **A program's memory, from the kernel**: only through `mm::copy_from_user` and
  `mm::copy_to_user` (`mm/kUserMemory.h`). They survive bad addresses, and will
  keep working once pages are mapped on demand or copied on write.

## Memory map

| Range                                   | Use                                   |
|-----------------------------------------|---------------------------------------|
| `0x0000_0000_0040_0000` to `0x4000_0000` | program image (ELF), up to 1 GiB (`proc/kProcess.h`) |
| after the image, up to `0x1000_0000_0000` | the program's heap (`sbrk`)         |
| `0x0000_2000_0000_0000`                 | framebuffer, if the program maps it   |
| below `0x0000_7fff_ffff_0000`           | thread stacks: 256 KiB each, 1 MiB apart |
| `0xffff_8000_0000_0000` (Limine HHDM)   | direct map of all physical memory, and device registers (MMIO) |
| `0xffff_fe00_0000_0000`                 | kernel stacks: 32 KiB each, in 64 KiB slots, unmapped below (`mm/kVmm.h`) |
| `0xffff_ffff_8000_0000`                 | kernel image (`-mcmodel=kernel`)      |

Each process gets its own lower half. The upper half is the kernel's and is
mapped identically in every address space.

## Roadmap

What has been built so far, in order. Ideas for what comes next, with
instructions, are in [ROADMAP.md](ROADMAP.md).

Each step should boot and show something before you move on.

**Phase 1: kernel base**
1. ✅ GDT with kernel and user segments + TSS (`arch/x86_64/kGdt`).
2. ✅ IDT + exception handlers that panic with a register dump (`arch/x86_64/kIdt`, `kIsr.S`).
3. ✅ Physical frame allocator (`mm/kPmm`), own page tables (`mm/kVmm`: kernel
   W^X, HHDM with 2 MiB pages, MMIO mapping) and kernel heap (`mm/kHeap`, global `new`/`delete`).
   Still open: reclaiming bootloader-reclaimable memory.
4. ✅ PIC through the Local APIC (`arch/x86_64/kIrq`, `kApic`), PIT timer, PS/2 keyboard
   with layouts (US, Slovenian) and dead keys, UTF-8 text with a European font,
   `console/` text console with a small built-in prompt (a stand-in until the ring 3 shell).
   PCI devices can interrupt by MSI (`arch::msi_allocate`); there is no I/O APIC driver.

**Phase 2: DOS with ring 3**

5. ✅ FAT16 on a hard disk (PCI, AHCI), or on a RAM disk when started from the CD: `fs/`.
   Programs can write too; a file has either one writer or any number of readers.
   Long (VFAT) names and rename. Drivers sit behind a VFS (`fs/kVfs.h`) with mount
   points, so other filesystems can be added: see [FILESYSTEMS.md](FILESYSTEMS.md).
   A block cache in between; the disk driver sleeps until the controller interrupts.
6. ✅ ELF loader, 27 system calls through `int 0x80` with up to six arguments
   (`include/bos/syscall.h`): files and folders, processes, threads, futexes, time,
   the screen and input. File descriptors are handles to kernel objects. Still
   open: `exec` (needed by the shell).
   `syscall`/`sysret` would be faster and can replace `int 0x80` later inside `libc`.
7. ✅ `user/crt` + `user/libc`; userland build with its own flags and linker script.
8. Shell that runs one program at a time and waits for it to exit.

**Phase 3: multitasking**

9. ✅ Processes with their own address spaces, threads with their own kernel stacks
   (with guard pages), preemptive round-robin scheduler (`proc/kSched`). Kernel code
   itself is never preempted; it switches only where it blocks.
10. ✅ Blocking/waking (`sched::block`/`wake`), `spawn`/`wait`/`kill`, futexes.
    Next: shared memory and messages between processes.

**Phase 4: graphics and input**

11. ✅ `gfx`: surfaces, lines/rects/circles/ellipses/triangles, gradients, bevels,
    blit, an 8x16 console font made from Terminus, off-screen `Bitmap` for double buffering.
    (Done early. It doesn't depend on phases 2-3.)
12. ✅ PS/2 mouse driver, `get_event` system call. The cursor is drawn by the program (see `user/apps/windows`).
