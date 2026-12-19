#pragma once
#include <bos/error.h>

#ifdef __cplusplus
extern "C" {
#endif
extern int errno;
#ifdef __cplusplus
}
#endif

#define ENOENT  BOS_ENOENT
#define EINTR   BOS_EINTR
#define EIO     BOS_EIO
#define ENOEXEC BOS_ENOEXEC
#define EBADF   BOS_EBADF
#define ENOMEM  BOS_ENOMEM
#define EFAULT  BOS_EFAULT
#define EISDIR  BOS_EISDIR
#define EINVAL  BOS_EINVAL
#define EMFILE  BOS_EMFILE
#define ENOSYS  BOS_ENOSYS
