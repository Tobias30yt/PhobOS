.text
.globl handoff
handoff:
    cli
    cld
    mov %r8, %rsp
    and $-16, %rsp
    mov %rdx, %rdi
    jmp *%rcx
