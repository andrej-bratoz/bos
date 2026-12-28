# Filesystems

The kernel reads and writes files through one interface, so FAT16 is only one
driver of possibly many. This page is about adding another one.

## The layers

    syscalls, the prompt, program loading
            │  fs::find, fs::open, fs::read, ...    (fs/kVfs.h)
            ▼
    VFS: the mount table, paths, rules that hold for every driver
            │  FileSystem::find, ::open, ::read, ... (fs/kFileSystem.h)
            ▼
    drivers: Fat16 (fs/kFat.cpp), yours
            │  BlockCache::read, ::overwrite         (fs/kBlockCache.h)
            ▼
    the cache: blocks used lately, written back at flush
            │  BlockDevice::read, ::write            (fs/kBlockDevice.h)
            ▼
    RAM disk, AHCI disk, a partition of one

- **`fs/kBlockDevice.h`**: numbered sectors of `sector_size()` bytes: 512 on
  most disks, 4096 on some.
- **`fs/kBlockCache.h`**: what a driver reads and writes through, in blocks of
  its own size (FAT's sector, ext2's 1-4 KiB block), each a whole number of
  the device's sectors.
- **`fs/kFileSystem.h`**: `FileSystem`, the class a driver derives from, and
  `FileInfo` and `File`, the records it fills in. Read the comments there: they
  are the contract.
- **`fs/kVfs.h`**: what the rest of the kernel calls. It finds the volume of a
  path, cleans the path up and calls that volume's driver.

## What the VFS does for a driver

- **Paths.** A driver gets a path relative to its own root, with single `/`:
  `docs/notes.txt`, or `""` for the root. Separators (`/` or `\`), doubled or
  trailing ones, and the mount point are dealt with before.
- **Mount points.** The root of the tree is one volume. Others are mounted under
  a name in it: `fs::mount("ext", volume)` makes `/ext/...` its files. They are
  listed first in `dir /`, and `remove` or `rename` of one gives `EBUSY`.
- **Moving between volumes** gives `EXDEV` without asking the driver.
- **`FileInfo::volume`** is set on every FileInfo it hands out, and the name of
  a volume's root becomes its mount name.
- **Read-only.** `FileSystem` has `create`, `write`, `make_directory`, `remove`
  and `rename` already, returning `-BOS_EROFS`. A driver that only reads doesn't
  override them.

What stays with the driver: how names compare (FAT ignores the case of A-Z),
which characters a name may have, and everything on the disk.

## What a driver must do

| Method | |
|---|---|
| `type()` | a short name for messages: `"FAT16"` |
| `find(path, out)` | describe a file or directory; `""` is the root |
| `entry_at(dir, i, out)` | the i-th entry of a directory; 1 = found, 0 = no more |
| `open(path, out)` | a `File` at position 0; `EISDIR` for a directory |
| `read(file, out, size)` | from `file->position`, which moves on |
| `seek_end(file)` | `file->position` to the end, for appending |

And, to write: `create`, `write`, `make_directory`, `remove`, `rename`, `flush`.

Fill in a `FileInfo` like this:

- `name`, `directory`, `read_only`, `size`, and `modified` (year 0 if unknown).
- `id`: different for every file of the volume, and the same each time for one
  file. The kernel compares it to tell whether a file is open already. FAT uses
  the place of the directory entry; a filesystem with inodes would use the inode
  number. The root needs one too.
- `driver_data`: anything the driver needs to find the file again from the
  `FileInfo` alone, without a path. `entry_at` gets a directory as a `FileInfo`,
  and `read` gets the `File` that `open` filled in. FAT keeps the first cluster here.
- Leave `volume` alone: the VFS sets it.

`File::cursor` is the driver's to keep where it is in a file, so `read` needn't
start over each time (FAT: the current cluster).

Errors are the negative `BOS_E...` codes of `include/bos/error.h`: `ENOENT`,
`ENOTDIR`, `EISDIR`, `EINVAL` for a bad name, `EIO` for anything that doesn't
make sense on the disk.

## Reading and writing blocks

Give each volume a `BlockCache` of its block size, made in the probe function
once the superblock says what that is. Then:

    BlockCache::Block b = m_cache->read(inode_table + n / per_block);
    if (!b)
        return -BOS_EIO;
    Inode* inode = &b.as<Inode>()[n % per_block];
    inode->size = 0;
    b.changed();

- A `Block` holds its block in memory until it goes out of scope (or
  `release()`). Hold a few at a time, not hundreds: the cache has a fixed number
  of blocks, and `read` fails if every one is held.
- `overwrite(n)` instead of `read(n)` when the whole block is about to be
  replaced, e.g. a new data block: it isn't read from the disk first.
- Changed blocks reach the disk at `flush()`, and earlier if the cache needs
  room. So the order on the disk isn't the order of the changes: a driver that
  needs one (write the data before the inode that points to it) calls `flush()`
  in between. `FileSystem::flush()` must flush the cache. The kernel calls it
  after a remove, rename or new folder, when a file that was written to is
  closed, and after each change the prompt makes.
- The cache isn't locked: the VFS calls a volume's driver only with its lock
  held (`kernel::Mutex`), and the device may sleep while it reads.

The read data a driver hands out goes into kernel memory: `FileObject` copies it
to programs, so a driver never sees a program's address.

## Plugging a driver in

1. Write `fs/kYourFs.cpp` with a class derived from `FileSystem`, and a probe
   function that reads the device's superblock (or boot sector, or whatever
   tells your filesystem apart) and returns a new volume, or null:

       FileSystem* probe_yourfs(BlockDevice& device);

   It is asked about every device and partition, so it should say no quickly
   and quietly to anything that isn't its own.
2. Add it to `kDrivers` at the top of `fs/kVfs.cpp`. That's all: the boot code
   (`fs::mount_device`) and the partition scan (`fs::mount_partition`) try every
   driver there.
3. To have it somewhere other than the root, mount it under a name: for example a
   second partition or disk with `fs::mount_partition(disk, "ext")` in `core/kMain.cpp`.

Nothing above the VFS changes: programs, `dir`, `type`, `copy` and the rest
work on the new filesystem as they are.

## Testing it

`make test` runs unit tests on Linux (see [TESTING.md](TESTING.md)):

- `test/vfs/tree_fs.h` is a complete read-only driver in about 100 lines, on
  a list of paths in memory. It is the smallest example of the interface.
- `test/vfs/` tests the VFS rules with it.
- `test/fat/` tests FAT16 on a disk image in memory, through `fs::`, and lets
  `fsck.fat` and mtools check the result. A new driver can do the same with
  its own tools: make an image, mount it with your probe function, compare.
  Flush first: until then the image may not have the changes (`Volume::flush`).
- `test/blockcache/` tests the cache on a disk that counts what it is asked.
