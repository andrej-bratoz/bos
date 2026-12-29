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

**Coming from Windows application development?** Read
[chapter 16](#16-windows--binkos-a-rosetta-stone) first. It maps the Win32
concepts you know (`VirtualAlloc`, access violations, `GetMessage`, IRQLs) to
the mechanisms underneath them, and to where they live in BinkOS.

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
11. [Hardware interrupts: the 8259 PIC](#11-hardware-interrupts-the-8259-pic)
12. [Paging: our own page tables](#12-paging-our-own-page-tables)
13. [Timer, keyboard and console](#13-timer-keyboard-and-console)
14. [Programs: disk, ELF and ring 3](#14-programs-disk-elf-and-ring-3)
15. [Processes and threads](#15-processes-and-threads)
16. [Windows ↔ BinkOS: a Rosetta stone](#16-windows--binkos-a-rosetta-stone)
17. [General reading list](#17-general-reading-list)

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
      serial → GDT → IDT → PIC → physical memory → page tables → Local APIC
      → heap → framebuffer → timer → keyboard and mouse → console
      → system calls, processes → disks and filesystems → the prompt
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
- `kernel/boot/entry.cpp`: the requests (framebuffer, memory map, HHDM, where the kernel was loaded, and modules: the disk image when booting from CD), `kernel_main_bootstrap()`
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
chapter 12.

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
 │ lower half: the program      │  ← each process has its own (ring 3)
 └──────────────────────────────┘ 0
```

Limine set up two important mappings for us:
1. **The kernel image** at `0xffffffff80000000` (that's what the linker script assumes).
2. **The HHDM** ("higher-half direct map"): every physical address `p` is also
   reachable at virtual address `p + hhdm_offset`. That's how the kernel touches
   arbitrary physical memory: `mm::phys_to_virt(phys)` in `kernel/mm/kMemory.h`.

"Higher half" means the kernel lives in the top part of the address space, and
the bottom part is left for user programs. Every process gets its own lower
half, while the upper half (the kernel) is the same in all of them (chapter 15).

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
`sysret` computes the user selectors from a single base value: SS = base + 8,
CS = base + 16. So user data must come right before user code. BinkOS uses
`int 0x80` for now, but the order is ready for a switch to `syscall`/`sysret`.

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
  The PIC's are at vectors 32-47, message-signalled ones (MSI) at 48-63.
- **Software interrupts**: the `int n` instruction. `int 0x80` is our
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
- A **trap** (e.g. `int3`) saves the `RIP` of the *next* instruction. The boot
  log shows `IDT: breakpoint at rip=...`: that address is one past the `int3`
  (it's one byte long), so execution continues after it.
- An **abort** (double fault, machine check) can't be resumed.

**Double faults and IST.** If the CPU faults *while trying to deliver* an
exception (for example because the stack is broken), it raises a **double
fault** (#8). If delivering *that* fails too, it's a **triple fault**, and the
CPU resets. On a real machine that's a sudden reboot with no clue why. Giving
#8 its own known-good stack (IST1) means we get a panic message instead.

**Page faults** put the address that was accessed into the `CR2` register,
and the error code says why: bit 0 = protection violation (vs. not present),
bit 1 = write, bit 2 = from user mode, bit 4 = instruction fetch. The panic
dump decodes this. Not every page fault is fatal: one in ring 3 ends only that
program, and one inside a copy from or to a program's memory makes the copy
fail (chapter 14). If `CR2` is in the guard below a kernel stack, the dump says
"Kernel stack overflow" (chapter 15).

### In the code
- `kernel/arch/x86_64/kIsr.S`: the 256 stubs, `isr_common`, `isr_stub_table`
- `kernel/arch/x86_64/kIdt.h`: `InterruptFrame`, `idt_set_handler`
- `kernel/arch/x86_64/kIdt.cpp`: `idt_init` (fill gates, `lidt`), `isr_dispatch`, `dump_and_panic`
- `kernel/core/kMain.cpp`: `on_breakpoint` is an example handler

### Try it
- Add `volatile int z = 0; int x = 1 / z;` after `idt_init()` → exception 0.
- Add `*(volatile uint64_t*)0x1234 = 1;` → page fault with `CR2=1234`. Look up the faulting RIP with `addr2line` (chapter 10).
- Add `__asm__ volatile("ud2");` → invalid opcode (6).
- In the `on_breakpoint` handler, change `f->rax`, then read `rax` back after the `int3` with inline asm. That shows how a handler can return values, which is how system calls work.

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
stack the kernel boots on) and could be reused once nothing depends on it any
more; BinkOS doesn't reclaim it yet.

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
to them for struct copies and zeroing. `common/base/cstring.c` implements them with
`rep movsb`/`rep stosb`. That's also so GCC can't "optimise" a hand-written
copy loop into... a call to `memcpy` itself, which would recurse forever.

**Not safe in interrupts.** If an interrupt handler called `kmalloc` while the
main code was in the middle of `kmalloc`, the list would be half updated and
things would break. So interrupt handlers never allocate. Threads don't get in
each other's way either: kernel code is only switched away from where it blocks
(chapter 15), and the heap never blocks.

### In the code
- `kernel/mm/kHeap.h/.cpp`: `kmalloc`, `kfree`, `krealloc`, `kcalloc`, `heap_stats`
- `kernel/lib/kCxxRuntime.cpp`: `operator new/delete`, `__cxa_pure_virtual`, `atexit`
- `common/base/cstring.c`: `mem*` functions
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
floating point, which matters because the kernel is compiled without it
(`-mno-sse`, chapter 1). Programs may use floating point: the kernel switches the
FPU registers with the thread.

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

**Bitmap fonts.** Each character is a small grid of bits: the console font, 8x16 and
made from Terminus, is 16 bytes per glyph, one byte per row, most significant bit =
leftmost pixel.
`tools/psf2cpp.py` converts Linux console fonts (PSF format) into a C++
array, using each font's Unicode table. The first 256 glyphs are U+0000-U+00FF
(Latin-1), so those are found by their number; the rest (`č`, `€`, `…`) follow
with a sorted list of their codes, searched by `Font::find`. No single Terminus
console font has every European letter, so it takes glyphs from several.

**Text is UTF-8**: one byte for ASCII, two for `é` or `č`, three for `€`.
`draw_text` decodes it (`common/base/utf8.c`) into code points, one glyph each.

### In the code
- `kernel/drivers/video/kFramebuffer.*`: `Framebuffer` (describes, doesn't draw)
- `common/gfx/`: shared by the kernel and programs, compiled once for each
- `common/gfx/Color.h`, `Rect.h`, `PixelFormat.h`, `Surface.h`: the basic types
- `common/gfx/Graphics.cpp`: read `span` → `fill_rect` → `draw_line` → `ellipse` → `fill_triangle` → `blit` → `glyph`
- `common/gfx/Font.h`, `common/gfx/fonts/`: the font
- `kernel/gfx/kDemo.cpp`: `draw_demo()` (type `demo` at the prompt)

### Try it
- Draw directly to `fb.surface()` instead of the back buffer. Do you see it build up?
- Call `g.set_clip()` with a small rect before `draw_demo` draws everything, and watch it get cut.
- Draw a line with Bresenham on paper (from (0,0) to (7,3)), tracking the error term by hand. It clicks after one try.
- Generate a bold font: `tools/psf2cpp.py g_font_console16 /usr/share/consolefonts/{Lat15,Uni2,Vietnamese}-TerminusBold16.psf.gz > common/gfx/fonts/FontConsole16.cpp`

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

## 11. Hardware interrupts: the 8259 PIC

### Concepts

Exceptions come from the CPU itself. **Hardware interrupts (IRQs)** come from
devices: the timer, the keyboard, later the mouse and the disk. A device can't
talk to the CPU directly; an **interrupt controller** sits in between:

```
 timer    ── IRQ 0 ─┐
 keyboard ── IRQ 1 ─┤   ┌────────────┐            ┌────────────┐          ┌─────┐
 ...                ├──▶│ 8259 PIC   │── INTR ───▶│ Local APIC │─────────▶│ CPU │ → IDT vector 32+n
 mouse    ── IRQ 12─┘   │ (2 chips)  │            │  LINT0     │          └─────┘
                        └────────────┘            └────────────┘
                                                        ▲
 SATA (AHCI) ── MSI: a memory write to 0xFEE00000 ──────┘     → IDT vector 48+
                              ▲  EOI ("done") from the handler
```

**The 8259 PIC** is two chips from 1976 that are still emulated in every PC:
a *master* (IRQ 0–7) and a *slave* (IRQ 8–15), chained through master IRQ 2.
You program them with `outb` on ports `0x20/0x21` (master) and `0xA0/0xA1`
(slave).

**Remapping.** At power-on the master delivers IRQ 0–7 as vectors 8–15. In
real mode that was fine, but in protected and long mode, vectors 0–31 are CPU
exceptions. So the first timer tick would look like a *double fault*. The
initialisation sequence (four "ICW" commands) moves the IRQs to vectors
32–47:
1. **ICW1**: "start initialising, ICW4 will follow"
2. **ICW2**: the vector offset (32 for the master, 40 for the slave). *This is the remap.*
3. **ICW3**: how the chips are chained (master: bit mask "slave on line 2"; slave: number "I'm on line 2")
4. **ICW4**: 8086 mode

Old chips need a short pause between commands. `io_wait()` writes to the unused
port `0x80`, which takes about 1 µs.

**Masking.** Each chip has an 8-bit mask register; bit n set = IRQ n is
ignored. We mask everything at init, and each driver unmasks its own IRQ once
its handler is installed. Unmasking a slave IRQ must also unmask IRQ 2, the
line the slave's signal travels through.

**EOI (End Of Interrupt).** The PIC won't deliver an IRQ again (or any
lower-priority one) until the handler sends `0x20` to the command port. Slave
IRQs need an EOI to *both* chips. Forgetting EOI is the classic bug: exactly
one keypress works, then nothing.

**`sti` / `cli` and `hlt`.** The `IF` flag in `RFLAGS` decides whether the CPU
accepts hardware interrupts at all. `sti` sets it, `cli` clears it. We only run
`sti` once the IDT is loaded and the PIC is remapped and masked. After that,
an interrupt can arrive between *any* two instructions. `hlt` sleeps until the
next interrupt, so `for (;;) hlt;` is the idle loop of almost every kernel.
(`cli; hlt` stops forever, because nothing can wake it.)

**The Local APIC is in the way.** Modern CPUs have a *Local APIC* in each
core, and the PIC's output reaches the CPU through the APIC's `LINT0` input,
configured as `ExtINT` ("pass the PIC through"). We found out the hard way
that **Limine masks LINT0** (and every I/O APIC pin), so the kernel starts
with no hardware interrupts at all. QEMU's monitor showed it:
```
(qemu) info lapic
LVT0  0x00018700 active-hi level masked  ExtINT (vec 0)
```
Unmasking it means writing an APIC register, and those are *memory-mapped* at
physical `0xFEE00000`. That's device memory, not RAM, so it isn't in Limine's
HHDM and would page fault. So receiving any hardware interrupt needs our own
page tables first (chapter 12).

**PIC vs APIC.** The APIC (Local APIC per core + I/O APIC in the chipset) is
the modern replacement: needed for multiple cores and for PCI devices' MSI
interrupts. It's configured through memory-mapped registers and ACPI tables.
BinkOS keeps the PIC for the legacy devices (timer, keyboard, mouse), because
it's simpler. **MSI** already goes straight to the Local APIC: a PCI device
raises an interrupt by writing a vector number to an address in `0xFEE00000`
(`arch::msi_allocate`, `pci::enable_msi`), and the handler acknowledges it with
the APIC's EOI register instead of the PIC's. The disk interrupts that way
(chapter 14). There is no I/O APIC driver yet.

### In the code
- `kernel/arch/x86_64/io.h`: `io_wait()`
- `kernel/arch/x86_64/kPic.h/.cpp`: `pic_init` (the ICW sequence), `pic_mask`, `pic_unmask`, `pic_send_eoi`, `pic_get_mask`
- `kernel/core/kMain.cpp`: `pic_init()` and `sti`

### Try it
- The boot log prints `mask ffff`: all 16 IRQs masked. Unmask one and print the mask again.
- Run QEMU with `-d int -D qemu.log`. After our `int3` (`v=03`), you should see only timer ticks (`v=20`) and key presses (`v=21`).
- In the QEMU monitor: `info pic` and `info lapic`. `LVT0` is unmasked now. The boot log shows its value before and after.
- Comment out `irq_init()`, so IRQs have no handler. The timer tick should panic as `exception 32: Unhandled interrupt`. Vector 32 proves the remap worked; vector 8 would mean it didn't.

### Further reading
- OSDev wiki: **"8259 PIC"** (the ICW sequence, spurious IRQs), **"Interrupts"**, **"APIC"**, **"IOAPIC"**
- Intel 8259A datasheet (search "8259A Programmable Interrupt Controller datasheet")
- Intel SDM Vol. 3A: chapter **"Advanced Programmable Interrupt Controller (APIC)"**, section on the local vector table (LVT)
- Limine `PROTOCOL.md`: the machine state at entry (what Limine leaves masked)

---

## 12. Paging: our own page tables

### Concepts

**The walk.** On every memory access the CPU translates the virtual address
by walking four tables. `CR3` holds the physical address of the top one. Each
table is one 4 KiB page with 512 entries of 8 bytes. A 48-bit virtual address
is split into four 9-bit indices (9 bits = 0..511) and a 12-bit offset into
the final 4 KiB page:

```
 virtual address 0xffffffff80001840   (somewhere in the kernel's code)

  63      48 47   39 38   30 29   21 20   12 11        0
 ┌──────────┬───────┬───────┬───────┬───────┬───────────┐
 │ sign ext │  511  │  510  │   0   │   1   │   0x840   │
 └──────────┴───┬───┴───┬───┴───┬───┴───┬───┴─────┬─────┘
                │       │       │       │         │
 CR3 ──▶ PML4[511] ─▶ PDPT[510] ─▶ PD[0] ─▶ PT[1] ─▶ frame + 0x840
```
Bits 48–63 must be copies of bit 47 (**canonical** addresses). That's why
there's a huge hole between the lower half (`0x00007fff...`) and the higher
half (`0xffff8000...`). Using an address in the hole is a #GP, not a page fault.

**An entry** holds the physical address of the next table (or, at the last
level, of the page) in bits 12–51, plus flags. See `arch/x86_64/kPaging.h`:
- **Present**: if 0, any access is a page fault (`CR2` = the address).
- **Writable**, **User**: the CPU **ANDs** these over all four levels. A page is
  writable only if *every* level allows it. So intermediate entries are
  created permissive (`Writable`, plus `User` when mapping user pages), and
  the last level decides.
- **No-Execute** (bit 63): the CPU **ORs** it. Any level can forbid execution.
  It only works after setting `EFER.NXE`; without that, bit 63 is a *reserved*
  bit and using it causes a page fault.
- **Cache Disable / Write-Through**: for device memory (see MMIO below).
- **Huge** (bit 7): in a PD entry it means "this entry *is* a 2 MiB page" and
  the walk stops one level early. In a PDPT entry it means a 1 GiB page.

**Huge pages pay off.** 512 MiB of RAM mapped with 4 KiB pages needs 256 page
tables (1 MiB). With 2 MiB pages it needs one PD per GiB. Our whole setup
takes **about 48 KiB** of tables (the boot log prints the number). Big pages also mean fewer TLB entries. `vmm_map`
uses a 2 MiB page whenever the virtual address, physical address and
remaining length all line up, and falls back to 4 KiB pages otherwise.

**The TLB.** Walking four tables on every access would be slow, so the CPU
caches translations in the **TLB** (Translation Lookaside Buffer). The catch:
when you *change* an entry, the CPU may keep using the old cached translation.
`invlpg addr` evicts one address. Writing `CR3` flushes everything (except
pages marked Global). Forgetting `invlpg` after an unmap gives bugs that
appear and disappear randomly.

**Switching without crashing.** Writing `CR3` changes the meaning of every
address at once, including the address of the very next instruction and of
the stack. It works because our new tables map the kernel image and the HHDM
(where the stack and the page tables live) at **exactly the same virtual
addresses** as Limine's tables did. Execution continues on the next
instruction as if nothing happened. Forget one region (try leaving out
`BootloaderReclaimable`, where the stack lives) and you get a fault right after
the switch. A fault on the stack is a double fault, which IST1 lets us survive
and print.

**W^X: write xor execute.** `vmm_init` maps the kernel image section by
section, using symbols from `linker.ld`:

| Section | Permissions | Why |
|---|---|---|
| `.text` | read + execute | code may run but can't be modified |
| `.rodata` | read only | constants can't be overwritten by a stray pointer |
| `.data` / `.bss` | read + write, no execute | variables can't be run as code |

No page is both writable and executable. That stops a whole class of bugs
(and later, attacks). `CR0.WP` makes the kernel obey read-only pages too.
Without it, ring 0 ignores the Writable bit.

**The HHDM, rebuilt.** We map every RAM-like region from the memory map at
`phys + hhdm_offset`: usable, bootloader-reclaimable, kernel, ACPI and the
framebuffer. Reserved ranges stay unmapped. The kernel's own **lower half
stays completely empty**, so a null pointer faults instead of quietly reading
physical address 0. (Programs get their lower halves in chapter 14.)

**MMIO: memory-mapped I/O.** Some devices are controlled by reading and
writing special addresses instead of `inb`/`outb` ports. The Local APIC's
registers are at physical `0xFEE00000`. That's not RAM: each read or write goes
straight to the device. So:
- it needs a mapping (`vmm_map_mmio`), and it isn't in the HHDM by default because it isn't in the memory map as RAM;
- it must be **uncached** (`Cache Disable` + `Write-Through`), otherwise the CPU could serve a read from its cache or delay a write;
- pointers to it must be **`volatile`**, otherwise the *compiler* could do the same.

Since the page tables exist now, `lapic_enable_pic` can read the APIC's `LVT0`
register. It first prints the old value, `00018700` (masked), the same value `info lapic`
showed in chapter 11.

**Address spaces.** Each process has its own PML4 (`vmm_create_space`). Its
lower half is the program's; its upper half is a copy of the kernel's 256
upper entries. Those point to the *same* lower-level tables, so whatever is
mapped below them later shows up in every address space. Only a brand new
upper entry wouldn't, so `walk` panics instead of making one once spaces have
been copied, and `vmm_init` makes the one for kernel stacks up front.

**Borrowed pages.** Tearing down a process frees every frame mapped in its
lower half, except those whose entry has bit 9 set (`kPteBorrowed`, one of the
bits the CPU leaves to the OS): device memory like the framebuffer, which
belongs to someone else.

**What's still missing:**
- **Freeing page tables** when a range is unmapped.
- **Write-combining** for the framebuffer (needs the PAT, Page Attribute Table). Today it uses the default caching, which is correct but slower on real hardware.
- **Reclaiming** bootloader memory (Limine's old page tables, our boot stack).

### In the code
- `kernel/arch/x86_64/kPaging.h`: entry bits, `table_index()`
- `kernel/arch/x86_64/kCpu.h`: `read_cr3`/`write_cr3`, `invlpg`, `rdmsr`/`wrmsr`, `cpuid`
- `kernel/mm/kVmm.h/.cpp`: `walk` (the core), `vmm_map`, `vmm_unmap`, `vmm_translate`, `vmm_map_mmio`, address spaces, kernel stacks, `vmm_init` (the six numbered steps)
- `kernel/linker.ld`: `__text_start`, `__rodata_start`, `__data_start`, ...
- `kernel/core/kMain.cpp`: `vmm_init(boot)`; the Local APIC access is in `kernel/arch/x86_64/kApic.cpp`

### Try it
Each of these should end in a page fault panic. Read the error code bits
(chapter 5) and `CR2`:

| Add before `heap_init()` | Expected |
|---|---|
| `*(volatile char*)"hello" = 1;` | error `0x3` (present + write): `.rodata` is read-only |
| `*(volatile int*)nullptr;` | error `0x0` (not present), `CR2=0`: the kernel's lower half is empty |
| `static uint8_t c[16] = {0xC3}; ((void(*)())c)();` | error `0x11` (present + instruction fetch): NX |

**Watch a mapping being built.** `paging_demo()` in `kMain.cpp` prints, on
serial, the walk for virtual `0x400000` three times (before `vmm_map`, after
it, after `vmm_unmap`), plus one HHDM address. Things to look for:
- `[1]` stops at `PML4[0]`: empty, nothing exists below it yet.
- `[2]` shows the chain PML4 → PDPT → PD → PT → page. The three tables in between were created by `walk()`, using three fresh pages from the PMM.
- An entry like `0000000000071003` is *address of the next table* (`0x71000`) + *flags* (`0x003` = Present + Writable). The PT entry starts with `8...`, which is bit 63: No-Execute.
- In `[3]` the upper entries end in `023` instead of `003`. Bit `0x20` is the **Accessed** bit, and nobody in our code set it. **The CPU did**, while walking these tables in hardware for the `*ptr = 0x1234` write.
- `[3]` also shows that unmapping only clears the last slot; the tables stay.
- `[4]` ends at the PD with `HUGE`: a 2 MiB page, so there's no PT level at all.

You can call `mm::vmm_debug_walk(address)` on any address: a kernel function (`(uint64_t)&kernel_main`), a heap pointer, the framebuffer, the Local APIC page.

More:
- QEMU monitor: `info mem` lists every mapping as `start-end size flags`, where the flags are `u`ser / `r`ead / `w`rite (NX isn't shown). You should see the kernel at `ffffffff80000000` as `-r-` (`.text` + `.rodata` merge into one range, since only NX tells them apart), then `.data`/`.bss` as `-rw`, the HHDM ranges, and the Local APIC page at `ffff8000fee00000`. `info tlb` shows the same page by page with all flags; careful, an `X` there means *no*-execute.
- Map a fresh frame into the lower half (`vmm_map(0x400000, pmm_alloc_page(), 4096, kMapWrite)`), write to it, check `vmm_translate`, `vmm_unmap` it, and write again. The last write should fault.
- Comment out `invlpg` in `flush()` and repeat the previous experiment. The write after unmap may now *succeed*, because the TLB still has the old translation.
- Decode another address by hand, e.g. `0xffff800000065000` (our PML4 seen through the HHDM). Answer: indices 256, 0, 0, 101.

### Further reading
- Philipp Oppermann: **"Introduction to Paging"** and **"Paging Implementation"**
- OSTEP: **"Paging: Introduction"**, **"Paging: Faster Translations (TLBs)"**, **"Paging: Smaller Tables"**
- OSDev wiki: **"Paging"**, **"Page Tables"**, **"TLB"**, **"Memory Mapped I/O"**
- Intel SDM Vol. 3A: chapter **"Paging"**, the 4-level paging section and the tables of entry formats
- AMD64 APM Vol. 2: "Page Translation and Protection"

### What's next
Chapter 13: unmask `LVT0` so the PIC's interrupts reach the CPU, then the PIT
timer, the keyboard and the text console.

---

## 13. Timer, keyboard and console

### Concepts

**Opening the path.** `lapic_enable_pic` sets `LVT0` to unmasked `ExtINT`. The
APIC must be software-enabled first (bit 8 of its spurious-interrupt register),
because the mask bits are stuck at 1 while it's disabled.

**One entry point for all IRQs.** Drivers call `irq_enable(irq, handler)`.
`kIrq.cpp` calls the handler and sends the EOI, so a driver can't forget it. It
also filters *spurious* IRQs 7 and 15: the line went quiet before the PIC could
say who it was, and such an interrupt must not get a normal EOI.

**The PIT** counts down from a divisor at 1,193,182 Hz and raises IRQ 0 each
time around. Divisor 11932 gives 100 Hz. `sleep_ms` is just `hlt` in a loop
until enough ticks have passed.

**Keyboard: two halves.** The IRQ handler reads one byte from port `0x60` into
a queue and returns. `input::poll` decodes it later, outside the interrupt.

**The mouse** hangs on the same controller (IRQ 12) and sends packets of 3 bytes,
or 4 with a wheel: buttons, then relative x and y. Keyboard and mouse share one
queue, so a click and a key press stay in order. Consecutive movements are added
up in the newest entry; because the IRQ changes an entry that's already queued, the
reader takes entries out with interrupts off.

**Absolute positions.** A PS/2 mouse only reports movement, so in a virtual
machine our pointer and the host's drift apart. `kMouse.cpp` therefore asks
the hypervisor for real positions through the VMware "backdoor" port (`kVmware.h`),
which QEMU also has. IRQ 12 is then only the signal that something is waiting.

**Scancodes** are key positions, not characters. In set 1, bit 7 means
"released", and `E0` is a prefix for keys added after the original PC keyboard
(arrows, right Ctrl). Shift state and layout are the kernel's job.

**Layouts.** The key left of Enter is the same key on a US and a Slovenian
keyboard; only the label differs (`\` or `ž`). So the driver works in positions,
and a `Layout` (`kLayout.h`) is a table from position to character, in four
layers: plain, Shift, AltGr (right Alt) and Shift+AltGr. Caps Lock acts as Shift,
but only on letters. A **dead key** types nothing: it waits for the next key and
combines with it (`ˇ` then `c` is `č`), using a table generated from Unicode's
own data (`kCompose.cpp`). Space after it types the accent itself; anything it
doesn't combine with types both.

**The console speaks UTF-8.** A character may come in several `write` calls, a
byte at a time, so the console keeps a small decoder (`utf8_feed`) and puts a
character on the screen when its last byte arrives. A cell holds a code point.
Line input stores what is typed as UTF-8, and Backspace removes a whole
character (`utf8_previous`), not a byte.

**The lost wakeup.** "Queue empty? then sleep" has a hole: a key arriving
between the two is slept through. So `input::wait` checks with interrupts off
and blocks (chapter 15) before turning them on again. At the bottom, the idle
thread runs `sti; hlt`: `sti` takes effect one instruction late, so no interrupt
can get in between and be missed.

**The console** keeps a grid of cells in RAM and never reads the framebuffer,
which is very slow to read. Scrolling shifts the grid and redraws only the
cells that changed.

### In the code
- `kernel/arch/x86_64/kApic.cpp`, `kIrq.cpp`, `kPic.cpp` (`pic_check_spurious`)
- `kernel/drivers/timer/kTimer.cpp`, `kernel/drivers/input/`: `kPs2` (controller), `kKeyboard`, `kMouse`, `kInput` (queue and events)
- `kernel/drivers/input/kLayout.cpp` and `layouts/`: from key to character; `test/keyboard/` tries them
- `kernel/console/kConsole.cpp`, and `kPrompt.cpp` with the command table
- `kernel/lib/kStdIO.cpp`: `vformat`, the printf core shared by serial and console

### Try it
- Add a command to `kCommands` in `kPrompt.cpp`, for example one that calls `sleep_ms`.
- Remove the `pic_send_eoi` call in `kIrq.cpp`. The boot hangs in the first `sleep_ms`, after a single tick.
- Print the raw bytes in `keyboard_decode` and press an arrow key, then Pause.
- Make `~` a dead key on the Slovenian layout: add it to `dead` in `layouts/si.cpp`. Then `~` and `n` give `ñ`.
- Write a layout for another keyboard (German: `y` and `z` swapped, `ö ä ü ß`, dead `^` and `´`). `make test` tells you if a row is too short.

### Further reading
- OSDev wiki: **"Programmable Interval Timer"**, **"I8042 PS/2 Controller"**, **"PS/2 Keyboard"**

### What's next
Chapter 14: the disk, the ELF loader and ring 3.

---

## 14. Programs: disk, ELF and ring 3

How to *write* programs is in [PROGRAMS.md](PROGRAMS.md). This is how they run.

### Concepts

**From host to kernel.** `make` builds `_build/disk.img`, a FAT16 image, with
`mtools`. Limine loads it into RAM as a *module* and tells the kernel where it
is. The FAT code only sees a `BlockDevice`, so it doesn't care what is behind it.
That is how the CD works. `make run` uses a hard disk instead:

**Finding the disk.** `pci::find` asks every possible PCI address what is there, until
one says "SATA controller". One of its base address registers (BARs) says where in
physical memory the controller's own registers are. Sector 0 of the disk holds the
partition table, and the FAT volume starts where that says.

**DMA.** The CPU doesn't copy the data. `ahci::Disk::run` writes a description of the
command into RAM (what, which sectors, to which physical address), and sets one bit. The
controller fetches the description, moves the data itself and clears the bit. Then it
interrupts. Meanwhile the thread that asked sleeps (`sched::block`) and others run; the
interrupt handler wakes it. The interrupt is a *message* (MSI): the controller writes
a number to a special address, which reaches the CPU's Local APIC as that vector,
without the PIC or a shared interrupt line. The VFS's mutex keeps a second thread out
of the FAT code while the first one sleeps. Without MSI the driver polls instead.

**The cache.** FAT reads the same sectors over and over: the FAT itself, the
directory it is looking in. `BlockCache` keeps the ones used last in memory and
writes changed ones back on `flush`, or when it needs the room.

**FAT** is an array with one 16-bit number per cluster (here 2 KiB): the number
of the file's next cluster. A directory entry holds the name, the size and the
first cluster. Reading a file means following the chain.

**Writing** adds clusters to the chain: find a 0 in the FAT, make it the new end
(`0xFFFF`), point the old end to it, and store the new size in the directory entry.
The disk has two copies of the FAT, and both must change. The *order* matters if the
power fails halfway: `create` empties the directory entry before it frees the clusters.
The other way round, a file could point to clusters that already belong to another one.

**One writer.** Every open file has its own copy of the directory entry and its own place
in the chain. If someone else made the file shorter, that place could be in a cluster that
belongs to another file by now. So `FileObject::open` (in `fs/kFileObject.cpp`) allows either one
writer or any number of readers, and `remove` refuses open files.

**ELF.** The loader only looks at the *program headers*: "put these file bytes
at this address with these permissions". `mem_size` larger than `file_size`
means the rest is zero, which is how `.bss` takes no space in the file.

**Entering ring 3.** No instruction calls into a lower privilege level. But
`iretq` returns to whatever level the saved `CS` says, so
`prepare_user_stack` builds the frame of an interrupt that never happened and
"returns" from it.

**Coming back.** Only interrupts lead to ring 0. The CPU then takes the kernel
stack from the TSS (`rsp0`), because the program's stack can't be trusted. A
system call is `int 0x80`, whose gate is the only one ring 3 may use.

**Never trust a pointer.** The kernel *can* write to its own memory, so
`read(0, kernel_address, n)` would do it for the program. So every pointer is
first checked to lie in the lower half (`mm::is_user_range`), and the kernel
only reaches it through `mm::copy_from_user` and `mm::copy_to_user`. Those copy
with one instruction (`rep movsb`, in `kUserCopy.S`) that is listed in a table: if
it page faults, because the memory isn't mapped or is read-only, the fault
handler finds it there and continues at a "fixup" that makes the copy report
failure. Checking the page tables first instead would not be enough: another
thread could unmap the memory between the check and the use.

**Crashes and Ctrl+C.** An exception whose saved `CS` is ring 3 ends the program
instead of panicking. Ctrl+C wakes the prompt, which marks the program as killed.
That mark is checked on every way back to ring 3. The timer interrupts even
`for (;;);`, so that always happens within 10 ms.

### In the code
- `kernel/drivers/pci/kPci.cpp`, `kernel/drivers/disk/kAhci.cpp`, `kernel/fs/kPartition.cpp`: from controller to volume
- `kernel/fs/kFat.cpp`, `kernel/proc/kElf.cpp`, `kernel/proc/kProcess.cpp`
- `kernel/arch/x86_64/kUser.cpp`: `prepare_user_stack`, the way in
- `kernel/syscall/kSyscall.cpp`, `include/bos/syscall.h`, `user/libc/syscall.c`: both sides of a system call

### Try it
- In a program, write to address 0, call `cli`, or read `0xffffffff80000000`. Each ends differently.
- `readelf -l _build/user/hello.exe` shows what the loader sees.
- `mdir -i _build/disk.img ::` lists the disk from the host.

### Further reading
- OSDev wiki: **"PCI"**, **"AHCI"**, **"FAT"**, **"ELF"**, **"Getting to Ring 3"**, **"System Calls"**
- OSTEP: **"Mechanism: Limited Direct Execution"**

### What's next
Chapter 15: several programs at once.

---

## 15. Processes and threads

### Concepts

**Process and thread.** A process owns things: an address space, open files, an
exit code. A thread is something the CPU runs: registers, a user stack and a kernel
stack. The scheduler only knows threads. Each one points to its process.

**The context switch** is a function call that returns in another thread.
`context_switch` pushes six registers, changes `RSP` to another kernel stack, pops
six registers and returns, to wherever *that* thread once called it. The user
registers are further up on the same stack, saved by the interrupt that got us
into the kernel. A new thread gets a stack prepared to look as if it had been here before.

**What else is switched:** `CR3` (the address space), the TSS `rsp0` (where the next
interrupt puts its frame), the FPU/SSE registers and the FS base (thread-local storage).

**Preemption.** The timer tick only sets a flag. The switch happens when an
interrupt or system call is about to return to ring 3 (`before_return_to_user`). So
kernel code never loses the CPU halfway, and the heap and the console need no
locks. Code that *blocks* in the middle is different: the filesystem may wait for
the disk, so the VFS takes a `kernel::Mutex` (`proc/kMutex.h`), which another thread
waits for by sleeping. The price of no preemption: a long system call delays
everyone, which is why writing to the console works in chunks and calls
`yield_if_needed` (`console/kConsoleObject.cpp`).

**Waiting.** `block(channel, deadline)` sleeps until someone calls `wake(channel)`. A
channel is any address both agree on. Checking the condition and going to
sleep must happen with interrupts off, or the wake could come in between: the lost wakeup
from chapter 13 again. If nobody can run, the idle thread does `hlt`.

**Killing** is cooperative too. It sets a flag and wakes all threads of the process. Each
notices on its way out of the kernel and exits by itself, so no kernel work
is ever cut off in the middle. The last thread frees the address space, and the
next thread to run frees the kernel stack the dead one was standing on.

**Checked pointers go stale.** While one thread waits in a system call, another may exit,
and its stack is unmapped. So the kernel doesn't check pointers ahead at all:
`copy_to_user` just copies, and if the page isn't there, the page fault handler
turns that into `EFAULT` (see "Never trust a pointer").

**Guard pages.** Each kernel stack is 32 KiB, in a region of its own, with 32 KiB
of nothing below it. A thread that uses more faults right there; the fault can't
be handled on that stack, so the CPU takes the double fault, which has a stack of
its own (IST), and the panic says "Kernel stack overflow". Without the gap, the
stack would silently overwrite whatever memory came next.

**Handles.** A file descriptor is an index into the process's table of
`kernel::Object*` (`core/kObject.h`): an open file (`fs/kFileObject.cpp`) or the
console (`console/kConsoleObject.cpp`). `read` and `write` call the object's
virtual functions, so they work the same on both. Objects are counted: a new
process shares handles 0-2 of the one that started it, and an object goes away
with its last handle.

**Futex.** A mutex is an integer in user memory, changed with atomic instructions. Only
if it's taken do we need the kernel, to sleep: "wait, if the value is still 2". The
kernel compares and sleeps as one step, so an unlock can't be missed.

### In the code
- `kernel/proc/kSched.cpp`, `kernel/arch/x86_64/kSwitch.S`
- `kernel/proc/kProcess.cpp`: `spawn`, `wait`, `run`, `finish_process`
- `user/libc/thread.c`: thread-local storage, `thread_create`, the mutex

### Try it
- Remove the lock in `user/apps/parallel`, make the loop longer and add to `total` directly. Is the sum still right?
- Comment out `sched::on_tick()` in `kTimer.cpp` and start a thread that loops forever.
- Print `previous->id` and `next->id` in `switch_thread` on serial while `parallel` runs.

### Further reading
- OSTEP: the chapters on scheduling, **"Locks"** and **"Condition Variables"**
- Ulrich Drepper: **"Futexes Are Tricky"** and "ELF Handling For Thread-Local Storage"
- xv6 book: "Scheduling" (its `sleep`/`wakeup` is our `block`/`wake`)

### What's next
Shared memory and messages between programs.

---

## 16. Windows ↔ BinkOS: a Rosetta stone

If you've written Win32 code (`user32`, `shell32`, COM), you've used every
mechanism in this document, from the *outside*. Windows hides them behind
APIs; BinkOS builds them from the inside. This chapter connects the two.
"(planned)" marks things BinkOS doesn't have yet.

### Memory

| Windows | Underneath / in BinkOS |
|---|---|
| `VirtualAlloc(MEM_RESERVE)` | Only bookkeeping: "this address range is taken". No page table entries yet. (BinkOS doesn't track reservations yet.) |
| `VirtualAlloc(MEM_COMMIT)` + first touch | Windows maps lazily: the first access **page faults**, the kernel grabs a zeroed frame, maps it, and retries the instruction ("demand paging"). BinkOS maps eagerly: `pmm_alloc_page` + `vmm_map` right away. |
| `PAGE_READONLY`, `PAGE_READWRITE`, `PAGE_EXECUTE_READ` | The Writable and No-Execute bits in the last page table entry (chapter 12). `VirtualProtect` = rewrite those bits + `invlpg`. |
| Access violation `0xC0000005`, `__try/__except` | Hardware: page fault, exception 14 (chapter 5). The kernel's handler decides that the access is invalid and turns it into a *structured exception* delivered to the thread. BinkOS ends the program instead (`... crashed: Page Fault at ...`); there are no exceptions to catch. |
| Each process has its own address space | Each process gets its own PML4; switching processes writes `CR3` (chapter 15). |
| User space = lower half, kernel = upper half (`0xFFFF8...`) | Exactly the same split (chapter 3). |
| `HeapAlloc` / CRT `malloc` | A free-list allocator on top of pages, like `kmalloc` (chapter 7). |
| Kernel pools (`ExAllocatePool`, NonPagedPool) | `kmalloc`. BinkOS never swaps memory to disk, so everything is "non-paged". |
| WinDbg `!pte addr`, `!vtop` | `vmm_debug_walk(addr)`: the same 4-level walk. |
| Bugcheck `PAGE_FAULT_IN_NONPAGED_AREA` (0x50) | Our page fault panic with its register dump. |

### Interrupts and the CPU

| Windows | Underneath / in BinkOS |
|---|---|
| Blue screen / `KeBugCheckEx` | `kPanic` and the exception dump (chapters 5, 8) |
| HAL (`hal.dll`) | `kernel/arch/x86_64/`: the CPU and chipset specific part |
| Interrupt Service Routine (ISR) | A handler registered with `irq_enable`, or `msi_allocate` |
| `ProbeForRead` + `__try` around user buffers | `mm::copy_from_user` / `copy_to_user`: a fault in the copy becomes `EFAULT` (chapter 14) |
| DPC (Deferred Procedure Call) | The "keep handlers tiny" rule: the IRQ handler only queues work, and the rest runs later outside interrupt context (the keyboard's scancode queue, chapter 13) |
| IRQL `PASSIVE_LEVEL` | Normal kernel code, interrupts on (`sti`) |
| IRQL `DISPATCH_LEVEL` | All kernel code: a thread is only switched when it returns to ring 3 or waits (chapter 15) |
| IRQL `DIRQL` / `HIGH_LEVEL` | Inside an interrupt handler: the interrupt gate cleared `IF`, so no other interrupt can come in |
| Bugcheck `IRQL_NOT_LESS_OR_EQUAL` (0xA) | Touching something you mustn't at that level. The BinkOS version is calling `kmalloc` from an IRQ handler (chapter 7). |

### Processes, system calls, GUI

| Windows | Underneath / in BinkOS |
|---|---|
| `ntdll.dll` `Nt*` functions | Small stubs that load a number into `rax` and execute `syscall`. BinkOS: `int 0x80` stubs in `user/libc/syscall.c`. |
| `HANDLE` | A file descriptor: an index into the process's table of kernel objects (chapter 15) |
| PE executable (`.exe`) | An ELF file, also named `.exe`, loaded by the kernel's ELF loader (`proc/kElf.cpp`). Static libraries are `.lib` here too, but are `ar` archives. |
| `GetMessage` | `get_event()`: blocks until the kernel has a key or mouse event for the program |
| What happens under `GetMessage` when a key is pressed | keyboard → PIC → Local APIC → IDT → keyboard IRQ handler → queue → `sched::wake` → the thread waiting in `get_event` runs and gets the event. |
| `csrss.exe` / `smss.exe` / `wininit.exe` | `init`: the first user process, which starts the rest (planned) |

### The five mechanisms

x86 manuals are thousands of pages, but an OS only needs five mechanisms.
Every OS on every CPU has them; only the bit layouts differ:

1. **Privilege levels**: kernel vs. user (rings 0 and 3; chapter 4)
2. **Interrupts**: how the CPU is pulled into the kernel (chapters 5, 11)
3. **Paging**: whose memory is where, with which rules (chapter 12)
4. **Device I/O**: port I/O (`inb`/`outb`) and memory-mapped I/O (chapters 11, 12)
5. **System calls**: how user code asks the kernel for something (chapter 14)

Understand *what* each one is for. The bit layouts are reference material;
nobody memorises them.

### Further reading
- **Windows Internals, 7th edition** (Yosifovich, Ionescu, Russinovich, Solomon), Part 1 and Part 2. The same mechanisms explained from the Windows side.
  - Part 1, *Memory management*: reserve/commit, demand paging, PTEs, the page fault handler
  - Part 1, *Processes and jobs*, *Threads*
  - Part 2, *System mechanisms*: trap dispatching, interrupts, IRQLs, DPCs, system calls
  - Reading the Windows chapter right after building the BinkOS version works very well.
- *Windows Kernel Programming* (Pavel Yosifovich): writing drivers. A gentler, hands-on view of IRQLs, pools and DPCs.

---

## 17. General reading list

The main references, roughly in order of usefulness for this project:

1. **OSDev wiki** (wiki.osdev.org). The first place to look for any topic. Quality varies; cross-check with the manuals.
2. **OSTEP**, *Operating Systems: Three Easy Pieces*, Remzi & Andrea Arpaci-Dusseau, free at ostep.org. The best general OS textbook: virtualization (CPU, memory), concurrency, persistence (files, disks).
3. **xv6 book**, *xv6: a simple, Unix-like teaching operating system* (MIT 6.1810), free. A complete small OS explained line by line. The RISC-V version is current; the concepts carry over directly.
4. **Philipp Oppermann, *Writing an OS in Rust*** (os.phil-opp.com). Excellent explanations of interrupts, paging and heap allocation for x86_64.
5. **Intel 64 and IA-32 Architectures Software Developer's Manual, Vol. 3A/3B**, the authoritative source for everything CPU-related. Use it as a reference, not cover-to-cover reading.
6. **AMD64 Architecture Programmer's Manual, Vol. 2**, the same material, often explained more clearly.
7. **Limine `PROTOCOL.md`**: our bootloader's interface.
8. **System V AMD64 ABI**: calling convention, which registers are saved by whom, stack alignment.
9. **Windows Internals, 7th edition**: if you know Windows from the application side, the best bridge to the kernel side (chapter 16).
