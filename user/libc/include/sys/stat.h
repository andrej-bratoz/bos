#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned mode_t;
int mkdir(const char* path, mode_t mode);       /* mode is ignored: FAT has no permissions */

#ifdef __cplusplus
}
#endif
