#pragma once

namespace kernel::syscall {
    // Open int 0x80 to ring 3. Numbers and arguments: include/bos/syscall.h.
    void init();
}
