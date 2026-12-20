#include "proc/kElf.h"
#include <bos/error.h>
#include "base/cstring.h"
#include "mm/kMemory.h"
#include "mm/kVmm.h"
#include "proc/kProcess.h"

namespace {
    struct ElfHeader {
        uint8_t  ident[16];
        uint16_t type, machine;
        uint32_t version;
        uint64_t entry, program_headers, section_headers;
        uint32_t flags;
        uint16_t header_size, ph_entry_size, ph_count, sh_entry_size, sh_count, sh_names;
    };
    static_assert(sizeof(ElfHeader) == 64);

    struct ProgramHeader {
        uint32_t type, flags;
        uint64_t offset, vaddr, paddr, file_size, mem_size, align;
    };
    static_assert(sizeof(ProgramHeader) == 56);

    constexpr uint8_t  kMagic[7]     = { 0x7F, 'E', 'L', 'F', 2, 1, 1 };  // 64-bit, little endian, v1
    constexpr uint16_t kTypeExec     = 2;       // fixed address, not position independent
    constexpr uint16_t kMachineX8664 = 62;
    constexpr uint32_t kSegmentLoad  = 1;
    constexpr uint32_t kFlagExec     = 1;
    constexpr uint32_t kFlagWrite    = 2;
}

namespace kernel::proc {
    int elf_load(const uint8_t* file, size_t size, LoadedImage* out) {
        using namespace kernel::mm;
        ElfHeader h;
        if (size < sizeof(h))
            return -BOS_ENOEXEC;
        memcpy(&h, file, sizeof(h));
        if (memcmp(h.ident, kMagic, sizeof(kMagic)) != 0 || h.type != kTypeExec ||
            h.machine != kMachineX8664 || h.ph_entry_size != sizeof(ProgramHeader) ||
            h.entry >= kUserImageEnd || h.program_headers > size ||
            h.ph_count * sizeof(ProgramHeader) > size - h.program_headers)
            return -BOS_ENOEXEC;

        uint64_t image_end = 0;
        for (int i = 0; i < h.ph_count; i++) {
            ProgramHeader ph;
            memcpy(&ph, file + h.program_headers + i * sizeof(ph), sizeof(ph));
            if (ph.type != kSegmentLoad || ph.mem_size == 0)
                continue;
            // Never trust the file: check everything before using it, without overflowing.
            if (ph.file_size > ph.mem_size || ph.offset > size || ph.file_size > size - ph.offset ||
                ph.vaddr < kUserImageBase || ph.vaddr >= kUserImageEnd ||
                ph.mem_size > kUserImageEnd - ph.vaddr)
                return -BOS_ENOEXEC;

            uint32_t flags = kMapRead;
            if (ph.flags & kFlagWrite) flags |= kMapWrite;
            if (ph.flags & kFlagExec)  flags |= kMapExec;

            uint64_t first = align_down(ph.vaddr, kPageSize);
            uint64_t end   = align_up(ph.vaddr + ph.mem_size, kPageSize);
            int error = user_alloc(first, end - first, flags);
            if (error)
                return error;

            // Copy through the HHDM: the program's own mapping may be read-only.
            for (uint64_t done = 0; done < ph.file_size; ) {
                uint64_t phys, virt = ph.vaddr + done;
                uint64_t n = kPageSize - virt % kPageSize;
                if (n > ph.file_size - done)
                    n = ph.file_size - done;
                if (!vmm_translate(virt, &phys))
                    return -BOS_EFAULT;
                memcpy(phys_to_virt(phys), file + ph.offset + done, n);
                done += n;
            }
            if (end > image_end)
                image_end = end;
        }
        if (image_end == 0)
            return -BOS_ENOEXEC;
        *out = { h.entry, image_end };
        return 0;
    }
}
