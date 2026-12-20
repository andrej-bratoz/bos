# BinkOS architecture

BinkOS is a small x86_64 OS. It **boots like MS-DOS**: a text console, a shell,
and a FAT filesystem. Typing `win` starts a **minimal windowing system**, about
1% of Windows 95 (overlapping windows, a desktop, a taskbar and a message loop).
Unlike DOS, every program runs in **ring 3** behind a system-call boundary. The
directory layout is meant to keep that boundary clean from the start.

For explanations of the code that already exists (and what to read about
it), see [LEARNING.md](LEARNING.md). To write programs, see [PROGRAMS.md](PROGRAMS.md)
and [API.md](API.md).

## Layers

```
 ┌──────────────┬──────────────┬──────────────┐
 │  shell.app   │  notepad.app │  clock.app   │   ring 3: apps
 ├──────────────┴──────────────┴──────────────┤
 │ user/libc            user/libgui           │   ring 3: libraries
 │ common/gfx      surfaces, rect/line/blit, bitmap font   (compiled into both rings)
 ╞════════════════ syscall ═══════════════════╡   include/bos/  (shared ABI)
 │ kernel/gui      window manager, input routing, compositing
 │ kernel/proc     processes, scheduler, ELF loader
 │ kernel/fs  kernel/mm  kernel/syscall
 │ kernel/drivers  video (framebuffer), serial, input (kbd, mouse), timer, disk
 │ kernel/arch/x86_64   GDT/TSS, IDT, paging, syscall entry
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
│                            syscall numbers, error codes, gui messages, key codes
├── common/                  freestanding code compiled into BOTH kernel and user
│   ├── platform.h           what that code needs from each side: memory, fatal errors
│   ├── gfx/                 Color, Rect, Surface/Bitmap, Graphics (drawing + text), fonts/
│   └── base/                mem*/str* functions (C), kstd::string (C++)
├── kernel/                  ring 0, freestanding C++, linked at 0xffffffff80000000
│   ├── Makefile
│   ├── linker.ld
│   ├── boot/                bootloader glue: Limine requests, entry point -> kernel_main
│   ├── arch/x86_64/         everything CPU-specific (port I/O, GDT, IDT, paging, syscall entry)
│   ├── core/                kernel_main, init order, panic
│   ├── lib/                 kernel-only helpers (kernel printf, containers, new/delete)
│   ├── drivers/             hardware drivers, one folder per device class
│   │   ├── serial/
│   │   ├── video/           raw framebuffer only: pointer, pitch, size, format
│   │   ├── input/           PS/2 keyboard + mouse -> one event queue
│   │   ├── timer/           PIT timer: ticks, sleep; RTC: date and time
│   │   ├── pci/             finds devices
│   │   └── disk/            SATA disks (AHCI), by polling
│   ├── mm/                  physical frame allocator, virtual memory, kernel heap
│   ├── fs/                  block device interface, RAM disk, partitions, FAT16
│   ├── proc/                processes, threads and scheduler, ELF loader
│   ├── syscall/             syscall table + handlers (numbers come from include/bos)
│   ├── console/             text console on the framebuffer (the "DOS" screen), built-in prompt
│   ├── gfx/                 the `demo` command; the drawing code is in common/gfx
│   └── gui/       (future)  window manager: windows, z-order, decorations, focus,
│                            message queues, compositing to the framebuffer
├── disk/                    files copied to the BinkOS disk as they are
├── user/                    ring 3, never includes anything from kernel/
│   ├── crt/                 crt0 (_start -> main -> exit syscall)
│   ├── libc/                minimal libc on top of syscalls
│   ├── libcommon/           the user side of common/platform.h
│   ├── libgui/    (future)  CreateWindow / GetMessage / Invalidate / drawing helpers
│   ├── shell/     (future)  the COMMAND.COM equivalent (console, later also in a window)
│   └── apps/<name>/         one folder per program
├── tools/                   host-side helpers (e.g. psf2cpp.py: console font -> C++ table)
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
   Anything that draws goes through `gfx`, and only `gui` (or `console` in text
   mode) writes to the real framebuffer.

7. **C first.** Every public user-space API (syscalls, `libc`, `libgui`, shell
   interfaces) must be usable from plain C, because early on (and in any
   self-hosted toolchain) only a C compiler may be available. C++ is a
   convenience layer on top, never a requirement. See "User-space API design".

## GUI design (1% of Win95)

**Where the window manager lives: in the kernel** (`kernel/gui`), the way NT
put `win32k.sys` in the kernel. A user-space display server would need IPC,
shared memory and preemptive scheduling before the first window appeared.
Keeping it in the kernel only needs syscalls. The syscall ABI in
`include/bos/gui.h` doesn't depend on where the WM lives, so it can move out of
the kernel later without breaking apps.

**Prototype in ring 3 first.** A program can map the framebuffer
(`map_framebuffer`), so window manager code can already be written and tested as an ordinary
program. Until programs can share memory, it has to draw all windows itself.

**Model**
- **Window:** id, owning process, rect, title, flags, z-order, and a
  **client surface**, which is a pixel buffer the kernel maps into the app's
  address space. Apps draw into their own buffer with `libgui`/`common` gfx
  code. No syscall per pixel.
- **Invalidate:** the app calls `gui_invalidate(win, rect)`. The WM then
  composites the dirty area into a back buffer: desktop, then windows back to
  front, then decorations and cursor. After that it copies to the framebuffer.
- **Messages:** each process has a queue of fixed-size messages
  (`MSG_KEY`, `MSG_MOUSE_*`, `MSG_PAINT`, `MSG_CLOSE`, `MSG_TIMER`, ...).
  `gui_get_message()` blocks. **That blocking call is where the scheduler
  switches tasks**, which gives cooperative multitasking just like Win 3.x.
  Timer-driven preemption can be added later.
- **WM-owned behaviour:** title bars, dragging, close button, focus on click,
  a taskbar, and the mouse cursor. Apps only see their client area.

**App skeleton (target)**
```cpp
int main() {
    Window w = gui_create_window("Clock", 100, 100, 200, 80);
    Message m;
    while (gui_get_message(&m)) {
        if (m.type == MSG_PAINT) { draw_time(w.surface); gui_invalidate(w, ALL); }
        if (m.type == MSG_CLOSE) break;
    }
}
```

## User-space API design: C first, interfaces on top

Three layers, each usable from C, each built on the one below:

```
 3. Interfaces (COM-style)   IWindow, IShellFolder, ...   QueryInterface for contracts
 2. Flat C libraries         libc, libgui: gui_create_window(), gui_get_message(), ...
 1. System calls             numbers + registers + handles + plain structs (include/bos/)
 ──────────────────────────── kernel boundary ─────────────────────────────────────────
