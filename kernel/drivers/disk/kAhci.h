#pragma once
#include "fs/kBlockDevice.h"

// SATA disks behind an AHCI controller. One command at a time per disk. While it
// runs, the thread that asked sleeps and others run: the controller interrupts
// (by MSI) when it is done. Without MSI, the CPU polls instead.
namespace kernel::ahci {
    void init();                        // finds all controllers and their disks
    int  disk_count();
    fs::BlockDevice& disk(int index);
}
