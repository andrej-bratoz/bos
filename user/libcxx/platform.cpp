// The user-space side of common/platform.h.
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>

namespace platform {
    void* alloc_zeroed(size_t size) { return calloc(size, 1); }
    void  free(void* p)             { ::free(p); }

    void fatal(const char* message) {
        fprintf(stderr, "%s\n", message);
        abort();
    }

    
}
