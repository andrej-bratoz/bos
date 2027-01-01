# BinkOS

A small x86_64 operating system: boots to a text prompt, and runs programs in ring 3.
C, assembly, questionable life choices, and plenty of pair-programming from Claude Code.

## Running it

```
make run
```

This builds everything and starts QEMU with a hard disk attached: the file `hdd.img`,
created the first time. **Whatever you save in BinkOS is still there the next time you run
it.** After a change to the code, use the same command: it puts the new kernel and
programs on the disk and leaves your own files alone.

`./run_qemu.sh` does the same. Extra arguments go to QEMU: `./run_qemu.sh -display none`.

## Starting over with an empty disk

```
make run NEW_DISK=1
```

**This deletes everything you saved in BinkOS**, creates a fresh disk and starts from it.
Close QEMU first. Use it once: the next plain `make run` keeps this new disk.

| | Wipe and run | Only wipe |
|---|---|---|
| make | `make run NEW_DISK=1` | `make new-hdd` |
| script | `./run_qemu.sh --new-disk` | |

To keep the old disk, copy it first: `cp hdd.img backup.img`. Copy it back to return to it.
`make clean` doesn't touch the disk.

## Running without a hard disk

`make run-cd` starts from the CD image. Saving works, but is forgotten when you close QEMU.

## More

- [docs/PROGRAMS.md](docs/PROGRAMS.md): how to write programs, with examples
- [docs/API.md](docs/API.md): every function a program can call
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): how the system is organised, and what has been built
- [docs/ROADMAP.md](docs/ROADMAP.md): ideas for what to build next, by difficulty, with instructions
- [docs/LEARNING.md](docs/LEARNING.md): how the code works, and what to read about it
- [docs/TESTING.md](docs/TESTING.md): unit tests, run on Linux with `make test`
- [docs/FILESYSTEMS.md](docs/FILESYSTEMS.md): how files reach a filesystem driver, and how to add one

## License

BinkOS is under the [MIT License](LICENSE): use, change and share it freely, as long as
the copyright notice stays with it. That covers everything except the code from others below.

## Code from others

Each of these keeps its own license, in a file next to it:

| What | Where | License |
|---|---|---|
| [Limine](https://github.com/limine-bootloader/limine), the bootloader | `boot/limine/` | BSD 2-clause: `boot/limine/LICENSE` |
| Limine's protocol header | `kernel/boot/limine.h` | 0BSD, stated at its top |
| [Terminus Font](https://terminus-font.sourceforge.net/): the console font is a subset of it, so it is called `g_font_console16`, not Terminus (the license reserves that name) | `common/gfx/fonts/` | SIL Open Font License 1.1: `common/gfx/fonts/LICENSE-TerminusFont.txt` |
| [c-vector](https://github.com/eteran/c-vector), a growable array | `user/libex/sys/ext/cvector.h` | MIT: `user/libex/sys/ext/licenses/LICENSE-cvector.txt` |

When you add more, put its license file beside it and a line here.

## AI Assistance
This hobby OS was built with a lot of help from Claude Code. While it won't be shipping to any devices this century, Claude proved to be a great pair-programming companion for tackling low-level headaches - with a human still steering the ship and debugging the crashes.