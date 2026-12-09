# Learning BinkOS

This document explains **why** the code in BinkOS looks the way it does. It
follows the order in which things happen at boot, so you can read it top to
bottom with the source open next to it.

Each chapter has:
- **Concepts**: the hardware or theory behind it
- **In the code**: where it lives in BinkOS
- **Try it**: small experiments that make the idea concrete
- **Further reading**: where to go deeper

`ARCHITECTURE.md` is the map: where things go and in what order we build them.
This file is the textbook for what has already been built. Add to it as you go.
Writing an explanation down is the best test of whether you understand it.

---

## Contents

0. [The big picture](#0-the-big-picture)
1. [Building: compiler flags, linker script, ISO](#1-building-compiler-flags-linker-script-iso)
2. [Booting: Limine and the entry point](#2-booting-limine-and-the-entry-point)
3. [Virtual memory in five minutes](#3-virtual-memory-in-five-minutes)
4. [The GDT and the TSS](#4-the-gdt-and-the-tss)
5. [Interrupts and exceptions: the IDT](#5-interrupts-and-exceptions-the-idt)
6. [Physical memory: the page frame allocator](#6-physical-memory-the-page-frame-allocator)
7. [The heap: kmalloc and new](#7-the-heap-kmalloc-and-new)
8. [Panics, printf and two classic C bugs](#8-panics-printf-and-two-classic-c-bugs)
9. [Graphics: framebuffer, surfaces and drawing algorithms](#9-graphics-framebuffer-surfaces-and-drawing-algorithms)
10. [Debugging toolkit](#10-debugging-toolkit)
11. [What's next: paging](#11-whats-next-paging)
12. [General reading list](#12-general-reading-list)

---

## 0. The big picture

What happens between pressing the power button and `kernel_main`:

```
 firmware (BIOS or UEFI)
   │  finds a bootable device, loads the bootloader
   ▼
 Limine
   │  reads boot/limine.conf, loads _build/kernel (an ELF file) into memory,
   │  switches the CPU to 64-bit long mode, sets up paging,
   │  answers the "requests" the kernel embedded in its binary
   ▼
 kernel_main_bootstrap()      kernel/boot/entry.cpp      ← ELF entry point
   │  checks Limine's answers, copies them into a BootInfo
   ▼
 kernel_main(BootInfo)        kernel/core/kMain.cpp
      serial → GDT → IDT → physical memory → heap → framebuffer → draw
```

A kernel is a program that runs with **no one underneath it**: no libc, no
`malloc`, no `printf`, no exceptions, no threads, no files. Everything a normal
program takes for granted, the kernel has to build itself, in the right order.
Each step only uses what earlier steps built. That's why the init order in
`kernel_main` matters. You can't use `new` before the heap exists, and you
can't have a heap before the physical memory manager.

---

## 1. Building: compiler flags, linker script, ISO

### Concepts

The kernel is compiled as **freestanding** C++. The compiler must not assume an
operating system exists, because we *are* the operating system. Every flag in
`kernel/Makefile` is there for a reason:

| Flag | Why |
|---|---|
| `-ffreestanding` | No hosted standard library. Only headers like `<stdint.h>`, `<stddef.h>`, `<stdarg.h>` work. |
| `-fno-exceptions -fno-rtti` | C++ exceptions and RTTI need runtime support we don't have. |
| `-fno-stack-protector` | Stack canaries need runtime support (`__stack_chk_fail`). |
| `-mno-red-zone` | **Important.** The x86_64 ABI lets functions use 128 bytes *below* `rsp` without moving `rsp` (the "red zone"). An interrupt pushes its frame right there and would destroy that data. User programs are safe because interrupts switch to a different stack. The kernel isn't. |
| `-mno-sse -mno-sse2 -mno-mmx -mno-80387` | No floating-point/SIMD registers. Otherwise the compiler may use them anywhere (even for `memcpy`), and every interrupt would have to save and restore them. |
| `-mcmodel=kernel` | The kernel lives in the top 2 GiB of the address space (`0xffffffff80000000`+). This model lets the compiler use short 32-bit sign-extended addresses for it. |
| `-fno-PIC -fno-PIE` | The kernel is loaded at a fixed address, so there's no need for position-independent code. |
| `-MMD -MP` | Generate `.d` files that list header dependencies, so editing a header recompiles the files that include it. |

The **linker script** (`kernel/linker.ld`) decides where everything ends up in
memory: `.text` (code), `.rodata` (constants), `.data`/`.bss` (variables). It
also sets the **entry point** (`ENTRY(kernel_main_bootstrap)`), which is the
address Limine jumps to.

### In the code
- `Makefile`: builds the kernel, then lays out `_build/iso_root/` and runs `xorriso` + `limine bios-install` to make a bootable ISO.
- `kernel/Makefile`: compiles every `.c/.cpp/.S` it finds into `_build/obj/kernel/`, then links with `kernel/linker.ld`.
- `kernel/linker.ld`: `. = 0xffffffff80000000;` is where the kernel starts. `.init_array` holds C++ global constructors (see chapter 7).

### Try it
- `nm -n _build/kernel | head -40` lists every function and its address, sorted. Find `kernel_main`.
- `objdump -d _build/kernel | less` disassembles the kernel. Search for `kernel_main`.
- `readelf -l _build/kernel` shows the program headers (`PT_LOAD`). These are what Limine actually loads.

### Further reading
- OSDev wiki: **"Bare Bones"**, **"Linker Scripts"**, **"GCC Cross-Compiler"** (why people use one; we get away with the host GCC for now)
- *System V AMD64 ABI* (search "System V Application Binary Interface AMD64"): calling convention, red zone, stack alignment
- John R. Levine, *Linkers and Loaders* (free online draft): what a linker really does

---

## 2. Booting: Limine and the entry point

### Concepts

Limine uses **requests**. The kernel embeds small structs in its binary, each
starting with a unique magic ID. Limine scans the kernel image for them before
jumping in, and fills in each struct's `response` pointer. So the kernel never
calls the bootloader; it just reads the answers.

The requests are `volatile` so the compiler doesn't assume `response` is still
`NULL` (as written in the source) and optimise the checks away. Limine changed
it behind the compiler's back.

They live in special sections (`.limine_requests`), and the linker script uses
`KEEP(...)` so the linker doesn't throw them away as unused.

**BootInfo** is our own struct. `entry.cpp` copies everything out of Limine's
responses into it, using our own types. After that, the rest of the kernel
never sees a Limine type. If you ever switch to another bootloader (or boot
via UEFI directly), only `entry.cpp` changes.

### In the code
- `kernel/boot/entry.cpp`: the requests (framebuffer, memory map, HHDM), `kernel_main_bootstrap()`
- `kernel/boot/BootInfo.h`: what the kernel gets
- `boot/limine.conf`: Limine's menu: which file to load, which protocol

### Try it
- Set `timeout: 0` in `boot/limine.conf` to skip the 10-second boot menu.
- Print `boot.region_count` and the HHDM offset in `kernel_main`.

### Further reading
- Limine **`PROTOCOL.md`** (in the Limine repository): every request and its response. Read the framebuffer, memory map, HHDM and executable address sections.
- OSDev wiki: **"Limine Bare Bones"**

---

## 3. Virtual memory in five minutes

You need a basic picture of this before the next chapters. The full topic is
the next roadmap step (chapter 11).

### Concepts

Every address your code uses is a **virtual address**. The CPU translates it to
a **physical address** (an actual RAM location) using **page tables**, in
units of 4 KiB **pages**.

```
 virtual address space (what code sees)          physical RAM
 ┌──────────────────────────────┐ 0xffffffffffffffff
 │ kernel image  (-2 GiB)       │──────────────┐
 ├──────────────────────────────┤              │    ┌─────────────┐
 │ ...                          │              └──▶ │ kernel code │
 ├──────────────────────────────┤ 0xffff800000000000 │             │
 │ HHDM: ALL of physical memory │═══════════════════▶│ everything  │
 │       mapped 1:1 + offset    │                    │             │
 ├──────────────────────────────┤                    └─────────────┘
 │  (non-canonical hole)        │
 ├──────────────────────────────┤ 0x00007fffffffffff
 │ lower half: empty for now    │  ← future user programs (ring 3)
 └──────────────────────────────┘ 0
```

Limine set up two important mappings for us:
1. **The kernel image** at `0xffffffff80000000` (that's what the linker script assumes).
2. **The HHDM** ("higher-half direct map"): every physical address `p` is also
   reachable at virtual address `p + hhdm_offset`. That's how the kernel touches
   arbitrary physical memory: `mm::phys_to_virt(phys)` in `kernel/mm/kMemory.h`.

"Higher half" means the kernel lives in the top part of the address space, and
the bottom part is left for user programs. Every process later gets its own
lower half, while the upper half (the kernel) is the same in all of them.

### Further reading
- *Operating Systems: Three Easy Pieces* (OSTEP, free online): chapters **"Address Spaces"**, **"Introduction to Paging"**
- Philipp Oppermann, *Writing an OS in Rust*, post **"Introduction to Paging"**. The language doesn't matter; the explanations and diagrams are excellent.

---

## 4. The GDT and the TSS

### Concepts

**Segmentation** is mostly a leftover from 16- and 32-bit x86. In 64-bit mode
the CPU ignores segment base and limit for code and data. But two things still
matter, and they're why we need a GDT (Global Descriptor Table):

1. **Privilege level.** The code segment in `CS` tells the CPU whether it's
   running in **ring 0** (kernel, can do anything) or **ring 3** (user, can't
   touch hardware or kernel memory). The low 2 bits of `CS` are the current
   privilege level (CPL).
2. **The TSS** (Task State Segment). Despite the name it no longer does task
   switching. In 64-bit mode it's just a table of **stack pointers**:
   - `rsp0`: when an interrupt arrives while running in ring 3, the CPU
     switches to this stack before pushing anything. The CPU can't trust the
     user's stack.
   - `ist[1..7]`: "interrupt stack table". An IDT entry can say "always use
     IST n". We use IST1 for double faults (see chapter 5).

A **selector** (the value you load into a segment register) is
`index * 8 | RPL`. So `0x08` is entry 1 at ring 0, and `0x20 | 3 = 0x23` is
entry 4 at ring 3.

Decoding one descriptor, `0x00AF9A000000FFFF` (kernel code):
```
 access byte 0x9A = 1001 1010
                    │└┤ │└──┴── type 1010: code, execute + read
                    │ │ └────── S=1: code/data (not a system segment)
                    │ └──────── DPL=00: ring 0
                    └────────── P=1: present
 flags nibble 0xA = 1010 → G=1 (4 KiB granularity), L=1 (64-bit code)
```
The user code segment is the same with DPL=3 (`0xFA`).

**Why the order user-data, user-code?** The fast system call instruction
`sysret` (used later) computes the user selectors from a single base value:
SS = base + 8, CS = base + 16. So user data must come right before user code.

**Why the far return trick?** You can't `mov` into `CS`. The only ways to
change it are a far jump, far call, far return or `iret`. `gdt_init` pushes
the new CS and a return address and executes `lretq`, which "returns" to the
next line with the new CS loaded.

### In the code
- `kernel/arch/x86_64/kGdt.h`: selectors, used everywhere else
- `kernel/arch/x86_64/kGdt.cpp`: `gdt_init()` (build table, `lgdt`, reload segments, `ltr`)

### Try it
- In QEMU, the monitor command `info registers` shows `CS=0008` (ours) instead of Limine's `0028` (see chapter 10).
- Change the kernel code DPL to 3 and watch what happens. (It breaks. Working out *why* is the exercise.)

### Further reading
- OSDev wiki: **"GDT Tutorial"**, **"Global Descriptor Table"**, **"Task State Segment"**, **"Segment Selector"**
- Intel SDM Vol. 3A (*System Programming Guide*): chapter "Protected-Mode Memory Management" (segment descriptors) and the "64-bit TSS" section in "Task Management"
- AMD64 Architecture Programmer's Manual Vol. 2 (*System Programming*), "Segmented Virtual Memory". Often easier to read than Intel's.

---

## 5. Interrupts and exceptions: the IDT

### Concepts

An **interrupt** makes the CPU stop what it's doing, save just enough state,
and jump to a handler. There are three sources:
- **Exceptions** (vectors 0–31): the CPU itself complains. Divide by zero = 0,
  invalid opcode = 6, general protection = 13, page fault = 14.
- **Hardware interrupts (IRQs)**: a device wants attention (timer, keyboard).
  We'll put them at vectors 32+ later.
- **Software interrupts**: the `int n` instruction. `int 0x80` will be our
  system call.

The **IDT** (Interrupt Descriptor Table) has 256 entries ("gates"), one per
vector. Each gate holds the handler address, the code segment to use, an IST
index, a type, and a **DPL**. The DPL decides whether ring 3 may trigger this
vector with `int n`, which is what `idt_set_user_callable` changes.

**What the CPU does when an interrupt fires (64-bit mode):**
1. If coming from ring 3: load `rsp` from TSS.rsp0. If the gate has an IST
   index, load that stack instead, always.
2. Align `rsp` down to 16 bytes.
3. Push `SS`, `RSP`, `RFLAGS`, `CS`, `RIP`, and for some exceptions an **error code**.
4. For an "interrupt gate" (ours), clear `IF`, so no further interrupts arrive while handling this one.
5. Jump to the handler.

`iretq` undoes it: it pops `RIP`, `CS`, `RFLAGS`, `RSP`, `SS` and continues
where the code was interrupted.

**Our stack layout** once `isr_common` has saved everything is the
`InterruptFrame` struct:
```
 higher addresses
 ┌──────────────┐
 │ SS           │ ┐
 │ RSP          │ │
 │ RFLAGS       │ │ pushed by the CPU
 │ CS           │ │
 │ RIP          │ ┘
 │ error code   │ ← CPU (some vectors) or our stub (pushq $0)
 │ vector       │ ← our stub (pushq $n)
 │ RAX          │ ┐
 │ RBX ... R14  │ │ pushed by isr_common
 │ R15          │ ┘ ← rsp, passed to isr_dispatch(frame) in rdi
 └──────────────┘
 lower addresses
```
Struct fields go from low to high addresses, so `r15` (pushed last) comes
first in the struct.

**Why 256 tiny stubs?** When the handler runs, nothing tells it *which* vector
fired. So each vector gets its own stub that pushes its number. Some
exceptions (8, 10–14, 17, 21, 29, 30) push an error code and the others
don't, so the stubs push a fake `0` for the others. That way every frame has
the same shape. `kIsr.S` generates all 256 stubs with an assembler loop.

**Faults vs traps.** This is why the breakpoint test can resume:
- A **fault** (e.g. page fault) saves the `RIP` of the *faulting* instruction,
  so after fixing the cause, `iretq` retries it.
- A **trap** (e.g. `int3`) saves the `RIP` of the *next* instruction. In the
  boot log you saw `breakpoint at rip=ffffffff80000d08`. The `int3` itself was
  at `...d07` (it's one byte), so execution continues after it.
- An **abort** (double fault, machine check) can't be resumed.

**Double faults and IST.** If the CPU faults *while trying to deliver* an
exception (for example because the stack is broken), it raises a **double
fault** (#8). If delivering *that* fails too, it's a **triple fault**, and the
CPU resets. On a real machine that's a sudden reboot with no clue why. Giving
#8 its own known-good stack (IST1) means we get a panic message instead.

**Page faults** put the address that was accessed into the `CR2` register,
and the error code says why: bit 0 = protection violation (vs. not present),
bit 1 = write, bit 2 = from user mode, bit 4 = instruction fetch. The panic
dump decodes this.

### In the code
- `kernel/arch/x86_64/kIsr.S`: the 256 stubs, `isr_common`, `isr_stub_table`
- `kernel/arch/x86_64/kIdt.h`: `InterruptFrame`, `idt_set_handler`
- `kernel/arch/x86_64/kIdt.cpp`: `idt_init` (fill gates, `lidt`), `isr_dispatch`, `dump_and_panic`
- `kernel/core/kMain.cpp`: `on_breakpoint` is an example handler

### Try it
- Add `volatile int z = 0; int x = 1 / z;` after `idt_init()` → exception 0.
- Add `*(volatile uint64_t*)0x1234 = 1;` → page fault with `CR2=1234`. Look up the faulting RIP with `addr2line` (chapter 10).
- Add `__asm__ volatile("ud2");` → invalid opcode (6).
- In the `on_breakpoint` handler, change `f->rax`, then read `rax` back after the `int3` with inline asm. That shows how a handler can return values, which is how syscalls will work.

### Further reading
- OSDev wiki: **"Interrupts"**, **"Interrupt Descriptor Table"**, **"Exceptions"**, **"Interrupt Service Routines"**
- Intel SDM Vol. 3A: chapter **"Interrupt and Exception Handling"**. The exception reference at the end (one page per vector) is very useful.
- Philipp Oppermann: **"CPU Exceptions"** and **"Double Faults"** posts

---

## 6. Physical memory: the page frame allocator

### Concepts

Physical RAM isn't one clean block. The firmware reports a **memory map**: a
list of ranges with types. Your boot log prints it. Only `usable` ranges are
free for us. Others hold the firmware, ACPI tables, the framebuffer, or our
own kernel image. "Bootloader reclaimable" holds Limine's data (including the
stack we're running on!) and can be reused once we stop depending on it.

The **PMM** (physical memory manager) hands out memory in **frames**: 4 KiB
blocks of physical memory, matching the page size. It only answers "give me a
free frame" and "this frame is free again". It knows nothing about virtual
addresses or `malloc`-sized pieces.

**Bitmap design:** one bit per frame, 1 = used.
- 512 MiB RAM → 131 072 frames → 131 072 bits = **16 KiB** bitmap (matches the log).
- Chicken-and-egg problem: where do we store the bitmap before we have an
  allocator? In the first usable region big enough, and then we mark those
  frames as used.
- Frame 0 is reserved so that the address `0` can mean "allocation failed".
- Finding a free frame: skip 64-bit words that are all ones (`~0`), then
  `__builtin_ctzll(~word)` ("count trailing zeros") finds the first 0 bit in
  one instruction.

**Trade-offs** (worth knowing; alternatives you may meet):
| Design | Alloc one page | Contiguous runs | Memory overhead |
|---|---|---|---|
| Bitmap (ours) | scan, fast in practice | possible (scan) | 1 bit/page |
| Free-list stack | O(1) | hard | none (stored in free pages) |
| Buddy allocator (Linux) | O(log n) | yes, power-of-2 sizes | small |

### In the code
- `kernel/mm/kMemory.h`: page size, `phys_to_virt`, `align_up`/`align_down`
- `kernel/mm/kPmm.cpp`: `pmm_init` (the 4 commented steps), `pmm_alloc_page`, `pmm_alloc_pages`, `pmm_free_pages`

### Try it
- Allocate a page, write to it through `phys_to_virt`, free it, and allocate again. Do you get the same frame back? Why? (Look at `g_hint`.)
- Run QEMU with `-m 128M` and `-m 2G` and compare the memory map and bitmap size.
- Free a page twice and read the panic.

### Further reading
- OSDev wiki: **"Detecting Memory (x86)"**, **"Page Frame Allocation"**, **"Memory Map (x86)"**
- OSTEP: **"Free-Space Management"**
- Linux: search "Linux buddy allocator" for the classic design

---

## 7. The heap: kmalloc and new

### Concepts

Frames are 4 KiB, but most objects are 16 to 200 bytes. The **heap** cuts big
chunks into small pieces of any size, and takes the pieces back.

**Our design: a first-fit free list with block headers.**

```
 arena (contiguous frames from the PMM, accessed through the HHDM)
 ┌────────┬────────────┬────────┬──────────────────┬────────┬──────┐
 │ header │  payload   │ header │     payload      │ header │ ...  │
 │ used   │  (yours)   │ free   │                  │ used   │      │
 └────────┴────────────┴────────┴──────────────────┴────────┴──────┘
     ▲ magic, free flag, size, next, prev        (32 bytes)
```
- **kmalloc(n)**: round `n` up to 16 (alignment), walk the list for the first
  free block that's big enough ("first fit"). If it's much bigger, **split**
  it: the end becomes a new free block. If nothing fits, **grow**: ask the PMM
  for a new arena (at least 64 KiB).
- **kfree(p)**: the header sits right before `p`. Mark it free, then
  **coalesce** (merge) it with its neighbours if they're free too and
  physically adjacent. Without merging, memory ends up chopped into tiny
  unusable pieces. That's called **fragmentation**.
- **magic**: a known number in every header. If it's wrong at `kfree`, the
  pointer is bogus or something overwrote the header (a buffer overflow in the
  block before it). Better to panic right there than corrupt memory silently.

**How `new` gets here.** `new Framebuffer(...)` compiles to two steps:
`operator new(sizeof(Framebuffer))` to get memory, then the constructor on
that memory. We provide `operator new`, and it calls `kmalloc`
(`lib/kCxxRuntime.cpp`). `delete` calls the destructor, then `operator delete`
→ `kfree`.

**Global constructors.** A global object like `Foo g_foo(42);` needs its
constructor to run before `kernel_main`. Normally libc does that. We do it in
`entry.cpp` by calling every function pointer the compiler put in the
`.init_array` section.

**`memset`/`memcpy` must exist.** Even if you never call them, GCC emits calls
to them for struct copies and zeroing. `lib/kString.cpp` implements them with
`rep movsb`/`rep stosb`. That's also so GCC can't "optimise" a hand-written
copy loop into... a call to `memcpy` itself, which would recurse forever.

**Not safe in interrupts (yet).** If an interrupt handler called `kmalloc`
while the main code was in the middle of `kmalloc`, the list would be half
updated and things would break. Later the heap needs a lock, or interrupts
disabled while it works.

### In the code
- `kernel/mm/kHeap.h/.cpp`: `kmalloc`, `kfree`, `krealloc`, `kcalloc`, `heap_stats`
- `kernel/lib/kCxxRuntime.cpp`: `operator new/delete`, `__cxa_pure_virtual`, `atexit`
- `kernel/lib/kString.cpp`: `mem*` functions
- `kernel/core/kMain.cpp`: `heap_self_test()`, which shows the API in use

### Try it
- Print `heap_stats()` after every step of `heap_self_test` and watch blocks split and merge.
- Write 1 byte past the end of a `kmalloc(16)` block, then free the *next* block. What happens and why?
- Change first-fit to "best-fit" (the smallest block that fits). Is it better? (Read the Wilson paper below before deciding.)

### Further reading
- OSTEP: **"Free-Space Management"** (the core ideas, with pictures)
- Wilson, Johnstone, Neely, Boles: *Dynamic Storage Allocation: A Survey and Critical Review* (1995). The classic paper; long, but chapters 1–3 are very readable.
- Jeff Bonwick: *The Slab Allocator: An Object-Caching Kernel Memory Allocator* (1994). The design most kernels use for fixed-size objects.
- OSDev wiki: **"Memory Allocation"**, **"C++"** (kernel C++ runtime requirements)

---

## 8. Panics, printf and two classic C bugs

Two real bugs fixed in this codebase. Both are worth understanding, because
you'll meet them again.

### Bug 1: passing a `va_list` to a `...` function
```cpp
void kPanic(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    printer.print(fmt, ap);      // WRONG: print(const char*, ...)
}
```
`print` expects the *individual* arguments, but receives one opaque
`va_list` object. It reads garbage. The fix is the standard C pattern: every
variadic function gets a `v`-version that takes a `va_list` (`printf` →
`vprintf`). The `...` function just wraps it. See `SerialPrinter::print` /
`vprint` in `lib/kStdIO.cpp`.

### Bug 2: stringifying a condition into a format string
```cpp
#define KERNEL_PANIC_ON(cond, msg) ... kPanic("[" #cond "]: " msg)
KERNEL_PANIC_ON(addr % 16 != 0, "misaligned");
// format string becomes "[addr % 16 != 0]: misaligned"
//                              ^^^ "% 1" is parsed as a format specifier!
```
The fix: never put arbitrary text *into* a format string. Pass it as an
argument instead: `kPanic("[%s]: " msg, #cond)`. See `core/kPanic.h`. The
`format(printf, 1, 2)` attribute on `kPanic` is what made GCC warn about it.
Keep that attribute on every printf-like function.

### Further reading
- `man 3 stdarg` and `man 3 vprintf`
- GCC manual: "Common Function Attributes" → `format`

---

## 9. Graphics: framebuffer, surfaces and drawing algorithms

### Concepts

**Linear framebuffer.** The screen is a block of memory. Pixel `(x, y)` is at
`base + y * pitch + x * bytes_per_pixel`. Note **pitch** (also called
*stride*): the bytes per row. It can be *larger* than `width * 4`, because the
hardware may pad rows. Always step rows by `pitch`, never by `width`.

**Pixel format.** "32 bpp" doesn't say where red is. Limine reports each
channel's size and shift (`R 8@16 G 8@8 B 8@0` in your log = `0x00RRGGBB`).
`Surface::pack(Color)` builds the pixel from the format, so the same drawing
code works on hardware with a different order (e.g. BGR).

**Surface vs Bitmap.** A `Surface` is a *view*: pointer, size, pitch, format.
It doesn't own memory, so the screen, a back buffer and (later) a window
buffer are all just surfaces. A `Bitmap` owns its pixels on the heap.

**Double buffering.** Draw everything into an off-screen bitmap, then copy it
to the screen in one go:
- You never see half-drawn frames (no flicker).
- Framebuffer memory is often **slow to read** (it's set up for fast writes),
  so blending or reading pixels back should happen in normal RAM.

**Clipping.** Every operation is cut to a `clip` rectangle. That prevents
writing outside the surface (memory corruption!), and it's how a window will
later be prevented from drawing outside its own area.

**Bresenham's line algorithm** (`draw_line`). Drawing a line on a pixel grid
with integers only. Walk along the line one pixel at a time, keeping an
**error term**: how far the true line is from the pixel we're on. When the
error passes a threshold, step in the other direction too. No division and no
floating point, which matters because the kernel has no FPU enabled.

**Midpoint ellipse** (`ellipse`). Same idea for curves: at each step there are
two candidate pixels. Evaluate the ellipse equation at the *midpoint* between
them. The sign says whether it lies inside or outside the ellipse, which picks
the pixel. Only one octant (one eighth) is computed; symmetry gives the rest
(`emit` plots 4 points, or 2 spans when filling). There are two regions
because the "main" stepping direction changes where the slope passes −1.

**Scanline triangle fill** (`fill_triangle`). Sort the 3 corners by y. For
each row, compute where the left and right edges cross it, and fill between.
The long edge (top → bottom) is one side. The other side switches from the
top→middle edge to the middle→bottom edge halfway down.

**Bitmap fonts.** Each character is a small grid of bits: Terminus 8x16 is 16
bytes per glyph, one byte per row, most significant bit = leftmost pixel.
`tools/psf2cpp.py` converts a Linux console font (PSF format) into a C++
array, using the font's Unicode table to put glyphs in Latin-1 order.

### In the code
- `kernel/drivers/video/kFramebuffer.*`: `PixelFormat`, `Framebuffer` (describes, doesn't draw)
- `kernel/gfx/kColor.h`, `kRect.h`, `kSurface.h`: the basic types
- `kernel/gfx/kGraphics.cpp`: read `span` → `fill_rect` → `draw_line` → `ellipse` → `fill_triangle` → `blit` → `glyph`
- `kernel/gfx/kFont.h`, `gfx/fonts/`: the font
- `kernel/core/kMain.cpp`: `draw_demo()`

### Try it
- Draw directly to `Surface::wrap(fb)` instead of the back buffer. Do you see it build up?
- Call `g.set_clip()` with a small rect before `draw_demo` draws everything, and watch it get cut.
- Draw a line with Bresenham on paper (from (0,0) to (7,3)), tracking the error term by hand. It clicks after one try.
- Generate a different font: `tools/psf2cpp.py /usr/share/consolefonts/Lat15-TerminusBold16.psf.gz g_font_terminus16 > kernel/gfx/fonts/kFontTerminus16.cpp`

### Further reading
- Wikipedia: **"Bresenham's line algorithm"**, **"Midpoint circle algorithm"**
- OSDev wiki: **"Drawing In a Linear Framebuffer"**, **"PC Screen Font"** (the PSF format)
- Foley, van Dam et al., *Computer Graphics: Principles and Practice*: scan conversion chapters (lines, circles, ellipses, polygon fill)
- Michael Abrash, *Graphics Programming Black Book* (free online): fast 2D drawing, old but full of insight

---

## 10. Debugging toolkit

A kernel can't use a normal debugger out of the box, and a bug often looks
like "nothing happens" or "it reboots". These are the tools that work:

| Tool | Command | When |
|---|---|---|
| Serial log | QEMU `-serial stdio`, then `SerialPrinter p; p.print(...)` | Always your first tool. |
| Interrupt log | QEMU `-d int -no-reboot -D qemu.log` | "It reboots" = triple fault. The log shows every exception before it. Look for `v=0e` (page fault) etc. |
| Monitor | QEMU `-monitor stdio`, then `info registers`, `x /10i $pc`, `screendump shot.png -f png` | "It hangs". Where is RIP? Which GDT/IDT is loaded? |
| Symbols | `addr2line -e _build/kernel ffffffff80000d9f` | Turns a RIP from a panic dump into file:line. |
| Disassembly | `objdump -d _build/kernel` / `nm -n _build/kernel` | What is at this address? |
| GDB | QEMU `-s -S`, then `gdb _build/kernel` → `target remote :1234` → `break kernel_main` → `continue` | Step through code, inspect variables. |

**A lesson from building this:** once, the kernel "hung" after printing the
banner. The QEMU monitor showed `CS=0028`, which is Limine's GDT, not ours,
and a RIP that landed in the *middle* of an instruction in our binary. So the
code running wasn't the code we'd just built. The ISO was stale because of a
Makefile bug. **When the evidence doesn't make sense, check that you're
running what you think you're running.**

### Further reading
- QEMU documentation: "QEMU Monitor", "GDB usage"
- OSDev wiki: **"Kernel Debugging"**, **"QEMU"**, **"Serial Ports"**

---

## 11. What's next: paging

The next roadmap step is our **own page tables**. Read these before we start:

- How x86_64 4-level paging works: PML4 → PDPT → PD → PT → 4 KiB page, and how
  a 48-bit virtual address is split into 4 × 9-bit indices + a 12-bit offset.
- Page table entry flags: Present, Writable, **User** (what makes ring 3
  possible), No-Execute, cache control (needed later for device memory).
- `CR3` (points to the top table) and the TLB (the CPU's cache of
  translations; `invlpg` evicts one entry).

Reading:
- Philipp Oppermann: **"Introduction to Paging"** and **"Paging Implementation"**
- OSTEP: **"Paging: Faster Translations (TLBs)"**, **"Paging: Smaller Tables"**
- OSDev wiki: **"Paging"**, **"Page Tables"**
- Intel SDM Vol. 3A: chapter **"Paging"**, section on 4-level paging

---

## 12. General reading list

The main references, roughly in order of usefulness for this project:

1. **OSDev wiki** (wiki.osdev.org). The first place to look for any topic. Quality varies; cross-check with the manuals.
2. **OSTEP**, *Operating Systems: Three Easy Pieces*, Remzi & Andrea Arpaci-Dusseau, free at ostep.org. The best general OS textbook: virtualization (CPU, memory), concurrency, persistence (files, disks).
3. **xv6 book**, *xv6: a simple, Unix-like teaching operating system* (MIT 6.1810), free. A complete small OS explained line by line. The RISC-V version is current; the concepts carry over directly.
4. **Philipp Oppermann, *Writing an OS in Rust*** (os.phil-opp.com). Excellent explanations of interrupts, paging and heap allocation for x86_64.
5. **Intel 64 and IA-32 Architectures Software Developer's Manual, Vol. 3A/3B**, the authoritative source for everything CPU-related. Use it as a reference, not cover-to-cover reading.
6. **AMD64 Architecture Programmer's Manual, Vol. 2**, the same material, often explained more clearly.
7. **Limine `PROTOCOL.md`**: our bootloader's interface.
8. **System V AMD64 ABI**: calling convention, which registers are saved by whom, stack alignment.
