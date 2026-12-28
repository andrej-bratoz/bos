/* Error codes, shared by the kernel and user programs. System calls return
 * them negated. Values match the usual Unix ones. */
#pragma once

#define BOS_ENOENT    2     /* no such file */
#define BOS_ESRCH     3     /* no such process or thread */
#define BOS_EINTR     4     /* interrupted (Ctrl+C) */
#define BOS_EIO       5     /* disk error */
#define BOS_ENOEXEC   8     /* not a program we can run */
#define BOS_EBADF     9     /* bad file descriptor */
#define BOS_ECHILD   10     /* no such child process */
#define BOS_EAGAIN   11     /* limit reached, or the value had changed already */
#define BOS_ENOMEM   12     /* out of memory */
#define BOS_EACCES   13     /* file is read-only */
#define BOS_EFAULT   14     /* pointer outside the program's memory */
#define BOS_EBUSY    16     /* in use, by another process or an open file */
#define BOS_EEXIST   17     /* there is one with that name already */
#define BOS_EXDEV    18     /* on another volume: rename can't move it there */
#define BOS_ENOTDIR  20     /* not a directory */
#define BOS_EISDIR   21     /* is a directory */
#define BOS_EINVAL   22     /* invalid argument */
#define BOS_EMFILE   24     /* too many open files */
#define BOS_ENOSPC   28     /* disk or root directory full */
#define BOS_EROFS    30     /* the volume can only be read */
#define BOS_ENOSYS   38     /* no such system call */
#define BOS_ENOTEMPTY 39    /* directory is not empty */
#define BOS_ETIMEDOUT 110   /* time ran out */
