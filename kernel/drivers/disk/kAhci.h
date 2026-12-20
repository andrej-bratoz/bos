#pragma once
#include "fs/kBlockDevice.h"

// SATA disks behind an AHCI controller. One command at a time, and the CPU waits
// for it by polling: simple, and nothing else can run in the middle of a file operation.
namespace kernel::ahci {
    void init();                        // finds all controllers and their disks
    int  disk_count();
    fs::BlockDevice& disk(int index);
}
