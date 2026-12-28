#pragma once
#include <stddef.h>
#include "arch/x86_64/kIdt.h"

namespace kernel::arch {
    // Copies `count` bytes; returns how many it did not, because of a page fault.
    // Only for addresses in programs' memory: use mm::copy_to_user and friends.
    extern "C" size_t user_copy(void* to, const void* from, size_t count);

    // From the page fault handler, for a fault in the kernel: if it happened in
    // user_copy, makes the frame continue at its fixup and returns true.
    bool fix_user_copy_fault(InterruptFrame* frame);
}
