/* Error codes, shared by the kernel and user programs. System calls return
 * them negated. Values match the usual Unix ones. */
#pragma once

#define BOS_ENOENT    2     /* no such file */
#define BOS_EINTR     4     /* interrupted (Ctrl+C) */
#define BOS_EIO       5     /* disk error */
#define BOS_ENOEXEC   8     /* not a program we can run */
#define BOS_EBADF     9     /* bad file descriptor */
#define BOS_ENOMEM   12     /* out of memory */
#define BOS_EFAULT   14     /* pointer outside the program's memory */
#define BOS_EISDIR   21     /* is a directory */
#define BOS_EINVAL   22     /* invalid argument */
#define BOS_EMFILE   24     /* too many open files */
#define BOS_ENOSYS   38     /* no such system call */