```

**1. System calls: flat, forever.** The kernel validates every argument from
an untrusted caller, so the boundary stays as simple as possible: integers,
handles, and pointers to plain C structs. No vtables, no callbacks across the
boundary. (Same as Windows: `ntdll` is flat, and COM lives in user mode.)

**2. Flat C libraries.** Thin wrappers over the syscalls. A C program can do
everything with these alone. The app skeleton above is written at this level.

**3. Interfaces: COM-style contracts, defined in C.** Objects are reached
through interfaces. You ask an object whether it supports a contract
(`QueryInterface`) instead of the API growing `FooEx2` functions. Each
interface is defined **C-first**, the way MIDL-generated COM headers work: a
struct whose first member points to a table of function pointers, each taking
the object as its first parameter.

```c
/* include/bos/unknown.h (sketch) */
typedef uint64_t bos_iid;                      /* interface id: 64-bit constant, not a GUID */

typedef struct IUnknown IUnknown;
typedef struct IUnknownVtbl {
    int32_t  (*QueryInterface)(IUnknown* self, bos_iid iid, void** out);
    uint32_t (*AddRef)(IUnknown* self);
    uint32_t (*Release)(IUnknown* self);
} IUnknownVtbl;
struct IUnknown { const IUnknownVtbl* vtbl; };

/* C:   win->vtbl->SetTitle(win, "Hello");
   C++: win->SetTitle("Hello");   (wrapper with identical layout) */
