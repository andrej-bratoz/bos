#pragma once
#include <stddef.h>
#include <stdint.h>

// Reaching a program's memory from the kernel. Addresses come from the program,
// so the kernel never just dereferences them: these functions copy, and if a
// page isn't there (or is read-only), the page fault ends the copy and they
// report it, instead of the kernel crashing. Checking first with the page
// tables would be no good: another thread may unmap the memory in between, and
// with demand paging or copy-on-write, a page that isn't mapped yet can be fine.
//
// They may be called with interrupts off, and with locks held.
namespace kernel::mm {
    // Is all of [address, address + size) where programs live? Says nothing
    // about whether it is mapped: for an early "no" only.
    bool is_user_range(uint64_t address, uint64_t size);

    bool copy_to_user(uint64_t to, const void* from, size_t size);
    bool copy_from_user(void* to, uint64_t from, size_t size);

    // Returns the length, or -BOS_EFAULT, or -BOS_EINVAL if it doesn't fit.
    int copy_string_from_user(uint64_t from, char* to, size_t capacity);
}
