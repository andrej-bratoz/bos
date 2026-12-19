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
#define EFAULT  BOS_EFAULT
#define EBUSY   BOS_EBUSY
#define EISDIR  BOS_EISDIR
#define EINVAL  BOS_EINVAL
#define EMFILE  BOS_EMFILE
#define ENOSYS  BOS_ENOSYS
#define ETIMEDOUT BOS_ETIMEDOUT
