#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned mode_t;
int mkdir(const char* path, mode_t mode);       /* mode is ignored: FAT has no permissions */

#define S_IFMT   0170000
#define S_IFDIR  0040000
#define S_IFREG  0100000
#define S_ISDIR(m)  (((m) & S_IFMT) == S_IFDIR)
#define S_ISREG(m)  (((m) & S_IFMT) == S_IFREG)

struct stat {
    mode_t  st_mode;        /* S_IFDIR or S_IFREG, plus 0444 or 0666 (read-only or not) */
    int64_t st_size;        /* bytes; 0 for folders */
    int64_t st_mtime;       /* last change, as time() counts; 0 = unknown */
};

/* 0, or -1 with errno set. bos_file_info (bos.h, file_info) has the same and the name. */
int stat(const char* path, struct stat* out);

#ifdef __cplusplus
}
#endif
