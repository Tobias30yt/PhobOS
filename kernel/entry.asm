bits 64
section .text.entry
global _start
extern kernel_main
extern __bss_start
extern __bss_end
_start:
    cli
    cld
    mov r12, rdi
    mov dx, 0x3f8
    mov al, 0x4b ; K: kernel entry
    out dx, al
    lgdt [rel gdtr]
    push qword 0x18
    lea rax, [rel .cs]
    push rax
    retfq
.cs:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor eax, eax
    mov fs, ax
    mov gs, ax
    ; x86-64 baseline: enable x87 and SSE/SSE2.
    mov rax, cr0
    and rax, ~((1 << 2) | (1 << 3))
    or rax, (1 << 1) | (1 << 5)
    mov cr0, rax
    mov rax, cr4
    or rax, (1 << 9) | (1 << 10)
    mov cr4, rax
    fninit
    ldmxcsr [rel default_mxcsr]
    mov dx, 0x3f8
    mov al, 0x46 ; F: FPU initialized
    out dx, al
    lea rdi, [rel __bss_start]
    lea rcx, [rel __bss_end]
    sub rcx, rdi
    xor eax, eax
    rep stosb
    and rsp, -16
    xor rbp, rbp
    mov rdi, r12
    call kernel_main
.halt:
    cli
    hlt
    jmp .halt
align 4
default_mxcsr: dd 0x1f80
align 8
gdt:
    dq 0, 0, 0x00cf92000000ffff, 0x00af9a000000ffff
gdtr:
    dw $-gdt-1
    dq gdt
