bits 64

section .text

global irq0_stub
global irq1_stub
global irq12_stub
global isr_default_stub

extern timer_handler
extern keyboard_handler
extern mouse_handler

; ==========================================
; Save CPU registers
; ==========================================

; The CPU saved the return frame. The rest of these registers are, apparently, our problem.
%macro PUSH_REGISTERS 0

    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

%endmacro

; ==========================================
; Restore CPU registers
; ==========================================

%macro POP_REGISTERS 0

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

%endmacro

; ==========================================
; IRQ 0 - System Timer
; ==========================================

irq0_stub:

    PUSH_REGISTERS

    cld

    mov rbx, rsp
    and rsp, -16
    sub rsp, 512
    fxsave64 [rsp]
    fninit
    ldmxcsr [rel irq_mxcsr]

    call timer_handler

    fxrstor64 [rsp]
    mov rsp, rbx

    POP_REGISTERS

    iretq

; ==========================================
; IRQ 1 - PS/2 Keyboard
; ==========================================

irq1_stub:

    PUSH_REGISTERS

    cld

    mov rbx, rsp
    and rsp, -16
    sub rsp, 512
    fxsave64 [rsp]
    fninit
    ldmxcsr [rel irq_mxcsr]

    call keyboard_handler

    fxrstor64 [rsp]
    mov rsp, rbx

    POP_REGISTERS

    iretq

; ==========================================
; IRQ 12 - PS/2 Mouse
; ==========================================

irq12_stub:

    PUSH_REGISTERS

    cld

    mov rbx, rsp
    and rsp, -16
    sub rsp, 512
    fxsave64 [rsp]
    fninit
    ldmxcsr [rel irq_mxcsr]

    call mouse_handler

    fxrstor64 [rsp]
    mov rsp, rbx

    POP_REGISTERS

    iretq

; ==========================================
; Default interrupt handler
; ==========================================

isr_default_stub:

    cli

.halt:

    hlt
    jmp .halt

align 4
irq_mxcsr: dd 0x1f80

section .note.GNU-stack noalloc noexec nowrite progbits