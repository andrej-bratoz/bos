#include "mm/kUserMemory.h"
#include <bos/error.h>
#include "arch/x86_64/kUser.h"
#include "arch/x86_64/kUserCopy.h"
#include "mm/kMemory.h"

namespace kernel::mm {
    bool is_user_range(uint64_t address, uint64_t size) {
        return address < arch::kUserEnd && size <= arch::kUserEnd - address;
    }

    bool copy_to_user(uint64_t to, const void* from, size_t size) {
        return is_user_range(to, size) && arch::user_copy((void*)to, from, size) == 0;
    }

    bool copy_from_user(void* to, uint64_t from, size_t size) {
        return is_user_range(from, size) && arch::user_copy(to, (const void*)from, size) == 0;
    }

    int copy_string_from_user(uint64_t from, char* to, size_t capacity) {
        // A page at a time: past the '\0', the rest of its page is there too.
        size_t done = 0;
        while (done < capacity) {
            uint64_t at = from + done;
            size_t n = kPageSize - at % kPageSize;
            if (n > capacity - done)
                n = capacity - done;
            if (!copy_from_user(to + done, at, n))
                return -BOS_EFAULT;
            for (size_t i = 0; i < n; i++)
                if (!to[done + i])
                    return (int)(done + i);
            done += n;
        }
        return -BOS_EINVAL;
    }
}
