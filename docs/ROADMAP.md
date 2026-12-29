# Roadmap

Ideas for what to build next, ordered roughly by difficulty. Each item says
why it is worth doing, how to approach it in this code base, what to watch out
for, and how you know it works. None of it is promised: pick what is fun.

Sizes are a rough guess for an evening-and-weekend pace:

| Size | Time |
|---|---|
| Small | a weekend or less |
| Medium | a week or two |
| Large | several weeks |
| Huge | months |

Where an item depends on another, it says so. A suggested order is at the end.

Some habits that pay off on every item:

- **Boot after every step.** Each step should boot and show something.
- **Put logic that doesn't touch hardware where `make test` can reach it**
  ([TESTING.md](TESTING.md)), the way the FAT driver, the block cache and the
  keyboard layouts are tested on Linux.
- **New things a program reads, writes or waits on are `kernel::Object`s**
  (`kernel/core/kObject.h`), handed out with `proc::add_handle`.
- **New system calls follow [PROGRAMS.md](PROGRAMS.md#adding-a-system-call).**
  They touch program memory only through `mm::copy_from_user` and
  `mm::copy_to_user`.
- **Update the docs in the same commit** as the code they describe.

---

## Small

### Current directory per process

Today every path is absolute. Give each process a current directory and
resolve relative paths against it.

1. Add `char cwd[kMaxPath]` to `proc::Process` (`kernel/proc/kProcess.h`).
   `spawn` copies the parent's; processes started by the kernel get `/`.
2. Write one function, `resolve(const char* path, char* out)`, that joins a
   relative path to `cwd` and folds `.` and `..`. Call it at the top of every
   system call that takes a path (open, file_info, read_dir, remove, mkdir,
   rename, spawn). It is pure string work, so test it under `test/`.
3. Add the system calls `chdir(path)`, which checks with `file_info` that it is
   a directory, and `getcwd(buf, size)`. Then add the wrappers in `user/libc`
   (`unistd.h`).
4. The prompt gets `cd` and shows the directory in front of `>`. The prompt
   runs in the kernel process (`g_kernel`), so it uses the kernel's `cwd`.

**Watch out:** `..` at the root stays at the root. The path after resolving
must still fit in `kMaxPath`, or the call fails (add `BOS_ENAMETOOLONG` to
`include/bos/error.h`).

**Done when:** `cd /apps` followed by `hello` works, and a program started
there that opens `notes.txt` gets `/apps/notes.txt`.

### Choosing a child's handles: `dup2` and `spawn` with handles

`spawn` passes handles 0, 1 and 2 of the parent to the child, as they are.
To redirect a program's output you need control over which objects those
are. Pipes below depend on this.

1. **`dup(fd)` and `dup2(fd, new_fd)`.** Each is a few lines on
   `Process::handles`: `retain()` the object and store it in the new slot.
   `dup2` first `release()`s whatever was in `new_fd`.
2. **`spawn` with handles** (better without `fork`). Give the syscall an
   optional `int handles[3]`, where -1 means "the same as mine". The kernel
   fills the child's 0-2 from that array instead of copying the parent's
   (`kProcess.cpp`, the loop after `// stdin, stdout and stderr`). The
   syscall already takes up to six arguments.

**Done when:** a test program opens a file, spawns `hello.exe` with that file
as its handle 1, and the file contains "Hello".

### Pipes

The first real IPC: one process writes bytes, another reads them.

1. **`kernel/proc/kPipe.h/.cpp`:** a `Pipe` struct holding a ring buffer
   (4 KiB is plenty) and two counts, `readers` and `writers`.
2. **Two `Object`s, `PipeReader` and `PipeWriter`,** each pointing at the
   `Pipe`. Their `close()` lowers the count. When both counts are 0, the pipe
   is freed. Two separate objects are what make end-of-file work: the reader
   learns "no more data" when the last `PipeWriter` is released, and
   reference counting tells you exactly when that is.
3. **`read`:** while the buffer is empty and `writers > 0`, `sched::block` on
   the pipe. If it is empty and `writers == 0`, return 0 (end of file).
   Otherwise copy out with `mm::copy_to_user`, then `sched::wake` the writers.
4. **`write`:** while the buffer is full and `readers > 0`, block. If
   `readers == 0`, return `-BOS_EPIPE` (add it to `include/bos/error.h`).
   Copy in, then wake the readers. A write larger than the buffer goes in
   pieces.
5. **`pipe(int fds[2])` system call:** two `add_handle` calls. If the second
   fails, close the first.
6. **The prompt:** split the line at `|`, create a pipe, spawn the left program
   with its handle 1 set to the writer and the right one with its handle 0 set
   to the reader, then close both ends in the kernel. That last step is
   essential: otherwise the reader never sees end of file, because the kernel
   still holds a writer.

**Watch out:**
- Follow the pattern in `kernel/proc/kSched.h`: interrupts off, check the
  condition in a loop, `block`, check `sched::killed()` and return
  `-BOS_EINTR`, so Ctrl+C still works.
- `copy_to_user` can fault halfway. Handle a short copy.

**Test:** the ring buffer itself (wrap-around, full, empty) can be tested on
Linux.

**Done when:** `type readme.txt | cat` works. Better still, write `more.exe`
and run `type readme.txt | more`.

### More small programs

Each one uses your libc in a new way and finds what is missing. Put each in
`user/apps/<name>/main.c` ([PROGRAMS.md](PROGRAMS.md)).

| Program | What it does | What it exercises |
|---|---|---|
| `ls` | lists a directory, with `-l` for sizes and dates | `opendir`, `stat`, `strftime` |
| `cp`, `mv` | copy and move files | `fread`/`fwrite`, `rename` |
| `hexdump` | shows a file as hex bytes | binary I/O, `printf` widths |
| `wc` | counts lines, words and bytes | `utf8_count` for characters |
| `grep` | prints the lines that contain a word | `fgets`, `strstr` |
| `more` | shows a page at a time | reading keys while stdin is a pipe: needs a way to reach the console directly |
| `sort` | sorts lines | `qsort`, which doesn't exist yet: write it |
| `tree` | shows a directory tree | recursion over `readdir` |

Missing libc pieces you will meet: `fseek`/`ftell` (needs an `lseek`
syscall, so `Object` needs a `seek`), `qsort`, `strtoul`, `math.h`, and
`fopen` modes with `+`. See "Not there yet" in [API.md](API.md).

### Line editing: history and Tab completion

`kernel/console/kLineInput.cpp` already handles UTF-8, the cursor and
Backspace.

- **History:** keep the last 32 lines in a ring. Up and Down replace the line.
- **Tab:** complete the last word from `read_dir` of its directory. Complete
  as far as all matches agree. A second Tab lists them.

If you move the shell to user space first (below), do this in the shell.

### Another keyboard layout

Copy `kernel/drivers/input/layouts/si.cpp` to `de.cpp` or `fr.cpp`, write the
four rows per layer as the keys look, and add `LAYOUT(de)` to `list.h`.
`make test` checks the row lengths, that every character is in the font, and
that dead keys combine. This is mainly a check that adding a layout really is
as easy as it should be. If it isn't, fix that.

### Environment variables

`PATH`, `HOME`, `LANG` and so on.

- Pass them like `argv`: `spawn` copies a second string array onto the new
  stack, next to the arguments (see `push_args` in `kProcess.cpp`). The
  4096-byte limit on all arguments may then need raising.
- `user/crt` passes the array to libc, which offers `getenv` and `setenv`.
- The prompt gets `set NAME=value`.

**Done when:** a program prints `getenv("HOME")`, and the prompt finds programs
through `PATH` instead of only in the current directory.

### Reclaim bootloader memory

`ARCHITECTURE.md` lists this as open: memory Limine marks
"bootloader reclaimable" is never given to `kPmm`. Once nothing reads boot
data any more (copy what you need into `BootInfo` first), hand those ranges to
the frame allocator. `mem` at the prompt should then show more free memory.

---

## Medium

### The shell as a program

Today the prompt lives in the kernel (`kernel/console/kPrompt.cpp`). Moving it
to `user/apps/shell` is the best test of whether the system calls are
complete. The kernel then only starts `shell.exe`, and starts it again if it
exits.

- **Built-in commands become library calls:**
  - `dir` uses `read_dir`, `type` uses `open` and `read`, `copy` uses
    `fread`/`fwrite`, and `del`, `ren` and `mkdir` use `remove`, `rename`
    and `mkdir`.
  - `cd` needs the current directory (above).
- **Kernel-only commands need new system calls or become programs:**
  - `mem` and `ticks`: a `system_info` call.
  - `keyb`: a `set_layout` call.
  - `demo`: drop it, or rewrite it with `map_framebuffer`.
- **Running a program** is `spawn` plus `wait_process`.
- **Ctrl+C:** today `proc::run` turns Ctrl+C into `kill_group` of the program
  started at the prompt. The shell needs the same thing: a process group it
  can name, and a way to send it Ctrl+C. Simplest: the kernel still catches
  Ctrl+C and kills the shell's *foreground group*, which the shell sets with a
  new `set_foreground(pid)` call. The shell itself is never in that group.
- **Line input:** reading stdin already uses the kernel's line editor
  (`kConsoleObject.cpp`). Keep it at first. Later the shell can read raw keys
  and do its own editing.

**Depends on:** the current directory, `spawn` with handles (for `>` and
`|`), and pipes.

**Done when:** the kernel has no prompt left, and everything you did at the
old prompt works in `shell.exe`.

### Shared memory

Two processes map the same physical pages. The window manager needs this.
`kMapBorrowed` in `kernel/mm/kVmm.h` was made for it.

1. **The object:** `SharedMemory : Object` in `kernel/mm/kSharedMemory.h/.cpp`.
   It holds a size and an array of frames from `mm::pmm_alloc_page()`, each
   zeroed (otherwise you hand out another process's old data). The destructor
   frees the frames.
2. **A mapping must keep the object alive, not only the handle.** A program
   may map the memory and then close its handle. So mapping does `retain()`
   and unmapping does `release()`. Add a small table of mappings to
   `Process` (address, size, object), and have `finish_process` unmap them
   all and release each object.
3. **Where to map:** a new region in `kProcess.h`, say from
   `0x0000300000000000`, with an allocator that only moves upward at first.
   Map page by page with `kMapUser | kMapBorrowed`, plus `kMapWrite` if
   asked. Then `vmm_destroy_space` leaves the frames to the object.
4. **System calls:**
   - `shm_create(size)` returns a handle.
   - `shm_map(fd, writable)` returns the address.
   - `shm_unmap(address)` undoes it.
   - `read` and `write` on the handle stay `-BOS_EBADF`, the default.

**Watch out:**
- `vmm_map` uses 2 MiB pages when the alignment allows. Unmapping part of a
  2 MiB page is not supported, so always unmap exactly what was mapped.
- Limit the total size, or one program can take all memory.

**Comes for free:** futexes are keyed by the physical address
(`futex_channel` in `kSyscall.cpp`), so two processes waiting on a word in
the same shared page already meet.

**Done when:** a parent creates shared memory, passes the handle to a child
through `spawn` with handles, the child writes a string into it, and the
parent prints it after `wait_process`. Then a version where they take turns
with a futex.

### Message channels that carry handles

Pipes move bytes; channels move *messages*, and can carry handles inside
them. This is how the window manager will hand a client its window's memory,
and how any service (a clipboard, a font server, a network stack) can talk to
programs.

1. **`channel_create(int fds[2])`** gives two connected ends, like a pipe but
   both ways. Each end is an `Object` with a queue of messages.
2. **`channel_send(fd, data, size, handles, handle_count)`** copies the bytes
   into a kernel message, at most a few KiB. For each handle, it looks up the
   `Object`, `retain()`s it and keeps the pointer in the message. Send never
   blocks; if the queue is full, it returns `BOS_EAGAIN`.
3. **`channel_receive(fd, data, size, handles_out, max_handles, timeout_ms)`**
   blocks until a message is there. It gives each object to the receiver with
   `add_handle` and writes the new handle numbers out. A handle number means
   something only inside one process, so the receiver gets its own numbers.
4. **When the other end is closed,** receive returns `BOS_EPIPE` once the
   queue is empty. A message nobody received gets its objects released when
   the channel is freed.
5. **Waiting on several things at once:** the window manager waits for input
   events *and* for messages from many clients. You need one of these:
   - a `wait_any(handles[], count, timeout)` call;
   - one thread per client;
   - input events delivered as messages on a channel too, which is the most
     elegant.

   Decide this before writing the window manager.

**Watch out:**
- If the receiver has no free handle, fail the receive and keep the message,
  or drop the objects. Never leak them.
- A process can send a channel end to itself, or two processes can each hold
  the other's only reference. Both make cycles that are never freed.
  Accepting that leak is fine for a hobby OS.

**Done when:** a parent sends a shared-memory handle to a child over a
channel, and the child maps it.

### ext2

Your challenge. [FILESYSTEMS.md](FILESYSTEMS.md) says what a driver must do,
and the FAT driver and its tests are the example.

1. **Read only:** superblock, group descriptors, inodes, direct and
   single-indirect blocks, directories. Make test images on Linux with
   `mkfs.ext2 -b 1024` and `debugfs`, and test under `test/ext2/` like
   `test/fat/`.
2. Double and triple indirect blocks, for big files.
3. **Writing:** block and inode bitmaps, allocation, growing directories.
   Writing is far more work than reading.
4. **Mount it at boot:** a second partition on the QEMU disk (`run_qemu.sh`),
   mounted at `/ext`.

**Done when:** you can copy a file between `/` (FAT) and `/ext` (ext2), and a
Linux `e2fsck` of the image afterwards is clean.

### Demand paging

Today `sbrk` and stacks map all their pages up front. With demand paging the
page-fault handler maps a page the first time it is touched.

1. Record per process which ranges are allowed but not mapped yet. The heap
   is `[kUserImageEnd, heap_end)`; the stacks are the slots in
   `stack_slots`.
2. In `kIdt.cpp`, a user page fault (vector 14) at an address inside such a
   range maps a zeroed frame and returns, instead of calling
   `proc::on_fault`. Anything else still crashes the program.
3. `mm::copy_to_user` and `mm::copy_from_user` must then map the page too,
   or fail cleanly. Their comment in `kUserMemory.h` already expects this.

**Watch out:** a fault in the kernel while it holds a lock. Keep the fault
handler short and never let it block for disk.

**Done when:** a program that does `malloc(100 MiB)` and touches one byte
uses only a little memory in `mem`.

### Signals, or something like them

Ctrl+C already ends the foreground program (`kill_group` with
`kExitInterrupted`). Signals let a program *react* instead: save its file,
or ignore Ctrl+C in an editor.

A simple design:
- `set_interrupt_handler(function)`. On Ctrl+C the kernel sets a flag on the
  process.
- `before_return_to_user` (`kProcess.cpp`) notices the flag and builds a frame
  on the user stack so the thread "calls" the handler, which returns through
  a small trampoline syscall.

Getting the stack frame and the return exactly right is the learning part.

**Done when:** `note.exe` asks "save changes?" on Ctrl+C.

### Faster system calls: `syscall` and `sysret`

`int 0x80` works but is slow. The `syscall` instruction needs the `STAR`,
`LSTAR` and `FMASK` MSRs set, an entry stub that switches to the kernel
stack (there is no automatic stack switch, so you need `swapgs` and a
per-CPU area), and `sysret` on the way back. Only `user/libc/syscall.c`
changes for programs.

**Watch out:** the `sysret` non-canonical address bug on Intel. Check `rcx`
before `sysret`, or return through `iretq` in that case.

### Time

- File dates: FAT already keeps the time of the last change and `dir` shows
  it. Add the creation time, and a way to set a file's date (`touch`).
- Add a time zone, or at least a UTC offset, set by a boot option like
  `keyb=` (`boot_option` in `kMain.cpp`).
- Add a `sleep_until` call, and a monotonic clock better than 10 ms steps:
  HPET or the TSC, calibrated against the PIT.

### Sound

AC'97 is the easiest sound card in QEMU (`-device AC97`). Find it with
`pci::find`. Give it a ring of buffer descriptors pointing at DMA memory from
`pmm_alloc_pages` (physically contiguous). Feed it from a kernel thread or
from interrupts (MSI, as `kAhci.cpp` does).

**Start with:** a `beep` program, then a WAV player.

Intel HD Audio (`-device intel-hda -device hda-duplex`) is what real machines
have, and it is much more work.

---

## Large

### Window manager and `gui.lib`

The goal: several programs each draw their own window, and one window manager
puts them on the screen.

**Depends on:** shared memory and channels (both above).

**How it fits together:**
- **The window manager** is `windows.exe` grown up. It calls
  `map_framebuffer` and `get_event`, so it alone owns the screen and the
  input (see "Drawing on the screen" in [PROGRAMS.md](PROGRAMS.md)).
- **Each window** is one shared-memory area of width × height × 4 bytes. The
  window manager creates it when a client asks, and sends the handle back
  over the client's channel.
- **The client** draws into that memory with the `Graphics` class from
  `common/gfx` (wrap the pixels in a `Surface`). It then sends "commit
  (rectangle)".
- **On commit,** the window manager copies that part into its back buffer,
  clipped by the windows above it, and blits the back buffer to the screen.
  This is the same back buffer `windows.exe` uses now.
- **Input** goes the other way: the window manager sends key and mouse events,
  in window coordinates, to the window that has focus.

**`gui.lib`** (`user/libex/gui`) hides the messages:

```c
struct window* w = create_window(400, 300, "Hello");
draw_text(w, 10, 10, "Hello");
window_commit(w, 0, 0, 400, 300);
struct bos_event e;
while (window_next_event(w, &e)) { ... }
```

**Order of work:**
1. The protocol: a header file with the message structs (`MSG_CREATE`,
   `MSG_CREATED`, `MSG_COMMIT`, `MSG_EVENT`, `MSG_CLOSE`, `MSG_RESIZE`), shared
   by the window manager and `gui.lib`.
2. The window manager spawns one client and gives it a channel through
   `spawn` with handles.
3. Several clients, focus, raising and moving windows.
4. How clients find the window manager when it did not start them: a known
   name, or the kernel keeping one "window manager channel" that a
   `connect_window_manager()` call hands out.
5. Resizing: a new shared-memory area, and the old one is released once both
   sides unmapped it.
6. **`terminal.exe`:** a window that runs `shell.exe` with pipes as its
   stdin and stdout, and draws the text. When this works, it feels like an OS.

**Watch out:**
- Tearing: the window manager copying while the client draws. Either the
  client waits for "copied" before drawing again, or it uses two buffers and
  sends which one is ready.
- A client that stops reading messages must not block the window manager, so
  sends from the window manager must never block.

### Memory-mapped files

`mmap` a file: its pages appear in memory and are read from disk on first
touch. This builds on demand paging and the block cache
(`kernel/fs/kBlockCache.h`). Read-only and private first. Shared and writable
(writing back dirty pages) is much harder.

### `fork` and copy-on-write

Not needed (`spawn` covers it), but a classic.
- `fork` copies the address space by marking every page read-only in both
  processes. A write fault then copies that one page.
- You need a reference count per physical frame, an array next to `kPmm`'s
  bitmap.
- `exec` replaces the program in a process.

Only worth it if you want Unix programs to port unchanged.

### USB

Real PCs often have no PS/2 at all, so this is what makes BinkOS usable on a
laptop.
1. XHCI host controller: PCI, MMIO, command and event rings, interrupts by
   MSI.
2. Device enumeration: addresses, descriptors, configurations.
3. HID boot protocol for keyboard and mouse, feeding the same
   `kernel/drivers/input` events the PS/2 drivers do. Layouts then work
   unchanged, because USB HID usage codes map to set-1 scancodes with a
   table.
4. Mass storage (bulk-only transport and SCSI commands) as a
   `kBlockDevice`, so FAT works on a USB stick.

In QEMU: `-device qemu-xhci -device usb-kbd -device usb-mouse`.

### Networking

A deep rabbit hole with a small win at every layer.
1. A network card: virtio-net (simple, QEMU only) or e1000 (QEMU and older
   real hardware). Receive and transmit rings in DMA memory.
2. Ethernet frames, then ARP, then IPv4 and ICMP: `ping 10.0.2.2` answers.
3. UDP, then DHCP to get an address from QEMU's user network.
4. A `socket` object behind a handle, so `read` and `write` work on it.
5. DNS, then TCP (see Huge).

Test the packet parsing and building on Linux, with captured packets as test
data. Run QEMU with `-netdev user,id=n -device e1000,netdev=n`, and look at
the traffic with `-object filter-dump,id=f,netdev=n,file=net.pcap` in
Wireshark.

### Porting a language

Lua is small, written in plain C, and needs little more than what libc has
(plus `math.h`, `setjmp`/`longjmp` and `fseek`). A small C compiler (chibicc,
tcc) is the next level and a step towards self-hosting. Porting is the best
test of the libc.

---

## Huge

### More than one CPU (SMP)

Start the other cores through the Local APIC (`kernel/arch/x86_64/kApic.cpp`)
with INIT and SIPI, or with Limine's MP request, which does that for you.
That part is easy. The hard part is everything that assumes one CPU:

- **`arch::InterruptsOff` is no longer a lock.** Code that relied on it to
  keep others out needs spinlocks.
- **The scheduler needs** a run queue per CPU or a locked shared one, and a
  way to wake a thread on another CPU (an inter-processor interrupt).
- **Page table changes** must be followed by a TLB shootdown on the other CPUs.
- **Per-CPU data:** the current thread, the TSS and the kernel stack top,
  reached through `gs` and `swapgs`.

Better done before the kernel grows much more, because every new piece of
code adds places to check.

### TCP and an HTTP client

TCP is retransmission timers, windows, ordering, and the connection state
machine. Then come a tiny HTTP/1.0 client and `wget`. HTTPS is a separate
mountain, so leave it out.

### Dynamic linking

`.so` files instead of `.lib`.
- The kernel or a user-space loader maps shared libraries.
- It applies relocations and resolves symbols through the GOT and PLT.
- The code pages are shared between processes.

This saves memory and disk and lets you update libc without relinking
everything. It needs position-independent code and a different link step in
`user/Makefile`.

### Self-hosting

Build BinkOS on BinkOS: a C compiler, an assembler, a linker and `make`
running on it, plus a large enough libc. This is the traditional "it is a real
OS" milestone. Porting tcc, which compiles, assembles and links in one
program, is the shortest path.

### Real hardware

Boot from a USB stick on a real PC. Limine already handles UEFI and BIOS. Expect:
- no PS/2, so USB first;
- an NVMe disk instead of AHCI, which is a new driver;
- a framebuffer at an odd pitch, which the code already handles;
- surprises in ACPI.

Debugging over a serial port, or by drawing on the screen, becomes essential.

---

## A suggested order

1. **Current directory, `dup2` and `spawn` with handles, pipes:** small, and
   each makes the next easier.
2. **The shell as a program:** proves the system calls are complete.
3. **Shared memory, then channels:** the IPC base.
4. **The window manager, `gui.lib` and `terminal.exe`:** a desktop with a
   shell in it.

Fit ext2, sound, small programs and networking in between whenever you want a
change of pace. Do SMP before the kernel grows much larger, or accept it as a
later rewrite.
