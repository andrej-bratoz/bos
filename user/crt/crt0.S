# Where every program starts. The kernel passes argc in rdi and argv in rsi.
.section .text
.global _start
_start:
    call __libc_start       # runs main(), then exits; never returns
    ud2

.section .note.GNU-stack, "", @progbits
