#pragma once
#include <stddef.h>
#include <stdint.h>

namespace kernel::proc {
    struct LoadedImage {
        uint64_t entry;
        uint64_t end;       // first page after the highest segment
    };

    // Map a static x86_64 ELF program into user memory. On failure returns
    // -BOS_E..., possibly with some pages mapped (vmm_destroy_user cleans up).
    int elf_load(const uint8_t* file, size_t size, LoadedImage* out);
}
