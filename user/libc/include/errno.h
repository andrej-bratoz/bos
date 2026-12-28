#pragma once
#include <bos/error.h>

#ifdef __cplusplus
extern "C" {
#endif
extern __thread int errno;      /* every thread has its own */
#ifdef __cplusplus
}
#endif

#define ENOENT  BOS_ENOENT
#define ESRCH   BOS_ESRCH
#define EINTR   BOS_EINTR
#define EIO     BOS_EIO
#define ENOEXEC BOS_ENOEXEC
#define EBADF   BOS_EBADF
#define ECHILD  BOS_ECHILD
#define EAGAIN  BOS_EAGAIN
#define ENOMEM  BOS_ENOMEM
#define EACCES  BOS_EACCES
#define EFAULT  BOS_EFAULT
#define EBUSY   BOS_EBUSY
#define EEXIST  BOS_EEXIST
#define EXDEV   BOS_EXDEV
#define ENOTDIR BOS_ENOTDIR
#define EISDIR  BOS_EISDIR
#define EINVAL  BOS_EINVAL
#define EMFILE  BOS_EMFILE
#define ENOSPC  BOS_ENOSPC
#define EROFS   BOS_EROFS
#define ENOSYS  BOS_ENOSYS
#define ENOTEMPTY BOS_ENOTEMPTY
#define ETIMEDOUT BOS_ETIMEDOUT
