# The FAT16 driver, on the kernel's RAM disk, used through the VFS like the kernel does.
TEST_SOURCES := kernel/fs/kFat.cpp kernel/fs/kVfs.cpp kernel/fs/kRamDisk.cpp kernel/fs/kBlockCache.cpp common/base/utf8.c
