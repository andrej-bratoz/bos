/* Flags for open(). One of the first three, plus any of the others. */
#pragma once
#include <bos/syscall.h>
#include <unistd.h>

#define O_RDONLY BOS_O_RDONLY
#define O_WRONLY BOS_O_WRONLY
#define O_RDWR   BOS_O_RDWR
#define O_CREAT  BOS_O_CREAT
#define O_EXCL   BOS_O_EXCL
#define O_TRUNC  BOS_O_TRUNC
#define O_APPEND BOS_O_APPEND
