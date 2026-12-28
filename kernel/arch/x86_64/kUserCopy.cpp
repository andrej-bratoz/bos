#include "arch/x86_64/kUserCopy.h"

extern "C" const uint64_t user_copy_fixups[], user_copy_fixups_end[];

namespace kernel::arch {
    bool fix_user_copy_fault(InterruptFrame* frame) {
        for (const uint64_t* f = user_copy_fixups; f < user_copy_fixups_end; f += 2)
            if (frame->rip == f[0]) {
                frame->rip = f[1];
                return true;
            }
        return false;
    }
}
