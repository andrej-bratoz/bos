#pragma once
#include <stddef.h>
#include <base/cstring.h>      /* mem... and most of str... */

#ifdef __cplusplus
extern "C" {
#endif

char*  strdup(const char* s);
char*  strerror(int error);

#ifdef __cplusplus
}
#endif
