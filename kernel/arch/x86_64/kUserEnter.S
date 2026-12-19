# The switch between the kernel and ring 3. See docs/LEARNING.md, "Programs".

.section .bss
.balign 8
saved_kernel_rsp:
    .quad 0

.section .text

# int user_enter(rip, rsp, argc, argv)
# There is no "call ring 3" instruction. We build the stack frame an interrupt
# from ring 3 would have left, and "return" to it with iretq.
.global user_enter
user_enter:
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, saved_kernel_rsp(%rip)

    pushq $0x1B             # SS  = kUserData
    pushq %rsi              # RSP
    pushq $0x202            # RFLAGS: interrupts on
    pushq $0x23             # CS  = kUserCode
    pushq %rdi              # RIP

    movq %rdx, %rdi         # argc
    movq %rcx, %rsi         # argv
    # don't leak kernel values
    xorl %eax, %eax
    xorl %ebx, %ebx
    xorl %ecx, %ecx
    xorl %edx, %edx
    xorl %ebp, %ebp
    xorl %r8d, %r8d
    xorl %r9d, %r9d
    xorl %r10d, %r10d
    xorl %r11d, %r11d
    xorl %r12d, %r12d
    xorl %r13d, %r13d
    xorl %r14d, %r14d
    xorl %r15d, %r15d
    iretq

# [[noreturn]] void user_leave(int code)
# Drops the interrupt stack and continues where user_enter was called.
.global user_leave
user_leave:
    cli
    movq saved_kernel_rsp(%rip), %rsp
    movl $0x10, %eax        # an interrupt from ring 3 leaves SS null
    movl %eax, %ss
    movl %edi, %eax
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    sti
    ret

.section .note.GNU-stack, "", @progbits
