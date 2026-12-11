bits 16
org 0x8000

; ==========================================
; PhobOS Stage 2 Bootloader
; x86-64 Long Mode
; ==========================================

KERNEL_ADDRESS  equ 0x10000
KERNEL_LBA      equ 17
KERNEL_SECTORS  equ 512

BOOTINFO        equ 0x5000
VBE_INFO        equ 0x6000
VBE_CONTROLLER  equ 0x6200

TARGET_WIDTH    equ 1920
TARGET_HEIGHT   equ 1080
TARGET_BPP      equ 32

PML4_ADDRESS    equ 0x100000
PDPT_ADDRESS    equ 0x101000
PD_ADDRESS      equ 0x102000

STACK_ADDRESS   equ 0x90000

; ==========================================
; Initialization
; ==========================================

start:
    cli

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax

    mov sp, 0x7C00

    cld
    sti

    mov [boot_drive], dl

    mov si, loading_message
    call print_string

    call check_long_mode
    call load_kernel
    call initialize_graphics
    call enable_a20

    cli

    lgdt [gdt_descriptor]

    mov eax, cr0
    or eax, 1
    mov cr0, eax

    jmp 0x08:protected_mode

; ==========================================
; BIOS text output
; ==========================================

print_string:
    lodsb

    test al, al
    jz .done

    mov ah, 0x0E
    xor bx, bx

    int 0x10

    jmp print_string

.done:
    ret

; ==========================================
; Check CPU Long Mode support
; ==========================================

check_long_mode:
    pushfd
    pop eax

    mov ecx, eax
    xor eax, 1 << 21

    push eax
    popfd

    pushfd
    pop eax

    push ecx
    popfd

    xor eax, ecx
    test eax, 1 << 21

    jz cpu_error

    mov eax, 0x80000000
    cpuid

    cmp eax, 0x80000001
    jb cpu_error

    mov eax, 0x80000001
    cpuid

    test edx, 1 << 29
    jz cpu_error

    ret

; ==========================================
; Load kernel from floppy
; ==========================================

load_kernel:
    mov word [current_lba], KERNEL_LBA
    mov word [remaining], KERNEL_SECTORS

    mov ax, KERNEL_ADDRESS >> 4
    mov es, ax

    xor bx, bx

.next_sector:

    ; One sector per BIOS call. Yes, really; the BIOS likes keeping us humble.
    mov ax, [current_lba]

    xor dx, dx
    mov cx, 18
    div cx

    mov cl, dl
    inc cl

    xor dx, dx
    mov si, 2
    div si

    mov ch, al
    mov dh, dl

    mov dl, [boot_drive]

    push bx
    push es

    mov ax, 0x0201
    int 0x13

    pop es
    pop bx

    jc disk_error

    ; Advance destination by 512 bytes

    mov ax, es
    add ax, 0x20
    mov es, ax

    inc word [current_lba]
    dec word [remaining]

    jnz .next_sector

    xor ax, ax
    mov es, ax

    ret

; ==========================================
; VESA Graphics initialization
; ==========================================

initialize_graphics:

    xor ax, ax
    mov es, ax

    mov dword [VBE_CONTROLLER], 0x32454256

    mov ax, 0x4F00
    mov di, VBE_CONTROLLER

    int 0x10

    cmp ax, 0x004F
    jne graphics_error

    mov si, [VBE_CONTROLLER + 14]
    mov ax, [VBE_CONTROLLER + 16]
    mov fs, ax

.find_mode:

    mov cx, [fs:si]
    add si, 2

    cmp cx, 0xFFFF
    je graphics_error

    mov [selected_mode], cx

    push si
    push fs

    xor ax, ax
    mov es, ax

    mov ax, 0x4F01
    mov di, VBE_INFO

    int 0x10

    pop fs
    pop si

    cmp ax, 0x004F
    jne .find_mode

    mov ax, [VBE_INFO]

    and ax, 0x0091
    cmp ax, 0x0091

    jne .find_mode

    cmp word [VBE_INFO + 18], TARGET_WIDTH
    jne .find_mode

    cmp word [VBE_INFO + 20], TARGET_HEIGHT
    jne .find_mode

    cmp byte [VBE_INFO + 25], TARGET_BPP
    jne .find_mode

    cmp byte [VBE_INFO + 27], 6
    jne .find_mode

; ==========================================
; Populate 64-bit BootInfo
; ==========================================

