# Switching between threads. See docs/LEARNING.md, "Processes and threads".
.section .text

# void context_switch(uint64_t* save_sp, uint64_t load_sp)
# The caller expects these six registers to survive a call; all others it has
# saved itself. The return address is on the stack too, so after changing RSP
# "ret" continues wherever the other thread called context_switch.
.global context_switch
context_switch:
    pushq %rbx
    pushq %rbp
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, (%rdi)
    movq %rsi, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbp
    popq %rbx
    ret

# A new user thread arrives here, with an InterruptFrame on its stack.
.global user_thread_start
user_thread_start:
    call sched_user_thread_started
    jmp isr_return          # kIsr.S

.section .note.GNU-stack, "", @progbits
