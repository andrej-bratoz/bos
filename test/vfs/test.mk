# The VFS: mount points, paths and errors, on a small fake driver (tree_fs.h).
# FAT is in too, for probe().
TEST_SOURCES := kernel/fs/kVfs.cpp kernel/fs/kFat.cpp kernel/fs/kRamDisk.cpp kernel/fs/kBlockCache.cpp common/base/utf8.c
