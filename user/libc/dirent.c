#include <bos.h>
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct DIR {
    int           index;
    struct dirent entry;        /* what readdir returns; overwritten by the next call */
    char          path[];
};

DIR* opendir(const char* path) {
    struct bos_file_info info;
    if (file_info(path, &info) < 0)
        return NULL;
    if (!info.directory) {
        errno = ENOTDIR;
        return NULL;
    }
    size_t length = strlen(path);
    DIR* d = malloc(sizeof(DIR) + length + 1);
    if (!d) {
        errno = ENOMEM;
        return NULL;
    }
    d->index = 0;
    memcpy(d->path, path, length + 1);
    return d;
}

struct dirent* readdir(DIR* d) {
    struct dirent* e = &d->entry;
    if (read_dir(d->path, d->index, &e->d_info) != 1)
        return NULL;
    d->index++;
    memcpy(e->d_name, e->d_info.name, sizeof(e->d_name));
    e->d_type = e->d_info.directory ? DT_DIR : DT_REG;
    return e;
}

void rewinddir(DIR* d) {
    d->index = 0;
}

int closedir(DIR* d) {
    free(d);
    return 0;
}
