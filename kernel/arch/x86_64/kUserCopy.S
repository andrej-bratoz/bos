# Copying from and to programs' memory, which may fault. See mm/kUserMemory.h.
.section .text

# size_t user_copy(void* to, const void* from, size_t count)
# Returns how many bytes it did NOT copy: 0, unless a page fault stopped it.
# Then the fault handler continues at the matching fixup (user_copy_fixups),
# where RCX still holds what was left, since "rep movsb" counts it down.
.global user_copy
user_copy:
    movq %rdx, %rcx
user_copy_access:
    rep movsb
    xorl %eax, %eax
    ret
user_copy_fixup:
    movq %rcx, %rax
    ret

# Pairs of (instruction that may fault, where to go instead).
.section .rodata
.balign 8
.global user_copy_fixups, user_copy_fixups_end
user_copy_fixups:
    .quad user_copy_access, user_copy_fixup
user_copy_fixups_end:
