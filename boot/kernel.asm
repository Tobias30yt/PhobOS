bits 16
org 0x7C00

STAGE2_SECTORS equ 16
STAGE2_ADDRESS equ 0x8000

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

    mov bx, STAGE2_ADDRESS

    mov ah, 0x02
    mov al, STAGE2_SECTORS

    mov ch, 0
    mov cl, 2
    mov dh, 0
    mov dl, [boot_drive]

    int 0x13

    jc disk_error

    mov dl, [boot_drive]

    jmp 0x0000:STAGE2_ADDRESS

disk_error:
    mov si, error_message

print_error:
    lodsb

    test al, al
    jz halt

    mov ah, 0x0E
    xor bx, bx

    int 0x10

    jmp print_error

halt:
    cli

.loop:
    hlt
    jmp .loop

boot_drive db 0

error_message db "PhobOS: Stage 2 load failed.", 0

times 510 - ($ - $$) db 0

dw 0xAA55