.mode_valid:

    ; Magic

    mov dword [BOOTINFO + 0], 0x50484F42

    ; 64-bit framebuffer address

    mov eax, [VBE_INFO + 40]

    mov [BOOTINFO + 4], eax
    mov dword [BOOTINFO + 8], 0

    ; Width

    movzx eax, word [VBE_INFO + 18]
    mov [BOOTINFO + 12], eax

    ; Height

    movzx eax, word [VBE_INFO + 20]
    mov [BOOTINFO + 16], eax

    ; Pitch

    movzx eax, word [VBE_INFO + 16]
    mov [BOOTINFO + 20], eax

    ; Bits per pixel

    movzx eax, byte [VBE_INFO + 25]
    mov [BOOTINFO + 24], eax

    ; RGB channel positions and sizes

    mov ax, [VBE_INFO + 31]
    xchg al, ah
    mov [BOOTINFO + 28], ax

    mov ax, [VBE_INFO + 33]
    xchg al, ah
    mov [BOOTINFO + 30], ax

    mov ax, [VBE_INFO + 35]
    xchg al, ah
    mov [BOOTINFO + 32], ax

    ; Enable linear framebuffer

    mov ax, 0x4F02
    mov bx, [selected_mode]

    or bx, 0x4000

    int 0x10

    cmp ax, 0x004F
    jne graphics_error

    ret

; ==========================================
; Enable A20
; ==========================================

enable_a20:
    in al, 0x92

    or al, 00000010b
    and al, 11111110b

    out 0x92, al

    ret

; ==========================================
; Error handling
; ==========================================

cpu_error:
    mov si, cpu_error_message
    jmp fatal_error

disk_error:
    mov si, disk_error_message
    jmp fatal_error

graphics_error:
    mov si, graphics_error_message

fatal_error:
    push si

    mov ax, 0x0003
    int 0x10

    pop si

    call print_string

    cli

.halt:
    hlt
    jmp .halt

; ==========================================
; Variables
; ==========================================

boot_drive db 0

current_lba dw 0
remaining dw 0

selected_mode dw 0

loading_message db "Loading PhobOS x86-64...", 13, 10, 0

cpu_error_message db "ERROR: CPU does not support Long Mode.", 0

disk_error_message db "ERROR: Unable to load kernel.", 0

graphics_error_message db "ERROR: VESA graphics initialization failed.", 0

; ==========================================
; Global Descriptor Table
; ==========================================

align 8

gdt_start:

    dq 0x0000000000000000

    ; 0x08 - 32-bit code

    dq 0x00CF9A000000FFFF

    ; 0x10 - Data

    dq 0x00CF92000000FFFF

    ; 0x18 - 64-bit code

    dq 0x00AF9A000000FFFF

gdt_end:

gdt_descriptor:

    dw gdt_end - gdt_start - 1
    dd gdt_start

; ==========================================
; 32-bit Protected Mode
; ==========================================

bits 32

protected_mode:

    mov ax, 0x10

    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax

    mov esp, STACK_ADDRESS

    cld

    call setup_paging

; ==========================================
; Enable Physical Address Extension
; ==========================================

    mov eax, cr4

    or eax, 1 << 5

    mov cr4, eax

; ==========================================
; Load PML4
; ==========================================

    mov eax, PML4_ADDRESS

    mov cr3, eax

; ==========================================
; Enable Long Mode
; ==========================================

    mov ecx, 0xC0000080

    rdmsr

    or eax, 1 << 8

    wrmsr

; ==========================================
; Enable Paging
; ==========================================

    mov eax, cr0

    or eax, 1 << 31

    mov cr0, eax

    jmp 0x18:long_mode

; ==========================================
; Setup 4 GiB Identity Mapping
; ==========================================

setup_paging:

    ; Clear six 4 KiB paging structures

    mov edi, PML4_ADDRESS

    xor eax, eax

    mov ecx, (6 * 4096) / 4

    rep stosd

    ; PML4[0] -> PDPT

    mov dword [PML4_ADDRESS], PDPT_ADDRESS | 0x03

    ; PDPT[0] -> Page Directory 0

    mov dword [PDPT_ADDRESS + 0], 0x102003

    ; PDPT[1] -> Page Directory 1

    mov dword [PDPT_ADDRESS + 8], 0x103003

    ; PDPT[2] -> Page Directory 2

    mov dword [PDPT_ADDRESS + 16], 0x104003

    ; PDPT[3] -> Page Directory 3

    mov dword [PDPT_ADDRESS + 24], 0x105003

    ; 2048 entries * 2 MiB = 4 GiB

    mov edi, PD_ADDRESS

    xor eax, eax

    mov ecx, 2048

.map_page:

    mov edx, eax

    ; Present | Writable | Huge Page

    or edx, 0x83

    mov [edi], edx

    mov dword [edi + 4], 0

    add eax, 0x200000
    add edi, 8

    loop .map_page

    ret

; ==========================================
; 64-bit Long Mode
; ==========================================

bits 64

long_mode:

    mov ax, 0x10

    mov ds, ax
    mov es, ax
    mov ss, ax

    xor ax, ax

    mov fs, ax
    mov gs, ax

    mov rsp, STACK_ADDRESS

    and rsp, -16

    xor rbp, rbp

    cld

    ; First argument: BootInfo pointer
    ; System V AMD64 calling convention

    mov rdi, BOOTINFO

    ; Jump to kernel

    mov rax, KERNEL_ADDRESS

    jmp rax

; ==========================================
; Pad Stage 2 to exactly 8192 bytes
; ==========================================

times 8192 - ($ - $$) db 0