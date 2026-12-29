# Unit tests

Kernel, `common/` and library (`user/libex`) code can be tested on Linux, without booting BinkOS:

    make test                       build and run all tests
    make test T=fat                 only the programs in test/fat
    make test T=fat F=rename        only its tests with "rename" in their name

`make test` fails if a test fails. Tests are built with the host `g++` and with
AddressSanitizer and UBSan, so a memory error or undefined behaviour in the
code under test fails the run too, with a report of where it happened.

## Layout

    test/
      support/        the framework (test.h), the runner (main.cpp), fakes
      blockcache/     the block cache, on a disk that counts what it is asked
      fat/            one test program: test/fat -> _build/test/fat
        test.mk       which files from the tree it tests
        *.cpp         the tests
      keyboard/       every keyboard layout, dead keys, and that the font has their characters
      utf8/           the UTF-8 encoder and decoder, also on random bytes
      vfs/            mount points and paths, on a small fake driver

Every folder in `test/` except `support/` is one test program. It is built from
its own `.cpp` files plus the files its `test.mk` lists, relative to the top of
the tree:

    # test/fat/test.mk
    TEST_SOURCES := kernel/fs/kFat.cpp kernel/fs/kVfs.cpp kernel/fs/kRamDisk.cpp kernel/fs/kBlockCache.cpp

Don't list `common/base/cstring.c`: the host's C library has those functions.
Don't list headers either: only `.c` and `.cpp` files.

A library from `user/libex` is named instead, like `APP_LIBS` in a program's
`app.mk`; all its `.c` and `.cpp` files are compiled into the test (its
`lib.mk` is not read):

    # test/strutil/test.mk
    TEST_LIBS := strutil

Its headers are found as in programs, `#include <strutil/strutil.h>`. Two
things differ from BinkOS:

- **The C library is the host's.** Code that calls BinkOS itself (`bos.h`:
  `spawn`, `file_info`, `get_event`...) doesn't link. Keep that in a separate
  file of the library, or in the program, and test the rest.
- **The tests are C++.** A C library's header needs `extern "C"` around its
  declarations, or the link fails with `undefined reference`:

      #ifdef __cplusplus
      extern "C" {
      #endif
      ...
      #ifdef __cplusplus
      }
      #endif

A program in `user/apps` can't be linked into a test as a whole, because it has
a `main` and so has the test runner. Move what you want to test into a library,
or list the program's other files in `TEST_SOURCES`.

## Writing tests

    #include "test.h"
    #include "fs/kFat.h"            // the kernel/, common/, include/ and user/libex paths work

    TEST(rename_keeps_the_contents) {
        ...
        CHECK(condition);           // records a failure and goes on
        CHECK_EQ(actual, expected); // shows both values if they differ; strings by contents
        REQUIRE(condition);         // records a failure and ends this test
        SKIP("mtools isn't installed");   // ends it without failing
    }

Tests run in the order they are written, each on its own: don't let one depend
on what another left behind. Kernel code often keeps global state (the VFS
has one mount table), so set it up again in every test.

## Debugging a test

Every test folder is a Linux program, `_build/test/<folder>`, that runs its
tests one after the other in one process; its argument is the `F=` filter.
Each `TEST(name)` is a function `test_name`, so `break test_name` stops there.

LeakSanitizer doesn't work under a debugger (ptrace), and `-O1` hides some
variables, so build a debug version first:

    make test DEBUG=1 T=fat                 -O0, no sanitizers, in _build/test-debug
    gdb --args _build/test-debug/fat rename (or gf2, or any gdb front end)

To keep AddressSanitizer while debugging, turn only the leak check off and
stop where it reports an error:

    ASAN_OPTIONS=detect_leaks=0 gdb --args _build/test/fat rename
    (gdb) break __asan::ReportGenericError

## Fakes for the hardware

Kernel code that needs the hardware gets a stand-in from `test/support/`:

| Fake | What it does | Control it with (`fakes.h`) |
|------|--------------|-----------------------------|
| `kernel::rtc::read` | a fixed date, 2026-01-02 03:04:06 | `test::set_clock(date, present)` |
| `kernel::debug::SerialPrinter` | prints nothing | `test::set_serial_output(true)`, or `BOS_TEST_VERBOSE=1` |
| `kernel::Mutex` | counts, for one thread | `test::held_mutexes()` |

The fakes are in an archive, so the linker only takes one if nothing else
provides it: a test that lists the real file in `TEST_SOURCES` gets the real one.
For something new the kernel needs, add a `fake_<name>.cpp` there.

## The FAT tests

`test/fat/volume.h` gives each test a freshly formatted 16 MiB FAT16 volume in
memory, on the kernel's own `RamDisk`, with helpers to write, read and list
files. Two kinds of check use outside tools, and the test is skipped if the
tool is missing:

- `fsck_clean()` runs `fsck.fat -n` on the image (package `dosfstools`) and shows
  what it finds.
- `mtools(...)` runs an mtools command on it, to check that other systems read
  what BinkOS writes and the other way round. mtools also builds the disk image.

The driver writes through a cache (`fs/kBlockCache.h`), so the image only has
the changes after a flush. These helpers flush first; a test that looks at
`image` itself calls `v.flush()`, and `v.remount()` after changing it.