```

C++ code can implement and use the same interfaces as pure abstract classes,
because GCC's vtable layout (Itanium C++ ABI) matches the C struct exactly,
**if** these rules hold:
- single inheritance only (`IWindow2 : IWindow : IUnknown`), every method pure virtual;
- **no virtual destructors** in interfaces (Itanium puts two hidden destructor slots in the vtable, which breaks the C layout); lifetime goes through `Release()`;
- the object is always the first parameter in C; there are no overloads, default arguments or exceptions in interfaces;
- fixed-size types only (`int32_t`, `uint64_t`, ...), no `bool`, `enum` or `long` in signatures.

Deliberately left out of COM: the registry, apartments/threading models,
128-bit GUIDs (a 64-bit id is enough), and out-of-process marshalling (only
if the shell ever needs to call objects in another process). C++ users get a
`ComPtr<T>`-style smart pointer to make `AddRef`/`Release` automatic.

**Where this applies:** user-space libraries and the shell. Inside the kernel
the same pattern *may* be used for drivers (`IBlockDevice`, ...), but plain
abstract C++ classes are enough there, since the kernel is always built with
the C++ compiler.

## Memory map (planned)

| Range                                   | Use                                   |
|-----------------------------------------|---------------------------------------|
| `0x0000_0000_0040_0000` and up          | user program image (ELF, ring 3)      |
| `0x0000_1000_0000_0000` (example)       | window client surfaces mapped to app  |
| `0x0000_2000_0000_0000`                 | framebuffer, if the program maps it   |
| below `0x0000_8000_0000_0000`           | user stack, top of lower half         |
| `0xffff_8000_0000_0000` (Limine HHDM)   | direct map of all physical memory     |
| `0xffff_ffff_8000_0000`                 | kernel image (`-mcmodel=kernel`)      |

Each process gets its own lower half. The upper half is the kernel's and is
mapped identically in every address space.

## Roadmap

Each step should boot and show something before you move on.

**Phase 1: kernel base**
1. ✅ GDT with kernel and user segments + TSS (`arch/x86_64/kGdt`).
2. ✅ IDT + exception handlers that panic with a register dump (`arch/x86_64/kIdt`, `kIsr.S`).
3. ✅ Physical frame allocator (`mm/kPmm`), own page tables (`mm/kVmm`: kernel
   W^X, HHDM with 2 MiB pages, MMIO mapping) and kernel heap (`mm/kHeap`, global `new`/`delete`).
   Still open: reclaiming bootloader-reclaimable memory.
4. ✅ PIC through the Local APIC (`arch/x86_64/kIrq`, `kApic`), PIT timer, PS/2 keyboard,
   `console/` text console with a small built-in prompt (a stand-in until the ring 3 shell).

**Phase 2: DOS with ring 3**

5. ✅ FAT16 on a hard disk (PCI, AHCI), or on a RAM disk when started from the CD: `fs/`.
   Programs can write too; a file has either one writer or any number of readers.
6. ✅ ELF loader, system calls through `int 0x80`: `exit`, `read`, `write`,
   `open`, `close`, `sbrk`, `sleep_ms`, `uptime_ms`. Still open: `exec` (needed by the shell).
   `syscall`/`sysret` would be faster and can replace `int 0x80` later inside `libc`.
7. ✅ `user/crt` + `user/libc`; userland build with its own flags and linker script.
8. Shell that runs one program at a time and waits for it to exit.

**Phase 3: multitasking (needed for more than one window)**

9. ✅ Processes with their own address spaces, threads with their own kernel stacks,
   preemptive round-robin scheduler (`proc/kSched`). Kernel code itself is never preempted.
10. ✅ Blocking/waking (`sched::block`/`wake`), `spawn`/`wait`/`kill`, futexes.
    Next: shared memory and messages between processes.

**Phase 4: GUI**

11. ✅ `gfx`: surfaces, lines/rects/circles/ellipses/triangles, gradients, bevels,
    blit, 8x16 Terminus font, off-screen `Bitmap` for double buffering.
    (Done early. It doesn't depend on phases 2-3.)
12. ✅ PS/2 mouse driver, `get_event` system call. The cursor is drawn by the program (see `user/apps/windows`).
13. `gui`: windows, z-order, decorations, drag, focus, compositing of dirty areas.
14. GUI syscalls + per-process message queues + shared client surfaces; `user/libgui`.
15. `win` command: switches from console to desktop. Taskbar, a terminal window
    hosting the shell, and a couple of small apps (clock, notepad, minesweeper-ish).
