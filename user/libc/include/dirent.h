/* Reading folders, the usual way:

       DIR* d = opendir("/docs");
       struct dirent* e;
       while ((e = readdir(d)))
           printf("%s%s\n", e->d_name, e->d_type == DT_DIR ? "/" : "");
       closedir(d);
*/
#pragma once
#include <bos/file.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DT_UNKNOWN 0
#define DT_DIR     4
#define DT_REG     8

struct dirent {
    char          d_name[13];   /* 8.3, upper case */
    unsigned char d_type;       /* DT_DIR or DT_REG */
    struct bos_file_info d_info; /* size and date too, without calling stat */
};

typedef struct DIR DIR;

DIR*           opendir(const char* path);  /* NULL with errno set (ENOENT, ENOTDIR) */
struct dirent* readdir(DIR* d);            /* NULL at the end, or on an error (errno set) */
void           rewinddir(DIR* d);
int            closedir(DIR* d);

#ifdef __cplusplus
}
#endif
