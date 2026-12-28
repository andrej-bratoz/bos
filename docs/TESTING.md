# Unit tests

Kernel and `common/` code can be tested on Linux, without booting BinkOS:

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

## Writing tests

    #include "test.h"
    #include "fs/kFat.h"            // the kernel/, common/ and include/ paths work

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
