#pragma once
#include "fs/kFileSystem.h"

// The files of all mounted volumes, in one tree. This is what the kernel calls.
//
// Paths start at the root volume and use '/' or '\' between names: "/docs/a.txt".
// Another volume is mounted under a name in the root, and its files are under it:
// a volume mounted as "ext" holds "/ext/notes.txt". The mount points come first
// when the root is listed, and hide a file or folder of the root volume with that name.
//
// Nothing here knows which files are open, either: see fs::FileSystem.
namespace kernel::fs {
    // ---- volumes ---------------------------------------------------------------

    // Tries each driver in kVfs.cpp on `device`. The volume, or null if no driver knows it.
    FileSystem* probe(BlockDevice& device);

    // Puts a volume into the tree: at "" as the root, or under a name in the root.
    // -BOS_EEXIST if something is mounted there, -BOS_ENOSPC if the table is full.
    int mount(const char* at, FileSystem* volume);

    // probe() and mount(). False if no driver knows the device.
    bool mount_device(BlockDevice& device, const char* at);

    // Takes a volume out of the tree and returns it, or null if none is mounted
    // there. Its files must not be open. The caller deletes it.
    FileSystem* unmount(const char* at);

    // ---- files -----------------------------------------------------------------
    // As in fs::FileSystem, with whole paths.

    int find(const char* path, FileInfo* out);

    // Calls `visit` for every entry of a directory.
    int list(const FileInfo& directory, void (*visit)(const FileInfo& entry));
    int entry_at(const FileInfo& directory, uint32_t index, FileInfo* out);

    int     open(const char* path, File* out);
    int64_t read(File* file, void* out, size_t size);
    int     seek_end(File* file);

    int     create(const char* path, File* out);
    int64_t write(File* file, const void* data, size_t size);
    int     make_directory(const char* path);
    int     remove(const char* path);       // -BOS_EBUSY for a mount point
    int     rename(const char* from, const char* to);   // -BOS_EXDEV between volumes

    int flush();                            // all volumes
}
