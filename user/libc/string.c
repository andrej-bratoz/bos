/* The rest of string.h is in common/base/cstring.c, shared with the kernel. */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

char* strdup(const char* s) {
    size_t n = strlen(s) + 1;
    char* copy = malloc(n);
    return copy ? memcpy(copy, s, n) : NULL;
}

char* strerror(int error) {
    switch (error) {
    case 0:       return "no error";
    case ENOENT:  return "no such file";
    case ESRCH:   return "no such process or thread";
    case EINTR:   return "interrupted";
    case EIO:     return "disk error";
    case ENOEXEC: return "not a program";
    case EBADF:   return "bad file descriptor";
    case ECHILD:  return "no such child process";
    case EAGAIN:  return "try again";
    case ENOMEM:  return "out of memory";
    case EACCES:  return "file is read-only";
    case EFAULT:  return "bad address";
    case EBUSY:   return "in use";
    case EEXIST:  return "already exists";
    case EXDEV:   return "on another volume";
    case ENOTDIR: return "not a directory";
    case EISDIR:  return "is a directory";
    case EINVAL:  return "invalid argument";
    case EMFILE:  return "too many open files";
    case ENOSPC:  return "disk full";
    case EROFS:   return "read-only volume";
    case ENOTEMPTY: return "directory is not empty";
    case ENOSYS:  return "no such system call";
    case ETIMEDOUT: return "timed out";
    default:      return "unknown error";
    }
}
